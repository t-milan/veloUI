#pragma once

// Breaking a line of text into lines that fit a width, as a wrapping label
// does (WrappedText), shared with the text box's wrapping mode and the names
// under a list view's icons

#include "velo/Widget.h"

#include <string_view>
#include <vector>

namespace velo::detail {

inline bool isContinuationByte(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

// How many of candidates[first...] (ascending) fits() is true for, counting
// from first: exponential (galloping) search then binary search, so a line of
// ~10 words in a 500-word paragraph never probes 250-word prefixes
template <typename Fits>
size_t countFitting(const std::vector<size_t>& candidates, size_t first, Fits fits) {
    const size_t n = candidates.size();
    size_t lo = first, hi = first, step = 1;
    while (hi < n && fits(candidates[hi])) {
        lo = hi + 1;
        hi = std::min(hi + step, n);
        step *= 2;
    }
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (fits(candidates[mid])) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo - first;
}

// Appends the lines of paragraph, which has no '\n', broken to fit maxWidth:
// before a word that would make the line wider, and between the characters
// of a word too wide for a line of its own; the spaces at a break belong to
// no line. width(text) measures a part of paragraph. Each line is a view
// into paragraph. maxLines > 0 stops once that many lines have been produced
// (returning true if more text remains). Returns true if it had to break it.
template <typename Width>
bool wrapParagraph(std::string_view paragraph, int maxWidth, Width width, std::vector<std::string_view>& lines,
                   size_t maxLines = 0) {
    if (maxWidth == kUnbounded || width(paragraph) <= maxWidth) {
        lines.push_back(paragraph);
        return false;
    }

    // Where the words end: before each run of spaces, and at the end
    std::vector<size_t> wordEnds;
    for (size_t i = 1; i <= paragraph.size(); ++i) {
        if (i == paragraph.size() || (paragraph[i] == ' ' && paragraph[i - 1] != ' ')) wordEnds.push_back(i);
    }

    std::vector<size_t> chars; // Reused across long-word breaks
    size_t start = 0, word = 0; // The line's start, and the first word that ends after it
    while (start < paragraph.size()) {
        if (maxLines > 0 && lines.size() >= maxLines) break;
        while (wordEnds[word] <= start) ++word;
        auto fits = [&](size_t end) { return width(paragraph.substr(start, end - start)) <= maxWidth; };

        // As many words as fit or, if even the first is too wide, as many of its
        // characters, at least one
        size_t end       = 0;
        const size_t fit = countFitting(wordEnds, word, fits);
        if (fit > 0) {
            end = wordEnds[word + fit - 1];
        } else {
            chars.clear();
            for (size_t i = start + 1; i <= wordEnds[word]; ++i) {
                if (i == wordEnds[word] || !isContinuationByte(paragraph[i])) chars.push_back(i);
            }
            end = chars[std::max<size_t>(countFitting(chars, 0, fits), 1) - 1];
        }
        lines.push_back(paragraph.substr(start, end - start));

        const bool wordEnded = fit > 0 || end == wordEnds[word];
        start                = end;
        if (wordEnded) {
            while (start < paragraph.size() && paragraph[start] == ' ') ++start; // Spaces at the break
        }
    }
    return true;
}

} // namespace velo::detail
