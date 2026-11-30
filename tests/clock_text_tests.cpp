#include "clock_text.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <span>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "allocation_counter.hpp"

using behind_you::formatClockTime;
using behind_you::formatDateTime;
using behind_you::test::AllocationCounter;

namespace {

// 2026-11-30 14:32:18 local time, whatever the machine's time zone. Mid-afternoon in November,
// so no daylight-saving change makes the local time ambiguous.
std::chrono::system_clock::time_point localSample() {
    std::tm local{};
    local.tm_year = 2026 - 1900;
    local.tm_mon = 10;
    local.tm_mday = 30;
    local.tm_hour = 14;
    local.tm_min = 32;
    local.tm_sec = 18;
    local.tm_isdst = -1;
    return std::chrono::system_clock::from_time_t(std::mktime(&local)) +
           std::chrono::milliseconds(750);
}

}  // namespace

TEST_CASE("formatClockTime writes the local time of day, seconds cut not rounded") {
    std::array<char, 16> out{};
    out.fill('#');
    const std::string_view text = formatClockTime(localSample(), out);
    CHECK(text == "14:32:18");
    CHECK(std::string_view(out.data()) == "14:32:18");
}

TEST_CASE("formatDateTime writes the local date and time") {
    std::array<char, 32> out{};
    CHECK(formatDateTime(localSample(), out) == "2026-11-30 14:32:18");
}

TEST_CASE("The clock formatters cut what does not fit and still end it") {
    std::array<char, 6> out{};
    CHECK(formatClockTime(localSample(), out) == "14:32");
    CHECK(std::string_view(out.data()) == "14:32");
    CHECK(formatDateTime(localSample(), std::span<char>()).empty());
}

TEST_CASE("The clock formatters do not allocate") {
    const auto when = localSample();
    std::array<char, 32> out{};
    // The first conversion may load the time zone; the UI formats every frame after that.
    formatDateTime(when, out);
    AllocationCounter allocations;
    formatClockTime(when, out);
    formatDateTime(when, out);
    const std::uint64_t count = allocations.count();
    CHECK(count == 0);
}
