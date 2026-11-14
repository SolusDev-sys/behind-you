#pragma once

#include <chrono>
#include <optional>

namespace behind_you {

// Spaces out the detection thread's inferences. The camera delivers frames faster than
// inference uses them, so without this a frame is always waiting and one core never idles.
// Pure logic with the time passed in, so it is testable without sleeping.
//
// Starts follow a fixed schedule, one per interval, instead of each being timed from the one
// before. A wait ends late by up to a timer tick (15.6 ms by default on Windows); timed from
// the previous start, that lateness would add to every interval and pull the rate well under
// the one asked for. On a schedule a late start is followed by a shorter wait.
class InferencePacer {
public:
    using Clock = std::chrono::steady_clock;

    // `interval` between starts; zero or less means no pacing.
    explicit InferencePacer(Clock::duration interval) : interval_(interval) {}

    // Call when an inference starts. Returns the earliest time the next one may start.
    Clock::time_point nextStart(Clock::time_point start);

    // Drop the schedule; the next start begins a new one. For when starts stopped following
    // it on purpose.
    void reset() { due_.reset(); }

private:
    Clock::duration interval_;
    std::optional<Clock::time_point> due_;  // when the last start was scheduled
};

}  // namespace behind_you
