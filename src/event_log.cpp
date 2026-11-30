#include "event_log.hpp"

#include "clock_text.hpp"
#include "fixed_text.hpp"

namespace behind_you {

EventLog::EventLog() : entries_(kEventLogCapacity) {}

void EventLog::add(NotificationKind kind, std::string_view text, WallClock::time_point when) {
    EventEntry* entry = nullptr;
    if (count_ < entries_.size()) {
        entry = &entries_[(first_ + count_) % entries_.size()];
        ++count_;
    } else {
        // Full: the new row takes the oldest one's place, and the next oldest becomes the first.
        entry = &entries_[first_];
        first_ = (first_ + 1) % entries_.size();
    }
    entry->kind = kind;
    formatClockTime(when, entry->time);
    copyTruncated(text, entry->text);
    ++added_;
}

void EventLog::clear() {
    first_ = 0;
    count_ = 0;
}

const EventEntry& EventLog::at(std::size_t index) const {
    return entries_[(first_ + index) % entries_.size()];
}

}  // namespace behind_you
