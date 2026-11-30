#include "event_log.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "allocation_counter.hpp"
#include "clock_text.hpp"
#include "notification_stack.hpp"

using behind_you::EventLog;
using behind_you::formatClockTime;
using behind_you::kEventLogCapacity;
using behind_you::NotificationKind;
using behind_you::test::AllocationCounter;

namespace {

const EventLog::WallClock::time_point kWhen =
    EventLog::WallClock::time_point{} + std::chrono::hours(24 * 365 * 50);

std::string_view text(const EventLog& log, std::size_t index) {
    return log.at(index).text.data();
}

// Rows "0", "1", ... so that each one can be told apart.
void addNumbered(EventLog& log, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        log.add(NotificationKind::Info, std::to_string(i), kWhen);
    }
}

}  // namespace

TEST_CASE("EventLog starts empty") {
    const EventLog log;
    CHECK(log.empty());
    CHECK(log.size() == 0);
    CHECK(log.added() == 0);
}

TEST_CASE("EventLog keeps its rows oldest first, with kind, text and time of day") {
    EventLog log;
    log.add(NotificationKind::Info, "Camera connected", kWhen);
    log.add(NotificationKind::Alert, "Someone is behind you (2 people)",
            kWhen + std::chrono::seconds(5));

    REQUIRE(log.size() == 2);
    CHECK(log.added() == 2);
    CHECK(log.at(0).kind == NotificationKind::Info);
    CHECK(text(log, 0) == "Camera connected");
    CHECK(log.at(1).kind == NotificationKind::Alert);
    CHECK(text(log, 1) == "Someone is behind you (2 people)");

    std::array<char, 9> expected{};
    formatClockTime(kWhen + std::chrono::seconds(5), expected);
    CHECK(std::string_view(log.at(1).time.data()) == expected.data());
}

TEST_CASE("A full EventLog drops its oldest row for each new one") {
    EventLog log;
    addNumbered(log, kEventLogCapacity + 2);

    CHECK(log.size() == kEventLogCapacity);
    CHECK(log.added() == kEventLogCapacity + 2);
    CHECK(text(log, 0) == "2");
    CHECK(text(log, 1) == "3");
    CHECK(text(log, kEventLogCapacity - 1) == std::to_string(kEventLogCapacity + 1));
}

TEST_CASE("EventLog::clear empties the log, and added() keeps counting") {
    EventLog log;
    addNumbered(log, kEventLogCapacity + 2);
    log.clear();
    CHECK(log.empty());
    CHECK(log.added() == kEventLogCapacity + 2);

    log.add(NotificationKind::Warning, "Camera lost", kWhen);
    REQUIRE(log.size() == 1);
    CHECK(text(log, 0) == "Camera lost");
    CHECK(log.added() == kEventLogCapacity + 3);
}

TEST_CASE("EventLog cuts text that does not fit") {
    EventLog log;
    const std::string longText(500, 'x');
    log.add(NotificationKind::Info, longText, kWhen);
    const std::size_t room = log.at(0).text.size() - 1;
    CHECK(text(log, 0) == std::string(room, 'x'));
}

TEST_CASE("EventLog::add does not allocate, also when the log is full") {
    EventLog log;
    const std::string message(200, 'x');
    log.add(NotificationKind::Info, message, kWhen);  // the time zone may load on first use
    AllocationCounter allocations;
    for (std::size_t i = 0; i < kEventLogCapacity + 10; ++i) {
        log.add(NotificationKind::Info, message, kWhen);
    }
    const std::uint64_t count = allocations.count();
    CHECK(count == 0);
}
