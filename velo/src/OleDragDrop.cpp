#include "OleDragDrop.h"

#include "DragSession.h"
#include "velo/Window.h"

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace velo::detail {

namespace {

// Key state flags OLE passes that <winuser.h> has no name for
constexpr DWORD kAltKey = 0x20; // MK_ALT

// What a drag source tells the shell's drag image window, as the shell's own
// source does (no header names it; known as DDWM_SETCURSOR): the effect whose
// symbol and label to show
constexpr UINT kSetDragCursor    = WM_USER + 2;
constexpr WPARAM kDragCursorNone = 1, kDragCursorMove = 2, kDragCursorCopy = 3, kDragCursorLink = 4;

// A format of the application's own drags: the process and the drag's serial
// number, by which a drop target of this process knows the drag is its own
constexpr wchar_t kOwnFormat[] = L"VeloUI.DragSource";

struct OwnDrag {
    DWORD process;
    Uint64 serial;
};

std::wstring wide(std::string_view utf8) {
    if (utf8.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(std::max(length, 0)), L'\0');
    if (length > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), length);
    return out;
}

std::string utf8(const wchar_t* text, int length) {
    if (length <= 0) return {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(std::max(bytes, 0)), '\0');
    if (bytes > 0) WideCharToMultiByte(CP_UTF8, 0, text, length, out.data(), bytes, nullptr, nullptr);
    return out;
}

CLIPFORMAT formatOf(const wchar_t* name) { return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(name)); }

FORMATETC formatEtc(CLIPFORMAT format, DWORD tymed = TYMED_HGLOBAL) {
    return {format, nullptr, DVASPECT_CONTENT, -1, tymed};
}

HGLOBAL globalOf(const void* bytes, size_t size) {
    HGLOBAL global = GlobalAlloc(GMEM_MOVEABLE, std::max<size_t>(size, 1));
    if (!global) return nullptr;
    if (void* to = GlobalLock(global)) {
        if (size) std::memcpy(to, bytes, size);
        GlobalUnlock(global);
    }
    return global;
}

HGLOBAL copyOf(HGLOBAL global) {
    const SIZE_T size = GlobalSize(global);
    HGLOBAL copy      = GlobalAlloc(GMEM_MOVEABLE, std::max<SIZE_T>(size, 1));
    if (!copy) return nullptr;
    void* from = GlobalLock(global);
    void* to   = GlobalLock(copy);
    if (from && to) std::memcpy(to, from, size);
    if (to) GlobalUnlock(copy);
    if (from) GlobalUnlock(global);
    return copy;
}

// Copy, move and link have the values of DROPEFFECT_COPY, _MOVE and _LINK
DWORD toOle(DropEffect effect) { return static_cast<DWORD>(effect) & (DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK); }
DropEffect fromOle(DWORD effect) {
    return static_cast<DropEffect>(effect & (DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK));
}

// The one effect a target performed, from the flags it reported
DropEffect performed(DWORD effect) {
    if (effect & DROPEFFECT_MOVE) return DropEffect::Move;
    if (effect & DROPEFFECT_COPY) return DropEffect::Copy;
    if (effect & DROPEFFECT_LINK) return DropEffect::Link;
    return DropEffect::None;
}

SDL_Keymod modsOf(DWORD keyState) {
    Uint32 mods = SDL_KMOD_NONE;
    if (keyState & MK_CONTROL) mods |= SDL_KMOD_CTRL;
    if (keyState & MK_SHIFT) mods |= SDL_KMOD_SHIFT;
    if (keyState & kAltKey) mods |= SDL_KMOD_ALT;
    return static_cast<SDL_Keymod>(mods);
}

HWND hwndOf(SDL_Window* window) {
    return window ? static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                              SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr))
                  : nullptr;
}

// A DWORD another party left in a data object, such as the effect a target
// performed; false if it holds none
bool readDword(IDataObject* data, CLIPFORMAT format, DWORD& value) {
    FORMATETC etc = formatEtc(format);
    STGMEDIUM medium{};
    if (FAILED(data->GetData(&etc, &medium))) return false;
    bool read = false;
    if (medium.tymed == TYMED_HGLOBAL && medium.hGlobal && GlobalSize(medium.hGlobal) >= sizeof(DWORD)) {
        if (const void* bytes = GlobalLock(medium.hGlobal)) {
            std::memcpy(&value, bytes, sizeof(DWORD));
            GlobalUnlock(medium.hGlobal);
            read = true;
        }
    }
    ReleaseStgMedium(&medium);
    return read;
}

void writeDword(IDataObject* data, CLIPFORMAT format, DWORD value) {
    FORMATETC etc = formatEtc(format);
    STGMEDIUM medium{};
    medium.tymed   = TYMED_HGLOBAL;
    medium.hGlobal = globalOf(&value, sizeof(value));
    if (medium.hGlobal && FAILED(data->SetData(&etc, &medium, TRUE))) GlobalFree(medium.hGlobal);
}

// The label beside the drag image ("Move to Documents"); an empty message
// leaves it to the system
void writeDropDescription(IDataObject* data, DropEffect effect, const std::string& message, const std::string& insert) {
    DROPDESCRIPTION description{};
    description.type = message.empty()                 ? DROPIMAGE_INVALID
                       : effect == DropEffect::None    ? DROPIMAGE_NONE
                                                       : static_cast<DROPIMAGETYPE>(toOle(effect));
    const std::wstring wideMessage = wide(message), wideInsert = wide(insert);
    wcsncpy(description.szMessage, wideMessage.c_str(), MAX_PATH - 1);
    wcsncpy(description.szInsert, wideInsert.c_str(), MAX_PATH - 1);
    FORMATETC etc = formatEtc(formatOf(L"DropDescription"));
    STGMEDIUM medium{};
    medium.tymed   = TYMED_HGLOBAL;
    medium.hGlobal = globalOf(&description, sizeof(description));
    if (medium.hGlobal && FAILED(data->SetData(&etc, &medium, TRUE))) GlobalFree(medium.hGlobal);
}

// --- The data of a drag that starts here ---
// Holds whatever is put into it: the formats of the DragData, and what the
// shell's drag image helper and drop targets store during the drag (the
// image, the drop description, the effect performed).
class DataObject final : public IDataObject {
public:
    DataObject() = default;

    void add(CLIPFORMAT format, HGLOBAL global) {
        if (!global) return;
        Entry entry{formatEtc(format), {}};
        entry.medium.tymed   = TYMED_HGLOBAL;
        entry.medium.hGlobal = global;
        entries_.push_back(entry);
    }

    // Lazily produces CFSTR_SHELLIDLIST only when a drop target actually asks for it
    void setLazyIdList(CLIPFORMAT format, std::vector<std::wstring> paths) {
        idListFormat_ = format;
        idListPaths_  = std::move(paths);
    }

    // Fast zero-allocation DWORD lookup for DropSource::GiveFeedback
    bool readDwordDirect(CLIPFORMAT format, DWORD& out) const {
        for (const Entry& entry : entries_) {
            if (entry.format.cfFormat == format && entry.medium.tymed == TYMED_HGLOBAL && entry.medium.hGlobal &&
                GlobalSize(entry.medium.hGlobal) >= sizeof(DWORD)) {
                if (const void* bytes = GlobalLock(entry.medium.hGlobal)) {
                    std::memcpy(&out, bytes, sizeof(out));
                    GlobalUnlock(entry.medium.hGlobal);
                    return true;
                }
            }
        }
        return false;
    }

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, IID_IDataObject)) {
            *out = static_cast<IDataObject*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG refs = InterlockedDecrement(&refs_);
        if (refs == 0) delete this;
        return static_cast<ULONG>(refs);
    }

    // IDataObject
    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* format, STGMEDIUM* medium) override {
        if (!format || !medium) return E_INVALIDARG;
        materializeIdList(format->cfFormat);
        const Entry* entry = find(*format);
        if (!entry) return DV_E_FORMATETC;
        *medium = STGMEDIUM{};
        switch (entry->medium.tymed) {
        case TYMED_HGLOBAL:
            medium->hGlobal = copyOf(entry->medium.hGlobal);
            if (!medium->hGlobal) return E_OUTOFMEMORY;
            break;
        case TYMED_ISTREAM:
            medium->pstm = entry->medium.pstm;
            if (medium->pstm) medium->pstm->AddRef();
            break;
        default:
            return DV_E_TYMED;
        }
        medium->tymed = entry->medium.tymed;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* format) override {
        if (!format) return E_INVALIDARG;
        materializeIdList(format->cfFormat);
        return find(*format) ? S_OK : DV_E_FORMATETC;
    }
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC* out) override {
        if (out) out->ptd = nullptr;
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE SetData(FORMATETC* format, STGMEDIUM* medium, BOOL release) override {
        if (!format || !medium) return E_INVALIDARG;
        if (medium->tymed != TYMED_HGLOBAL && medium->tymed != TYMED_ISTREAM) return DV_E_TYMED;
        Entry entry{*format, {}};
        entry.format.ptd = nullptr;
        if (release) {
            entry.medium = *medium; // Ours from now on
        } else if (medium->tymed == TYMED_HGLOBAL) {
            entry.medium.tymed   = TYMED_HGLOBAL;
            entry.medium.hGlobal = copyOf(medium->hGlobal);
            if (!entry.medium.hGlobal) return E_OUTOFMEMORY;
        } else {
            entry.medium.tymed = TYMED_ISTREAM;
            entry.medium.pstm  = medium->pstm;
            if (entry.medium.pstm) entry.medium.pstm->AddRef();
        }
        for (Entry& held : entries_) {
            if (held.format.cfFormat == format->cfFormat && held.format.lindex == format->lindex) {
                ReleaseStgMedium(&held.medium);
                held = entry;
                return S_OK;
            }
        }
        entries_.push_back(entry);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction, IEnumFORMATETC** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (direction != DATADIR_GET) return E_NOTIMPL;
        std::vector<FORMATETC> formats;
        for (const Entry& entry : entries_) formats.push_back(entry.format);
        if (!idListPaths_.empty()) formats.push_back(formatEtc(idListFormat_));
        if (formats.empty()) formats.push_back(formatEtc(0));
        return SHCreateStdEnumFmtEtc(static_cast<UINT>(entries_.size() + (!idListPaths_.empty() ? 1 : 0)), formats.data(), out);
    }
    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override { return OLE_E_ADVISENOTSUPPORTED; }

private:
    struct Entry {
        FORMATETC format;
        STGMEDIUM medium;
    };

    ~DataObject() {
        for (Entry& entry : entries_) ReleaseStgMedium(&entry.medium);
    }

    const Entry* find(const FORMATETC& format) const {
        for (const Entry& entry : entries_) {
            if (entry.format.cfFormat == format.cfFormat && (entry.medium.tymed & format.tymed) &&
                entry.format.lindex == format.lindex && (format.dwAspect & entry.format.dwAspect)) {
                return &entry;
            }
        }
        return nullptr;
    }

    void materializeIdList(CLIPFORMAT cf);

    LONG refs_ = 1;
    std::vector<Entry> entries_;
    CLIPFORMAT idListFormat_ = 0;
    std::vector<std::wstring> idListPaths_;
};

// CF_HDROP: the paths, as Explorer gives files
HGLOBAL makeHdrop(const std::vector<std::wstring>& paths) {
    size_t chars = 1; // The list's own end
    for (const std::wstring& path : paths) chars += path.size() + 1;
    const size_t size = sizeof(DROPFILES) + chars * sizeof(wchar_t);
    HGLOBAL global    = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
    if (!global) return nullptr;
    auto* files = static_cast<DROPFILES*>(GlobalLock(global));
    if (!files) {
        GlobalFree(global);
        return nullptr;
    }
    files->pFiles = sizeof(DROPFILES);
    files->fWide  = TRUE;
    auto* to      = reinterpret_cast<wchar_t*>(reinterpret_cast<BYTE*>(files) + sizeof(DROPFILES));
    for (const std::wstring& path : paths) {
        std::memcpy(to, path.c_str(), (path.size() + 1) * sizeof(wchar_t));
        to += path.size() + 1;
    }
    GlobalUnlock(global);
    return global;
}

// CFSTR_SHELLIDLIST: the shell's item of each path, under the desktop; null
// if a path has none (it doesn't exist)
HGLOBAL makeIdList(const std::vector<std::wstring>& paths) {
    std::vector<LPITEMIDLIST> items;
    bool complete = true;
    for (const std::wstring& path : paths) {
        LPITEMIDLIST item = ILCreateFromPathW(path.c_str());
        if (!item) {
            complete = false;
            break;
        }
        items.push_back(item);
    }
    HGLOBAL global = nullptr;
    if (complete && !items.empty()) {
        // The offsets, then the folder (the desktop: an empty list), then each item
        const UINT header = static_cast<UINT>(sizeof(UINT) * (items.size() + 2));
        size_t size       = header + sizeof(USHORT);
        for (LPITEMIDLIST item : items) size += ILGetSize(item);
        global = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
        if (auto* bytes = global ? static_cast<BYTE*>(GlobalLock(global)) : nullptr) {
            auto* list      = reinterpret_cast<CIDA*>(bytes);
            list->cidl      = static_cast<UINT>(items.size());
            UINT offset     = header;
            list->aoffset[0] = offset; // Two zero bytes, already there
            offset += sizeof(USHORT);
            for (size_t i = 0; i < items.size(); ++i) {
                const UINT length    = ILGetSize(items[i]);
                list->aoffset[i + 1] = offset;
                std::memcpy(bytes + offset, items[i], length);
                offset += length;
            }
            GlobalUnlock(global);
        }
    }
    for (LPITEMIDLIST item : items) ILFree(item);
    return global;
}

void DataObject::materializeIdList(CLIPFORMAT cf) {
    if (idListPaths_.empty() || cf != idListFormat_) return;
    std::vector<std::wstring> paths;
    paths.swap(idListPaths_);
    add(idListFormat_, makeIdList(paths));
}

// --- The source of a drag that starts here ---
class DropSource final : public IDropSource {
public:
    DropSource(DragSession& session, bool rightButton, DataObject* data)
        : session_(session), rightButton_(rightButton), data_(data),
          layered_(formatOf(L"IsShowingLayered")), dragWindow_(formatOf(L"DragWindow")),
          arrowCursor_(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512))) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, IID_IDropSource)) {
            *out = static_cast<IDropSource*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG refs = InterlockedDecrement(&refs_);
        if (refs == 0) delete this;
        return static_cast<ULONG>(refs);
    }

    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escapePressed, DWORD keyState) override {
        const DWORD button = rightButton_ ? MK_RBUTTON : MK_LBUTTON;
        const DWORD other  = rightButton_ ? MK_LBUTTON : MK_RBUTTON;
        // Esc and the other button cancel, as in Explorer
        if (escapePressed || (keyState & other) || session_.cancelRequested()) return DRAGDROP_S_CANCEL;
        if (!(keyState & button)) return DRAGDROP_S_DROP;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD effect) override {
        session_.frame(false); // The windows keep running, also over other programs
        // While the shell shows the drag image with its own effect symbol, the
        // cursor stays an arrow; otherwise OLE's cursors tell the effect
        DWORD layered = 0;
        if (data_->readDwordDirect(layered_, layered) && layered) {
            // The drag image's window, which the target's process makes and
            // whose handle its helper leaves in the data (32 bits of it),
            // draws the symbol and the label (the target's drop description)
            // only for the effect the source tells it
            DWORD window = 0;
            if (data_->readDwordDirect(dragWindow_, window) && window) {
                const HWND dragHwnd = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(window));
                const WPARAM symbol = (effect & DROPEFFECT_MOVE)   ? kDragCursorMove
                                      : (effect & DROPEFFECT_COPY) ? kDragCursorCopy
                                      : (effect & DROPEFFECT_LINK) ? kDragCursorLink
                                                                   : kDragCursorNone;
                if (dragHwnd != lastDragWindow_ || symbol != lastSymbol_) {
                    lastDragWindow_ = dragHwnd;
                    lastSymbol_     = symbol;
                    SendMessageW(dragHwnd, kSetDragCursor, symbol, 0);
                }
            }
            if (arrowCursor_) SetCursor(arrowCursor_);
            return S_OK;
        }
        lastDragWindow_ = nullptr;
        lastSymbol_     = 0;
        return DRAGDROP_S_USEDEFAULTCURSORS;
    }

private:
    ~DropSource() = default;

    LONG refs_ = 1;
    DragSession& session_;
    bool rightButton_;
    DataObject* data_; // Outlives the drag
    CLIPFORMAT layered_;
    CLIPFORMAT dragWindow_;
    HCURSOR arrowCursor_ = nullptr;
    HWND lastDragWindow_ = nullptr;
    WPARAM lastSymbol_   = 0;
};

// The surface as a 32-bit bitmap with premultiplied alpha, which the shell's
// drag image wants; null if that fails
HBITMAP bitmapOf(SDL_Surface* surface) {
    const bool converted = surface->format != SDL_PIXELFORMAT_ARGB8888;
    SDL_Surface* argb    = converted ? SDL_ConvertSurface(surface, SDL_PIXELFORMAT_ARGB8888) : surface;
    if (!argb) return nullptr;
    BITMAPINFO info{};
    info.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth       = argb->w;
    info.bmiHeader.biHeight      = -argb->h; // Top-down
    info.bmiHeader.biPlanes      = 1;
    info.bmiHeader.biBitCount    = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits                   = nullptr;
    HBITMAP bitmap               = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap && bits && SDL_LockSurface(argb)) {
        for (int y = 0; y < argb->h; ++y) {
            const auto* from = reinterpret_cast<const Uint32*>(static_cast<const Uint8*>(argb->pixels) + y * argb->pitch);
            auto* to         = static_cast<Uint32*>(bits) + static_cast<size_t>(y) * argb->w;
            for (int x = 0; x < argb->w; ++x) {
                const Uint32 pixel = from[x], alpha = pixel >> 24;
                const Uint32 red   = ((pixel >> 16) & 0xFF) * alpha / 255;
                const Uint32 green = ((pixel >> 8) & 0xFF) * alpha / 255;
                const Uint32 blue  = (pixel & 0xFF) * alpha / 255;
                to[x]              = (alpha << 24) | (red << 16) | (green << 8) | blue;
            }
        }
        SDL_UnlockSurface(argb);
    }
    if (converted) SDL_DestroySurface(argb);
    return bitmap;
}

// While DoDragDrop() runs its own message loop, a timer keeps the windows
// ticking and painting, and what other threads post running
DragSession* runningSession = nullptr;

void CALLBACK frameTimer(HWND, UINT, UINT_PTR, DWORD) {
    if (runningSession) runningSession->frame(false);
}

// --- What another program's drag holds ---
class OlePayload final : public DragPayload {
public:
    explicit OlePayload(IDataObject* data) : data_(data) { data_->AddRef(); }
    ~OlePayload() override { data_->Release(); }

    const std::vector<std::string>& files() override {
        if (std::exchange(read_, true)) return files_;
        FORMATETC etc = formatEtc(CF_HDROP);
        STGMEDIUM medium{};
        if (FAILED(data_->GetData(&etc, &medium))) return files_;
        if (medium.tymed == TYMED_HGLOBAL && medium.hGlobal) {
            if (auto drop = static_cast<HDROP>(GlobalLock(medium.hGlobal))) {
                const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                std::wstring path;
                for (UINT i = 0; i < count; ++i) {
                    const UINT length = DragQueryFileW(drop, i, nullptr, 0);
                    path.assign(length + 1, L'\0');
                    DragQueryFileW(drop, i, path.data(), length + 1);
                    files_.push_back(utf8(path.c_str(), static_cast<int>(length)));
                }
                GlobalUnlock(medium.hGlobal);
            }
        }
        ReleaseStgMedium(&medium);
        return files_;
    }

    bool hasFiles() override {
        if (!hasFilesAsked_) {
            FORMATETC etc  = formatEtc(CF_HDROP);
            hasFiles_      = data_->QueryGetData(&etc) == S_OK;
            hasFilesAsked_ = true;
        }
        return hasFiles_;
    }

    std::optional<std::string> format(std::string_view name) override {
        const std::wstring wideName = wide(name);
        if (wideName.empty()) return std::nullopt;
        FORMATETC etc = formatEtc(formatOf(wideName.c_str()), TYMED_HGLOBAL | TYMED_ISTREAM);
        STGMEDIUM medium{};
        if (FAILED(data_->GetData(&etc, &medium))) return std::nullopt;
        std::optional<std::string> bytes;
        if (medium.tymed == TYMED_HGLOBAL && medium.hGlobal) {
            const SIZE_T size = GlobalSize(medium.hGlobal);
            if (const void* from = GlobalLock(medium.hGlobal)) {
                bytes.emplace(static_cast<const char*>(from), size);
                GlobalUnlock(medium.hGlobal);
            }
        } else if (medium.tymed == TYMED_ISTREAM && medium.pstm) {
            bytes.emplace();
            const LARGE_INTEGER start{};
            medium.pstm->Seek(start, STREAM_SEEK_SET, nullptr);
            char buffer[4096];
            ULONG read = 0;
            while (SUCCEEDED(medium.pstm->Read(buffer, sizeof(buffer), &read)) && read > 0) bytes->append(buffer, read);
        }
        ReleaseStgMedium(&medium);
        return bytes;
    }

    // External sources such as archive managers can return placeholder paths
    // during DragEnter/DragOver and only extract the real CF_HDROP when
    // GetData is called inside Drop(). Clear the cache so Drop() re-reads it.
    void refreshForDrop(IDataObject* data) {
        if (data && data != data_) {
            data->AddRef();
            data_->Release();
            data_ = data;
        }
        read_ = false;
        files_.clear();
        hasFilesAsked_ = false;
        hasFiles_      = false;
    }

    IDataObject* data() const { return data_; }

private:
    IDataObject* data_;
    std::vector<std::string> files_;
    bool read_          = false;
    bool hasFilesAsked_ = false;
    bool hasFiles_      = false;
};

// --- A window as a drop target ---
class DropTarget final : public IDropTarget {
public:
    DropTarget(Window& window, HWND hwnd, DragSession& session) : window_(window), hwnd_(hwnd), session_(session) {}

    HWND hwnd() const { return hwnd_; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, IID_IDropTarget)) {
            *out = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG refs = InterlockedDecrement(&refs_);
        if (refs == 0) delete this;
        return static_cast<ULONG>(refs);
    }

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD keyState, POINTL point, DWORD* effect) override {
        if (!data || !effect) return E_INVALIDARG;
        payload_     = std::make_unique<OlePayload>(data);
        rightButton_ = (keyState & MK_RBUTTON) != 0;
        described_   = false;

        // A drag of this application's own knows the widget it came from
        Widget* source = nullptr;
        FORMATETC own  = formatEtc(formatOf(kOwnFormat));
        STGMEDIUM medium{};
        if (session_.source() && SUCCEEDED(data->GetData(&own, &medium))) {
            if (medium.tymed == TYMED_HGLOBAL && medium.hGlobal && GlobalSize(medium.hGlobal) >= sizeof(OwnDrag)) {
                if (const void* bytes = GlobalLock(medium.hGlobal)) {
                    OwnDrag drag;
                    std::memcpy(&drag, bytes, sizeof(drag));
                    GlobalUnlock(medium.hGlobal);
                    if (drag.process == GetCurrentProcessId() && drag.serial == session_.serial()) source = session_.source();
                }
            }
            ReleaseStgMedium(&medium);
        }

        const SDL_Point at      = local(point);
        const DropEffect answer = window_.isOpen()
                                      ? session_.enter(window_, *payload_, source, fromOle(*effect), rightButton_, at, modsOf(keyState))
                                      : DropEffect::None;
        describe(answer);
        *effect = toOle(answer);
        if (!helperTried_) {
            helperTried_ = true;
            CoCreateInstance(CLSID_DragDropHelper, nullptr, CLSCTX_INPROC_SERVER, IID_IDropTargetHelper,
                             reinterpret_cast<void**>(&helper_));
        }
        if (helper_) {
            POINT screen = {point.x, point.y};
            helper_->DragEnter(hwnd_, data, &screen, *effect);
        }
        session_.frame(true);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragOver(DWORD keyState, POINTL point, DWORD* effect) override {
        if (!effect) return E_INVALIDARG;
        DropEffect answer = DropEffect::None;
        if (payload_ && window_.isOpen()) answer = session_.over(window_, local(point), modsOf(keyState));
        describe(answer);
        *effect = toOle(answer);
        if (helper_) {
            POINT screen = {point.x, point.y};
            helper_->DragOver(&screen, *effect);
        }
        session_.frame(false);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DragLeave() override {
        if (payload_) {
            if (session_.entered()) session_.leave();
            if (described_) writeDropDescription(payload_->data(), DropEffect::None, {}, {}); // Not over the next target
        }
        if (helper_) helper_->DragLeave();
        payload_.reset();
        session_.frame(true);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD keyState, POINTL point, DWORD* effect) override {
        if (!data || !effect) return E_INVALIDARG;
        if (!payload_) payload_ = std::make_unique<OlePayload>(data); // Without an enter: shouldn't happen
        else if (!session_.source()) payload_->refreshForDrop(data);
        DropResult result;
        if (window_.isOpen() && session_.entered()) result = session_.drop(window_, local(point), modsOf(keyState));
        if (helper_) {
            POINT screen = {point.x, point.y};
            helper_->Drop(data, &screen, toOle(result.effect));
        }
        // What the source hears: after a move the target made itself, no effect, so that
        // it deletes nothing, and the move as the logical effect, as the shell reports it
        const DWORD done = toOle(result.effect);
        *effect          = result.movedByTarget ? DROPEFFECT_NONE : done;
        writeDword(data, formatOf(L"Performed DropEffect"), *effect);
        writeDword(data, formatOf(L"Logical Performed DropEffect"), done);
        payload_.reset();
        session_.frame(true);
        return S_OK;
    }

private:
    ~DropTarget() {
        if (helper_) helper_->Release();
    }

    SDL_Point local(POINTL screen) const {
        POINT point = {screen.x, screen.y};
        ScreenToClient(hwnd_, &point);
        return {point.x, point.y};
    }

    // The label for the answer, written when it changes
    void describe(DropEffect effect) {
        if (!payload_) return;
        const DropFeedback& feedback = session_.feedback();
        if (described_ && effect == describedEffect_ && feedback.message == message_ && feedback.insert == insert_) return;
        if (!described_ && feedback.message.empty()) return; // Nothing to say, nor to take back
        writeDropDescription(payload_->data(), effect, feedback.message, feedback.insert);
        described_       = !feedback.message.empty();
        describedEffect_ = effect;
        message_         = feedback.message;
        insert_          = feedback.insert;
    }

    LONG refs_ = 1;
    Window& window_;
    HWND hwnd_;
    DragSession& session_;
    IDropTargetHelper* helper_ = nullptr; // Draws other programs' drag images over the window
    bool helperTried_          = false;
    std::unique_ptr<OlePayload> payload_;
    bool rightButton_ = false;
    bool described_   = false;
    DropEffect describedEffect_ = DropEffect::None;
    std::string message_, insert_;
};

int oleStarts = 0;
std::vector<bool> oleOk;

} // namespace

void oleStart() {
    oleOk.push_back(SUCCEEDED(OleInitialize(nullptr)));
    ++oleStarts;
}

void oleStop() {
    if (oleOk.empty()) return;
    if (oleOk.back()) OleUninitialize();
    oleOk.pop_back();
    --oleStarts;
}

bool oleDrags(SDL_Window* window) { return hwndOf(window) != nullptr; }

void* oleRegisterDropTarget(Window& window, SDL_Window* sdlWindow, DragSession& session) {
    HWND hwnd = hwndOf(sdlWindow);
    if (!hwnd) return nullptr;
    // SDL's own drop target (or its WM_DROPFILES) goes: there is one per window
    RevokeDragDrop(hwnd);
    DragAcceptFiles(hwnd, FALSE);
    auto* target = new DropTarget(window, hwnd, session);
    if (FAILED(RegisterDragDrop(hwnd, target))) {
        target->Release();
        return nullptr;
    }
    return target;
}

void oleRevokeDropTarget(void* target) {
    if (!target) return;
    auto* dropTarget = static_cast<DropTarget*>(target);
    RevokeDragDrop(dropTarget->hwnd());
    dropTarget->Release();
}

DropResult oleDoDragDrop(DragSession& session, const DragData& data, bool rightButton, SDL_Surface* image,
                         SDL_Point hotspot) {
    auto* object = new DataObject;
    if (!data.files.empty()) {
        std::vector<std::wstring> paths;
        for (const std::string& path : data.files) {
            std::wstring widePath = wide(path);
            std::replace(widePath.begin(), widePath.end(), L'/', L'\\'); // The shell wants backslashes
            paths.push_back(std::move(widePath));
        }
        object->add(CF_HDROP, makeHdrop(paths));
        object->setLazyIdList(formatOf(L"Shell IDList Array"), std::move(paths));
    }
    for (const auto& [name, bytes] : data.formats) {
        const std::wstring wideName = wide(name);
        if (!wideName.empty()) object->add(formatOf(wideName.c_str()), globalOf(bytes.data(), bytes.size()));
    }
    const OwnDrag own = {GetCurrentProcessId(), session.serial()};
    object->add(formatOf(kOwnFormat), globalOf(&own, sizeof(own)));
    // CFSTR_INDRAGLOOP, as the shell's own drags have it: without it Explorer
    // draws the label beside the drag image wrongly (cut off, no folder name)
    const DWORD inDragLoop = 1;
    object->add(formatOf(L"InShellDragLoop"), globalOf(&inDragLoop, sizeof(inDragLoop)));

    // The shell draws the image, over this window and every other, and lets
    // targets such as Explorer add their label to it
    if (image) {
        IDragSourceHelper* helper = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_DragDropHelper, nullptr, CLSCTX_INPROC_SERVER, IID_IDragSourceHelper,
                                       reinterpret_cast<void**>(&helper))) && helper) {
            IDragSourceHelper2* helper2 = nullptr;
            if (SUCCEEDED(helper->QueryInterface(IID_IDragSourceHelper2, reinterpret_cast<void**>(&helper2))) && helper2) {
                helper2->SetFlags(DSH_ALLOWDROPDESCRIPTIONTEXT);
                helper2->Release();
            }
            SHDRAGIMAGE drag{};
            drag.sizeDragImage = {image->w, image->h};
            drag.ptOffset      = {std::clamp(hotspot.x, 0, std::max(image->w - 1, 0)),
                                  std::clamp(hotspot.y, 0, std::max(image->h - 1, 0))};
            drag.crColorKey    = CLR_NONE;
            drag.hbmpDragImage = bitmapOf(image);
            if (drag.hbmpDragImage && FAILED(helper->InitializeFromBitmap(&drag, object))) DeleteObject(drag.hbmpDragImage);
            helper->Release();
        }
    }

    auto* source          = new DropSource(session, rightButton, object);
    runningSession        = &session;
    const UINT_PTR timer  = SetTimer(nullptr, 0, 16, frameTimer);
    DWORD effect          = DROPEFFECT_NONE;
    const HRESULT outcome = DoDragDrop(object, source, toOle(data.allowed), &effect);
    if (timer) KillTimer(nullptr, timer);
    runningSession = nullptr;

    DropResult result;
    if (outcome == DRAGDROP_S_DROP) {
        result.effect = performed(effect);
        // A target that moved the files itself reports no effect, so that the
        // source deletes nothing, and says what it did on the side
        DWORD logical = DROPEFFECT_NONE;
        if (result.effect == DropEffect::None && readDword(object, formatOf(L"Logical Performed DropEffect"), logical)) {
            result.effect        = performed(logical & toOle(data.allowed));
            result.movedByTarget = result.effect == DropEffect::Move;
        }
    }
    source->Release();
    object->Release();
    return result;
}

SDL_Point dragDistance() {
    return {std::max(GetSystemMetrics(SM_CXDRAG), 1), std::max(GetSystemMetrics(SM_CYDRAG), 1)};
}

Uint64 doubleClickTime() {
    const char* hint = SDL_GetHint(SDL_HINT_MOUSE_DOUBLE_CLICK_TIME);
    return hint && *hint ? static_cast<Uint64>(std::max(SDL_atoi(hint), 0)) : GetDoubleClickTime();
}

} // namespace velo::detail

#else

namespace velo::detail {

void oleStart() {}
void oleStop() {}
bool oleDrags(SDL_Window*) { return false; }
void* oleRegisterDropTarget(Window&, SDL_Window*, DragSession&) { return nullptr; }
void oleRevokeDropTarget(void*) {}
DropResult oleDoDragDrop(DragSession&, const DragData&, bool, SDL_Surface*, SDL_Point) { return {}; }
SDL_Point dragDistance() { return {4, 4}; }
Uint64 doubleClickTime() {
    const char* hint = SDL_GetHint(SDL_HINT_MOUSE_DOUBLE_CLICK_TIME);
    return hint && *hint ? static_cast<Uint64>(SDL_max(SDL_atoi(hint), 0)) : 500;
}

} // namespace velo::detail

#endif
