#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace behind_you {

// Copies `text` into `out` as a null-terminated string, truncated to fit. For real-time threads
// that must keep an error message without allocating (CLAUDE.md: no heap allocation per frame).
template <std::size_t N>
void copyTruncated(std::string_view text, std::array<char, N>& out) {
    static_assert(N > 0, "needs room for the terminator");
    const std::size_t length = text.copy(out.data(), N - 1);
    out[length] = '\0';
}

}  // namespace behind_you
