#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "notification_stack.hpp"

namespace behind_you {

// The newest this many rows are kept; one more drops the oldest.
inline constexpr std::size_t kEventLogCapacity = 500;

// One row of the Log pane. The kind is the row's colour, as it is a notification's.
struct EventEntry {
    NotificationKind kind = NotificationKind::Info;
    std::array<char, 9> time{};  // local "HH:MM:SS", taken when the row was added
    std::array<char, 96> text{};
};

// What happened while the app ran (alerts, the camera and detection coming and going), for
// the Log pane. Rows are in buffers allocated once, up front, so adding one never allocates;
// text that does not fit is cut. Only touched by the UI thread.
class EventLog {
public:
    using WallClock = std::chrono::system_clock;

    EventLog();

    // `when` is wall-clock time: the row shows the time of day it happened.
    void add(NotificationKind kind, std::string_view text, WallClock::time_point when);
    void clear();

    std::size_t size() const { return count_; }
    bool empty() const { return count_ == 0; }
    // Oldest first: 0 is the oldest row kept, size() - 1 the newest. `index` < size().
    const EventEntry& at(std::size_t index) const;

    // Rows ever added, those since cleared or dropped included: a reader that remembers it can
    // tell that a row has arrived even when the log is full and its size stays the same.
    std::uint64_t added() const { return added_; }

private:
    std::vector<EventEntry> entries_;  // kEventLogCapacity, used as a ring
    std::size_t first_ = 0;            // where the oldest row is
    std::size_t count_ = 0;
    std::uint64_t added_ = 0;
};

}  // namespace behind_you
