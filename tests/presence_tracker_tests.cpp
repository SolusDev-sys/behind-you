#include "presence_tracker.hpp"

#include <chrono>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using behind_you::PresenceAlert;
using behind_you::PresenceRules;
using behind_you::PresenceTracker;
using std::chrono::milliseconds;

namespace {

using TimePoint = PresenceTracker::Clock::time_point;

// Detector results ~50 ms apart: the inference time measured in the app (416x256 model, 1 OpenCV
// thread), which is how far apart results are while someone is being confirmed.
constexpr milliseconds kResultInterval(50);

// Feeds counts one result apart and returns which of them raised an alert (0-based indices
// within this run).
class Feed {
public:
    explicit Feed(PresenceRules rules = {}) : tracker_(rules) {}

    std::vector<int> run(std::initializer_list<int> counts) {
        return run(std::vector<int>(counts));
    }
    // The same count `times` results in a row.
    std::vector<int> repeat(int count, int times) {
        return run(std::vector<int>(static_cast<std::size_t>(times), count));
    }
    // A pause before the next result, on top of the usual interval.
    void wait(milliseconds duration) { now_ += duration; }

    // Time of the result with this index, counted over every result fed so far.
    static TimePoint at(int index, milliseconds waited = milliseconds(0)) {
        return TimePoint{} + index * kResultInterval + waited;
    }
    // The alert raised last, with its times.
    const std::optional<PresenceAlert>& lastAlert() const { return lastAlert_; }

private:
    std::vector<int> run(const std::vector<int>& counts) {
        std::vector<int> alerts;
        int index = 0;
        for (const int count : counts) {
            if (const auto alert = tracker_.update(count, now_)) {
                alerts.push_back(index);
                lastAlert_ = alert;
            }
            now_ += kResultInterval;
            ++index;
        }
        return alerts;
    }

    PresenceTracker tracker_;
    TimePoint now_{};
    std::optional<PresenceAlert> lastAlert_;
};

using Alerts = std::vector<int>;

}  // namespace

TEST_CASE("PresenceTracker alerts after three results with a second person") {
    Feed feed;
    CHECK(feed.run({1, 1, 2, 2, 2}) == Alerts{4});
}

TEST_CASE("PresenceTracker ignores a second person that flickers") {
    Feed feed;
    CHECK(feed.run({2, 2, 1, 2, 2, 1, 2, 2, 1}).empty());
}

TEST_CASE("PresenceTracker never alerts on the user alone") {
    Feed feed;
    CHECK(feed.run({1, 1, 1, 1, 1, 1, 1, 1, 1, 1}).empty());
}

TEST_CASE("PresenceTracker alerts once while someone stays behind the user") {
    Feed feed;
    CHECK(feed.run({2, 2, 2}) == Alerts{2});
    feed.wait(milliseconds(60000));  // still there a minute later: no repeat
    CHECK(feed.run({2, 2, 2, 2, 2}).empty());
}

TEST_CASE("PresenceTracker does not treat a one-result dropout as the person leaving") {
    Feed feed;
    CHECK(feed.run({2, 2, 2}) == Alerts{2});
    feed.wait(milliseconds(20000));  // past the cooldown
    CHECK(feed.run({1, 2, 2, 2, 1, 1, 2, 2, 2}).empty());
}

TEST_CASE("PresenceTracker re-arms once the second person has left") {
    Feed feed;
    CHECK(feed.run({2, 2, 2}) == Alerts{2});
    feed.wait(milliseconds(20000));
    CHECK(feed.run({1, 1, 1, 2, 2, 2}) == Alerts{5});
}

TEST_CASE("PresenceTracker holds a new episode until the cooldown ends") {
    Feed feed;
    CHECK(feed.run({2, 2, 2, 1, 1, 1}) == Alerts{2});
    // Someone else arrives right away and stays. The first alert was at 100 ms, so the 10 s
    // cooldown ends at 10100 ms: the result with index 202 overall, 196 of this run.
    CHECK(feed.repeat(2, 300) == Alerts{196});
    // The alert says how long they had been there, not just the last three results.
    REQUIRE(feed.lastAlert().has_value());
    CHECK(feed.lastAlert()->firstSeen == Feed::at(6));
}

TEST_CASE("PresenceTracker: the user leaving and coming back never alerts") {
    Feed feed;
    CHECK(feed.run({1, 1, 0, 0, 0, 0, 1, 1, 1}).empty());
}

TEST_CASE("PresenceTracker: a double box while the user walks back in does not alert") {
    Feed feed;
    CHECK(feed.run({0, 0, 2, 1, 2, 1, 1, 1}).empty());
}

TEST_CASE("PresenceTracker: two people while the user is away alert") {
    Feed feed;
    CHECK(feed.run({0, 0, 2, 2, 2}) == Alerts{4});
}

TEST_CASE("PresenceTracker clamps rules below 1 instead of alerting on empty frames") {
    // Regression: requiredResults = 0 made update() alert for results with nobody in view,
    // because an empty streak already met the requirement.
    const auto t0 = TimePoint{};

    PresenceRules noStreak;
    noStreak.requiredResults = 0;
    PresenceTracker tracker(noStreak);
    CHECK_FALSE(tracker.update(0, t0).has_value());
    CHECK_FALSE(tracker.update(1, t0 + milliseconds(50)).has_value());
    // Treated as 1: the first result with a second person alerts.
    CHECK(tracker.update(2, t0 + milliseconds(100)).has_value());

    PresenceRules nobodyNeeded;
    nobodyNeeded.minPeople = 0;
    PresenceTracker anyone(nobodyNeeded);
    for (int i = 0; i < 5; ++i) {
        CHECK_FALSE(anyone.update(0, t0 + milliseconds(50) * i).has_value());
    }
    CHECK(anyone.rules().minPeople == 1);
}

TEST_CASE("PresenceTracker does not count results on either side of a pause as in a row") {
    // Regression: two results with a second person, a 30 s camera dropout, and the first
    // result after it completed the streak: an alert from one fresh frame.
    Feed feed;
    CHECK(feed.run({2, 2}).empty());
    feed.wait(milliseconds(30000));
    CHECK(feed.run({2, 2}).empty());
    CHECK(feed.run({2}) == Alerts{0});  // the third result in a row after the pause

    // The alert counts from the first result after the pause, and nothing is known about the
    // moment they appeared.
    REQUIRE(feed.lastAlert().has_value());
    CHECK(feed.lastAlert()->firstSeen == Feed::at(2, milliseconds(30000)));
    CHECK_FALSE(feed.lastAlert()->lastUnseen.has_value());
}

TEST_CASE("PresenceTracker does not end an episode on absent results split by a pause") {
    // Regression: like the present streak, the absent streak that re-arms the tracker counted
    // results from before a dropout.
    Feed feed;
    CHECK(feed.run({2, 2, 2}) == Alerts{2});
    feed.wait(milliseconds(20000));  // past the cooldown
    CHECK(feed.run({1, 1}).empty());
    feed.wait(milliseconds(30000));
    // One result without them after the pause is still just a dropout ...
    CHECK(feed.run({1, 2, 2, 2}).empty());
    // ... three in a row are not.
    CHECK(feed.run({1, 1, 1, 2, 2, 2}) == Alerts{5});
}

TEST_CASE("PresenceTracker treats results less than maxResultGap apart as in a row") {
    PresenceRules rules;
    rules.maxResultGap = milliseconds(1000);
    Feed feed(rules);
    CHECK(feed.run({2, 2}).empty());
    feed.wait(milliseconds(900));  // 950 ms after the last result: a hiccup, not a pause
    CHECK(feed.run({2}) == Alerts{0});
}

TEST_CASE("PresenceTracker has no pause limit when maxResultGap is zero or less") {
    const auto gap = GENERATE(milliseconds(0), milliseconds(-5));
    PresenceRules rules;
    rules.maxResultGap = gap;
    Feed feed(rules);
    CHECK(feed.run({2, 2}).empty());
    feed.wait(milliseconds(30000));
    CHECK(feed.run({2}) == Alerts{0});
}

TEST_CASE("PresenceTracker reports when the people were first seen and last not seen") {
    Feed feed;
    CHECK(feed.run({1, 1, 2, 2, 2}) == Alerts{4});
    REQUIRE(feed.lastAlert().has_value());
    CHECK(feed.lastAlert()->firstSeen == Feed::at(2));
    REQUIRE(feed.lastAlert()->lastUnseen.has_value());
    CHECK(*feed.lastAlert()->lastUnseen == Feed::at(1));
}

TEST_CASE("PresenceTracker knows no last-unseen time for people there from the start") {
    Feed feed;
    CHECK(feed.run({2, 2, 2}) == Alerts{2});
    REQUIRE(feed.lastAlert().has_value());
    CHECK(feed.lastAlert()->firstSeen == Feed::at(0));
    CHECK_FALSE(feed.lastAlert()->lastUnseen.has_value());
}

TEST_CASE("PresenceTracker times the streak by its clamped rules") {
    // Regression: DetectionWorker timed the streak itself with the unclamped minPeople. With
    // minPeople = 0 every result counted as showing the people, so each alert reported the time
    // since the first result ever instead of since the first one that showed them.
    PresenceRules rules;
    rules.minPeople = 0;  // clamped to 1
    Feed feed(rules);
    CHECK(feed.run({0, 0, 0, 1, 1, 1}) == Alerts{5});
    REQUIRE(feed.lastAlert().has_value());
    CHECK(feed.lastAlert()->firstSeen == Feed::at(3));
    REQUIRE(feed.lastAlert()->lastUnseen.has_value());
    CHECK(*feed.lastAlert()->lastUnseen == Feed::at(2));
}

TEST_CASE("PresenceTracker is confirming only while a streak is building towards an alert") {
    PresenceTracker tracker;
    TimePoint now{};
    const auto feed = [&](int count) {
        const bool alert = tracker.update(count, now).has_value();
        now += kResultInterval;
        return alert;
    };
    CHECK_FALSE(tracker.confirming());
    CHECK_FALSE(feed(1));
    CHECK_FALSE(tracker.confirming());
    CHECK_FALSE(feed(2));
    CHECK(tracker.confirming());
    CHECK_FALSE(feed(2));
    CHECK(tracker.confirming());
    CHECK(feed(2));
    CHECK_FALSE(tracker.confirming());  // raised: nothing left to decide

    // The same episode goes on, dropouts included: no alert can come of these.
    CHECK_FALSE(feed(2));
    CHECK_FALSE(tracker.confirming());
    CHECK_FALSE(feed(1));
    CHECK_FALSE(feed(2));
    CHECK_FALSE(tracker.confirming());

    // A flicker is confirming until the result that contradicts it.
    PresenceTracker flicker;
    flicker.update(2, now);
    CHECK(flicker.confirming());
    flicker.update(1, now + kResultInterval);
    CHECK_FALSE(flicker.confirming());
}
