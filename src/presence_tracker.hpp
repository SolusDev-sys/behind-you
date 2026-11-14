#pragma once

#include <chrono>
#include <optional>

#include "camera_recovery.hpp"

namespace behind_you {

struct PresenceRules {
    // The user is always in frame, so an alert needs at least one more person.
    int minPeople = 2;
    // Consecutive detector results that must agree before the state changes (no flicker).
    // In the app an inference takes ~50 ms (416x256 model, 1 OpenCV thread) and the results
    // that confirm someone are not paced, so 3 of them take ~150 ms from the first frame that
    // shows the person. That frame is taken up to one pacing interval (kDetectionInterval, plus
    // a timer tick) after they appear: ~150-215 ms in all, inside the ~250 ms popup budget but
    // with little room. Raising this costs ~50 ms per result.
    int requiredResults = 3;
    // Minimum time between two alerts.
    std::chrono::milliseconds cooldown{10000};
    // Results further apart than this are not "in a row": the camera paused (stall, reopen) or
    // inference kept failing, and nobody knows what was in view meanwhile. The default is what
    // the camera itself calls a stall. Zero or less means no limit.
    std::chrono::milliseconds maxResultGap = RecoveryTimings{}.stallTimeout;
};

// What PresenceTracker::update reports with the result that raises an alert.
struct PresenceAlert {
    using Clock = std::chrono::steady_clock;

    // Time of the first of the results in a row that showed the people.
    Clock::time_point firstSeen;
    // Time of the result just before that one, which did not show them: they came into view
    // between the two. Empty if there was no such result (start-up, or a pause before it).
    std::optional<Clock::time_point> lastUnseen;
};

// Decides when to alert from the person count of each detector result. Pure logic with the
// time passed in, so it is testable without a camera.
//
// An alert fires when minPeople are seen for requiredResults results in a row, at most once
// per episode: the count must drop below minPeople for requiredResults results in a row before
// the next one can fire (a one-result dropout while someone stands behind the user does not
// count), and never within the cooldown of the previous alert.
//
// Results on either side of a pause (see PresenceRules::maxResultGap) are not in a row: both
// streaks start again after it, so neither an alert nor the end of an episode can rest on
// results from before it. The episode itself outlasts a pause.
class PresenceTracker {
public:
    using Clock = std::chrono::steady_clock;

    explicit PresenceTracker(PresenceRules rules = {});

    // Feed one detector result and the time it stands for (taken at the same point of every
    // result, e.g. when its frame was taken). Returns the alert if this result raises one.
    std::optional<PresenceAlert> update(int personCount, Clock::time_point now);

    // True while results in a row are adding up to an alert that has not been raised yet: the
    // next few results decide it, so whoever produces them should not hold them back.
    bool confirming() const {
        return presentStreak_ > 0 && presentStreak_ < rules_.requiredResults && !episodeAlerted_;
    }

    // The rules in use: those given, with out-of-range values clamped.
    const PresenceRules& rules() const { return rules_; }

private:
    PresenceRules rules_;
    int presentStreak_ = 0;
    int absentStreak_ = 0;
    bool episodeAlerted_ = false;
    bool everAlerted_ = false;
    Clock::time_point lastAlert_{};
    std::optional<Clock::time_point> lastResult_;
    // Of the current present streak: its first result, and the result before that one.
    Clock::time_point streakStart_{};
    std::optional<Clock::time_point> beforeStreak_;
};

}  // namespace behind_you
