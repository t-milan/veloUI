#include "velo/SingleInstance.h"

#include "velo/Application.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <utility>

namespace velo {

namespace {

// A later launch's command line, waiting for onSecondInstance
struct Launch {
    std::vector<std::string> args;
    std::string workingDir;
};

// Everything runs on the thread that won claim(), which runs the Application:
// the listener window's messages are dispatched there, by SDL's event pump
struct State {
    Application* app = nullptr;
    std::vector<Launch> launches;
#if defined(_WIN32)
    HANDLE mutex  = nullptr; // Owned by thread while it listens
    HWND listener = nullptr; // Message-only window that receives WM_COPYDATA
    DWORD thread  = 0;
#endif
};

State& state() {
    static State s;
    return s;
}

#if defined(_WIN32)

const wchar_t* const kListenerClass = L"velo.SingleInstance";
constexpr ULONG_PTR kLaunchMessage  = 0x564C4F31; // "VLO1": WM_COPYDATA's dwData for a launch
constexpr ULONGLONG kHandOverMs     = 10000;      // How long a later launch keeps trying
constexpr DWORD kRetryMs            = 50;

std::wstring widen(const std::string& text) {
    if (text.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring result(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), n);
    return result;
}

std::string narrow(const wchar_t* text, size_t length) {
    if (!length) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text, static_cast<int>(length), nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, text, static_cast<int>(length), result.data(), n, nullptr, nullptr);
    return result;
}

std::string currentDirectory() {
    const DWORD size = GetCurrentDirectoryW(0, nullptr);
    if (!size) return {};
    std::wstring dir(size, L'\0');
    const DWORD length = GetCurrentDirectoryW(size, dir.data());
    return length && length < size ? narrow(dir.data(), length) : std::string();
}

// The listener's window name, also the mutex's name in Local\: per session.
// Backslashes would be taken as namespaces.
std::wstring keyFor(const std::string& name) {
    std::wstring key = L"velo.SingleInstance." + widen(name);
    for (wchar_t& c : key) {
        if (c == L'\\') c = L'/';
    }
    return key;
}

// The working directory, then each argument, each ended by a NUL
std::string encode(const std::string& workingDir, const std::vector<std::string>& args) {
    std::string data = workingDir;
    data += '\0';
    for (const std::string& arg : args) {
        data += arg;
        data += '\0';
    }
    return data;
}

bool decode(const char* data, size_t size, Launch& launch) {
    if (!data || !size || data[size - 1] != '\0') return false;
    bool first = true;
    for (size_t start = 0; start < size;) {
        const size_t end = start + std::char_traits<char>::length(data + start);
        std::string text(data + start, end - start);
        if (first) {
            launch.workingDir = std::move(text);
            first             = false;
        } else {
            launch.args.push_back(std::move(text));
        }
        start = end + 1;
    }
    return true;
}

LRESULT CALLBACK listenerProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg != WM_COPYDATA) return DefWindowProcW(hwnd, msg, wParam, lParam);
    const auto* copy = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
    State& s         = state();
    // Quitting: FALSE makes the sender try again, until the next process claims the name
    if (!copy || copy->dwData != kLaunchMessage || (s.app && s.app->quitRequested())) return FALSE;
    try {
        Launch launch;
        if (!decode(static_cast<const char*>(copy->lpData), copy->cbData, launch)) return FALSE;
        s.launches.push_back(std::move(launch));
        // This may run inside a modal loop (a window being resized, a message
        // box): the event loop hands the launch over once it is back
        if (s.app) s.app->post([] {});
        return TRUE;
    } catch (...) {
        return FALSE; // Out of memory: the sender tries again
    }
}

HWND createListener(const std::wstring& key) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW cls{};
    cls.cbSize        = sizeof(cls);
    cls.lpfnWndProc   = &listenerProc;
    cls.hInstance     = instance;
    cls.lpszClassName = kListenerClass;
    if (!RegisterClassExW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return nullptr;
    return CreateWindowExW(0, kListenerClass, key.c_str(), 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
}

void stopListening(State& s) {
    if (s.listener) DestroyWindow(s.listener); // Senders waiting on it fail and try again
    if (s.mutex) {
        ReleaseMutex(s.mutex);
        CloseHandle(s.mutex);
    }
    s.listener = nullptr;
    s.mutex    = nullptr;
    s.thread   = 0;
}

#endif

} // namespace

#if defined(_WIN32)

bool SingleInstance::claim(const std::string& name, const std::vector<std::string>& args) {
    State& s = state();
    if (s.listener && s.thread == GetCurrentThreadId()) return true;

    // Whoever owns the mutex is the first instance. Owning rather than
    // creating it decides: a handle that a later launch holds open doesn't
    // keep the name taken once the first instance has gone.
    const std::wstring key = keyFor(name);
    HANDLE mutex           = CreateMutexW(nullptr, FALSE, (L"Local\\" + key).c_str());
    if (!mutex) return true; // Can't tell: carry on as an instance of its own

    std::string payload;
    bool encoded             = false;
    const ULONGLONG deadline = GetTickCount64() + kHandOverMs;
    for (;;) {
        const DWORD wait = WaitForSingleObject(mutex, 0);
        if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED) { // Abandoned: the first instance crashed
            HWND listener = createListener(key);
            if (!listener) {
                ReleaseMutex(mutex);
                CloseHandle(mutex);
                return true;
            }
            s.mutex    = mutex;
            s.listener = listener;
            s.thread   = GetCurrentThreadId();
            return true;
        }
        if (wait != WAIT_TIMEOUT) break;

        // The first instance creates its listener right after taking the
        // mutex; until then (or after it has gone while quitting) try again
        if (HWND listener = FindWindowExW(HWND_MESSAGE, nullptr, kListenerClass, key.c_str())) {
            if (!encoded) {
                try {
                    payload = encode(currentDirectory(), args);
                } catch (...) {
                    CloseHandle(mutex);
                    return true;
                }
                encoded = true;
            }
            // This process may take the foreground, having just been launched; pass that on
            DWORD process = 0;
            GetWindowThreadProcessId(listener, &process);
            if (process) AllowSetForegroundWindow(process);

            COPYDATASTRUCT copy{};
            copy.dwData = kLaunchMessage;
            copy.cbData = static_cast<DWORD>(payload.size());
            copy.lpData = payload.data();
            const ULONGLONG now = GetTickCount64();
            const UINT timeout  = static_cast<UINT>(now < deadline ? deadline - now : 1);
            DWORD_PTR accepted  = 0;
            SetLastError(ERROR_SUCCESS);
            // Waits while the first instance is still starting or busy; it
            // handles the message once its event loop runs. On ERROR_TIMEOUT,
            // WM_COPYDATA is cancelled (synchronous, not queued), so fall
            // through and let this instance handle the launch rather than drop it.
            if (SendMessageTimeoutW(listener, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&copy), SMTO_NORMAL, timeout,
                                    &accepted) &&
                accepted) {
                CloseHandle(mutex);
                return false;
            }
        }
        if (GetTickCount64() >= deadline) break;
        Sleep(kRetryMs);
    }
    CloseHandle(mutex);
    return true; // No first instance took it: open the files here rather than lose them
}

bool SingleInstance::listening() {
    return state().listener != nullptr;
}

void SingleInstance::detach(Application* app) {
    State& s = state();
    if (s.app != app) return;
    s.app = nullptr;
    if (s.listener && s.thread == GetCurrentThreadId()) stopListening(s);
    s.launches.clear(); // Its event loop has ended: nothing would run them
}

#else

bool SingleInstance::claim(const std::string&, const std::vector<std::string>&) {
    return true;
}

bool SingleInstance::listening() {
    return false;
}

void SingleInstance::detach(Application* app) {
    State& s = state();
    if (s.app == app) s.app = nullptr;
}

#endif

void SingleInstance::attach(Application* app) {
    state().app = app;
}

bool SingleInstance::hasLaunches() {
    return !state().launches.empty();
}

void SingleInstance::deliver(Application& app) {
    // Those arriving while these run (their callback opening a modal loop)
    // wait for the next round
    std::vector<Launch> due;
    due.swap(state().launches);
    for (Launch& launch : due) {
        if (app.quitRequested() || !app.onSecondInstance) break;
        app.onSecondInstance(std::move(launch.args), std::move(launch.workingDir));
    }
}

} // namespace velo
