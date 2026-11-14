#include "presence_tracker.hpp"

#include <algorithm>

namespace behind_you {

namespace {

// Values below 1 are clamped: requiredResults 0 would alert on results with nobody in view
// (an empty streak already "meets" it), and minPeople 0 counts an empty frame as present.
PresenceRules sanitized(PresenceRules rules) {
    rules.minPeople = std::max(rules.minPeople, 1);
    rules.requiredResults = std::max(rules.requiredResults, 1);
    rules.maxResultGap = std::max(rules.maxResultGap, std::chrono::milliseconds(0));
    return rules;
}

}  // namespace

PresenceTracker::PresenceTracker(PresenceRules rules) : rules_(sanitized(rules)) {}

std::optional<PresenceAlert> PresenceTracker::update(int personCount, Clock::time_point now) {
    const bool afterPause = lastResult_ && rules_.maxResultGap.count() > 0 &&
                            now - *lastResult_ > rules_.maxResultGap;
    if (afterPause) {
        presentStreak_ = 0;
        absentStreak_ = 0;
    }
    // A result from before a pause says nothing about when someone came into view.
    const std::optional<Clock::time_point> previous = afterPause ? std::nullopt : lastResult_;
    lastResult_ = now;

    // Streaks saturate at requiredResults, so they never overflow during a long episode.
    if (personCount >= rules_.minPeople) {
        if (presentStreak_ == 0) {
            streakStart_ = now;
            beforeStreak_ = previous;
        }
        presentStreak_ = std::min(presentStreak_ + 1, rules_.requiredResults);
        absentStreak_ = 0;
    } else {
        absentStreak_ = std::min(absentStreak_ + 1, rules_.requiredResults);
        presentStreak_ = 0;
        if (absentStreak_ >= rules_.requiredResults) {
            episodeAlerted_ = false;
        }
    }

    const bool cooledDown = !everAlerted_ || now - lastAlert_ >= rules_.cooldown;
    if (presentStreak_ >= rules_.requiredResults && !episodeAlerted_ && cooledDown) {
        episodeAlerted_ = true;
        everAlerted_ = true;
        lastAlert_ = now;
        return PresenceAlert{streakStart_, beforeStreak_};
    }
    return std::nullopt;
}

}  // namespace behind_you
