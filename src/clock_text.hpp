#pragma once

#include <chrono>
#include <span>
#include <string_view>

namespace behind_you {

// Local wall-clock time as text, written into the caller's buffer so that per-frame UI code
// does not allocate. Each writes as much as fits in `out` less one byte, ends it with '\0' and
// returns what it wrote (empty if `out` is empty). A time the C library cannot convert to local
// time is written as dashes.

// "14:32:18"
std::string_view formatClockTime(std::chrono::system_clock::time_point when, std::span<char> out);

// "2026-11-30 14:32:18"
std::string_view formatDateTime(std::chrono::system_clock::time_point when, std::span<char> out);

}  // namespace behind_you
