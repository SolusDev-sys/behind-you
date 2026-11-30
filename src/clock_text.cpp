#include "clock_text.hpp"

#include <cstddef>
#include <ctime>
#include <format>
#include <optional>
#include <utility>

namespace behind_you {

namespace {

std::optional<std::tm> localTime(std::chrono::system_clock::time_point when) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(when);
    std::tm local{};
    if (localtime_s(&local, &seconds) != 0) {
        return std::nullopt;
    }
    return local;
}

template <typename... Args>
std::string_view writeTerminated(std::span<char> out, std::format_string<Args...> format,
                                 Args&&... args) {
    if (out.empty()) {
        return {};
    }
    const auto result = std::format_to_n(out.data(), static_cast<std::ptrdiff_t>(out.size() - 1),
                                         format, std::forward<Args>(args)...);
    *result.out = '\0';
    return {out.data(), result.out};
}

}  // namespace

std::string_view formatClockTime(std::chrono::system_clock::time_point when,
                                 std::span<char> out) {
    const std::optional<std::tm> local = localTime(when);
    if (!local) {
        return writeTerminated(out, "--:--:--");
    }
    return writeTerminated(out, "{:02}:{:02}:{:02}", local->tm_hour, local->tm_min,
                           local->tm_sec);
}

std::string_view formatDateTime(std::chrono::system_clock::time_point when, std::span<char> out) {
    const std::optional<std::tm> local = localTime(when);
    if (!local) {
        return writeTerminated(out, "---------- --:--:--");
    }
    return writeTerminated(out, "{:04}-{:02}-{:02} {:02}:{:02}:{:02}", local->tm_year + 1900,
                           local->tm_mon + 1, local->tm_mday, local->tm_hour, local->tm_min,
                           local->tm_sec);
}

}  // namespace behind_you
