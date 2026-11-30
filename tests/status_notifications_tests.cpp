#include "status_notifications.hpp"

#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "camera_capture.hpp"
#include "detection_view.hpp"
#include "detection_worker.hpp"
#include "event_log.hpp"
#include "notification_stack.hpp"

using behind_you::AlertEvent;
using behind_you::CameraState;
using behind_you::Detection;
using behind_you::DetectionStatus;
using behind_you::EventLog;
using behind_you::EventSinks;
using behind_you::EventTime;
using behind_you::Notification;
using behind_you::NotificationKind;
using behind_you::NotificationStack;
using behind_you::reportAlert;
using behind_you::StatusWatcher;
using Rows = std::vector<std::string>;

namespace {

using TimePoint = NotificationStack::Clock::time_point;

constexpr TimePoint kNow = TimePoint{} + std::chrono::seconds(100);
const EventLog::WallClock::time_point kWall =
    EventLog::WallClock::time_point{} + std::chrono::hours(24 * 365 * 50);

EventTime at(TimePoint steady) {
    return {steady, kWall};
}

std::string_view title(const Notification& notification) {
    return notification.title.data();
}

std::string_view text(const Notification& notification) {
    return notification.text.data();
}

// The log's texts, oldest first.
Rows rows(const EventLog& log) {
    Rows texts;
    for (std::size_t i = 0; i < log.size(); ++i) {
        texts.emplace_back(log.at(i).text.data());
    }
    return texts;
}

// A watcher fed one state at a time, with detection running unless said otherwise.
struct Watch {
    StatusWatcher watcher;
    NotificationStack stack;
    EventLog log;

    void camera(CameraState state, DetectionStatus detection = DetectionStatus::Running) {
        watcher.update(state, detection, at(kNow), {stack, log});
    }
    const Notification& last() const { return stack.items().back(); }
};

}  // namespace

TEST_CASE("reportAlert says someone is behind the user and how many are in view") {
    NotificationStack stack;
    EventLog log;
    AlertEvent alert;
    alert.result.people.assign(3, Detection{});

    reportAlert(alert, at(kNow), {stack, log});

    REQUIRE(stack.items().size() == 1);
    const Notification& shown = stack.items()[0];
    CHECK(shown.kind == NotificationKind::Alert);
    CHECK(title(shown) == "Someone is behind you");
    CHECK(text(shown) == "3 people in view");
    CHECK(shown.shownAt == kNow);

    REQUIRE(log.size() == 1);
    CHECK(log.at(0).kind == NotificationKind::Alert);
    CHECK(rows(log) == Rows{"Someone is behind you (3 people)"});
}

TEST_CASE("StatusWatcher raises no notification for a normal start, and logs it once") {
    Watch watch;
    watch.camera(CameraState::Opening, DetectionStatus::Paused);
    watch.camera(CameraState::Opening, DetectionStatus::Paused);
    CHECK(watch.log.empty());

    watch.camera(CameraState::Running);
    watch.camera(CameraState::Running);
    CHECK(watch.stack.empty());
    CHECK(rows(watch.log) == Rows{"Camera connected", "Detection started"});
    CHECK(watch.log.at(0).kind == NotificationKind::Info);
    CHECK(watch.log.at(1).kind == NotificationKind::Info);
}

TEST_CASE("StatusWatcher says nothing when the camera is already running at the first look") {
    Watch watch;
    watch.camera(CameraState::Running);
    CHECK(watch.stack.empty());
    CHECK(rows(watch.log) == Rows{"Camera connected", "Detection started"});
}

TEST_CASE("StatusWatcher logs every notification it raises, in one line each") {
    Watch watch;
    watch.camera(CameraState::Opening, DetectionStatus::Paused);
    watch.camera(CameraState::Retrying, DetectionStatus::Paused);
    watch.camera(CameraState::Running);
    watch.camera(CameraState::Retrying, DetectionStatus::Paused);
    watch.camera(CameraState::Running);
    watch.camera(CameraState::Running, DetectionStatus::Stopped);
    watch.camera(CameraState::Failed, DetectionStatus::Stopped);

    CHECK(watch.stack.items().size() == 3);  // the stack keeps the newest three
    CHECK(rows(watch.log) == Rows{"Camera not available", "Camera connected", "Detection started",
                                  "Camera lost", "Camera reconnected",
                                  "Detection stopped after an error",
                                  "Camera stopped after an error"});
    CHECK(watch.log.at(0).kind == NotificationKind::Warning);
    CHECK(watch.log.at(1).kind == NotificationKind::Info);
    CHECK(watch.log.at(6).kind == NotificationKind::Warning);
}

TEST_CASE("StatusWatcher logs detection that is off once, without a notification") {
    Watch watch;
    watch.camera(CameraState::Opening, DetectionStatus::Off);
    watch.camera(CameraState::Running, DetectionStatus::Off);
    watch.camera(CameraState::Running, DetectionStatus::Off);

    CHECK(watch.stack.empty());
    CHECK(rows(watch.log) == Rows{"Detection off: model not loaded", "Camera connected"});
    CHECK(watch.log.at(0).kind == NotificationKind::Warning);
}

TEST_CASE("StatusWatcher logs that detection started once, not after every pause") {
    Watch watch;
    watch.camera(CameraState::Running);
    watch.camera(CameraState::Retrying, DetectionStatus::Paused);
    watch.camera(CameraState::Running);
    watch.camera(CameraState::Running, DetectionStatus::Failing);
    watch.camera(CameraState::Running);

    CHECK(rows(watch.log) ==
          Rows{"Camera connected", "Detection started", "Camera lost", "Camera reconnected"});
}

TEST_CASE("StatusWatcher reports a lost camera once, and its return") {
    Watch watch;
    watch.camera(CameraState::Running);

    watch.camera(CameraState::Retrying, DetectionStatus::Paused);
    REQUIRE(watch.stack.items().size() == 1);
    CHECK(watch.last().kind == NotificationKind::Warning);
    CHECK(title(watch.last()) == "Camera lost");
    CHECK(text(watch.last()) == "Detection is paused until it returns.");

    // Still lost: nothing more to say, however long it lasts.
    for (int i = 0; i < 100; ++i) {
        watch.camera(CameraState::Retrying, DetectionStatus::Paused);
    }
    CHECK(watch.stack.items().size() == 1);

    watch.camera(CameraState::Running);
    REQUIRE(watch.stack.items().size() == 2);
    CHECK(watch.last().kind == NotificationKind::Info);
    CHECK(title(watch.last()) == "Camera reconnected");
    CHECK(text(watch.last()) == "Frames are arriving again.");

    watch.camera(CameraState::Running);
    CHECK(watch.stack.items().size() == 2);
}

TEST_CASE("StatusWatcher reports every loss of the camera, not only the first") {
    Watch watch;
    watch.camera(CameraState::Running);
    watch.camera(CameraState::Retrying);
    watch.camera(CameraState::Running);
    watch.camera(CameraState::Retrying);

    REQUIRE(watch.stack.items().size() == 3);
    CHECK(title(watch.stack.items()[0]) == "Camera lost");
    CHECK(title(watch.stack.items()[1]) == "Camera reconnected");
    CHECK(title(watch.stack.items()[2]) == "Camera lost");
}

TEST_CASE("StatusWatcher tells a camera that never delivered from one that was lost") {
    Watch watch;
    watch.camera(CameraState::Opening, DetectionStatus::Paused);

    watch.camera(CameraState::Retrying, DetectionStatus::Paused);
    REQUIRE(watch.stack.items().size() == 1);
    CHECK(watch.last().kind == NotificationKind::Warning);
    CHECK(title(watch.last()) == "Camera not available");

    watch.camera(CameraState::Running);
    REQUIRE(watch.stack.items().size() == 2);
    CHECK(watch.last().kind == NotificationKind::Info);
    CHECK(title(watch.last()) == "Camera connected");
    CHECK(text(watch.last()) == "Frames are arriving.");
}

TEST_CASE("StatusWatcher reports a camera that is not available at the first look") {
    Watch watch;
    watch.camera(CameraState::Retrying, DetectionStatus::Paused);
    REQUIRE(watch.stack.items().size() == 1);
    CHECK(title(watch.last()) == "Camera not available");
}

TEST_CASE("StatusWatcher does not promise detection when there is none to pause") {
    const DetectionStatus detection =
        GENERATE(DetectionStatus::Off, DetectionStatus::Stopped);
    Watch watch;
    watch.camera(CameraState::Running, DetectionStatus::Off);
    watch.camera(CameraState::Retrying, detection);

    // With Stopped, the stop itself is reported too; the camera's notification comes first.
    REQUIRE_FALSE(watch.stack.empty());
    CHECK(title(watch.stack.items()[0]) == "Camera lost");
    CHECK(text(watch.stack.items()[0]) == "The preview is paused until it returns.");
}

TEST_CASE("StatusWatcher reports a capture thread that ended with an error") {
    Watch watch;
    watch.camera(CameraState::Running);
    watch.camera(CameraState::Failed, DetectionStatus::Paused);

    REQUIRE(watch.stack.items().size() == 1);
    CHECK(watch.last().kind == NotificationKind::Warning);
    CHECK(title(watch.last()) == "Camera stopped");
    CHECK(text(watch.last()) == "An error ended capture. See the console.");

    watch.camera(CameraState::Failed, DetectionStatus::Paused);
    CHECK(watch.stack.items().size() == 1);
}

TEST_CASE("StatusWatcher reports that detection stopped, once") {
    Watch watch;
    watch.camera(CameraState::Running);

    watch.camera(CameraState::Running, DetectionStatus::Stopped);
    REQUIRE(watch.stack.items().size() == 1);
    CHECK(watch.last().kind == NotificationKind::Warning);
    CHECK(title(watch.last()) == "Detection stopped");
    CHECK(text(watch.last()) == "An error ended detection. See the console.");

    for (int i = 0; i < 100; ++i) {
        watch.camera(CameraState::Running, DetectionStatus::Stopped);
    }
    CHECK(watch.stack.items().size() == 1);
}

TEST_CASE("StatusWatcher stays quiet about detection that is off, paused or failing") {
    // Off is the state from the start (no model) and is on screen at launch; Paused follows
    // the camera, which is reported; Failing is a frame that could not be processed, which
    // the console's failure bursts cover.
    Watch watch;
    watch.camera(CameraState::Running, DetectionStatus::Off);
    watch.camera(CameraState::Running, DetectionStatus::Paused);
    watch.camera(CameraState::Running, DetectionStatus::Failing);
    watch.camera(CameraState::Running, DetectionStatus::Running);
    CHECK(watch.stack.empty());
}

TEST_CASE("NotificationDemo raises one notification of each kind, a second apart") {
    using behind_you::NotificationDemo;
    using std::chrono::milliseconds;
    NotificationDemo demo;
    NotificationStack stack;
    EventLog log;
    const EventSinks sinks{stack, log};

    // The first call only starts the clock.
    demo.update(at(kNow), sinks);
    demo.update(at(kNow + milliseconds(999)), sinks);
    CHECK(stack.empty());

    demo.update(at(kNow + milliseconds(1000)), sinks);
    REQUIRE(stack.items().size() == 1);
    CHECK(stack.items()[0].kind == NotificationKind::Info);
    CHECK(stack.items()[0].shownAt == kNow + milliseconds(1000));

    demo.update(at(kNow + milliseconds(1999)), sinks);
    CHECK(stack.items().size() == 1);
    demo.update(at(kNow + milliseconds(2000)), sinks);
    REQUIRE(stack.items().size() == 2);
    CHECK(stack.items()[1].kind == NotificationKind::Warning);

    demo.update(at(kNow + milliseconds(3000)), sinks);
    REQUIRE(stack.items().size() == 3);
    CHECK(stack.items()[2].kind == NotificationKind::Alert);
    CHECK(title(stack.items()[2]) == "Someone is behind you");

    // All three are up together: the first is held for longer than the others take to come.
    stack.expire(kNow + milliseconds(3000));
    CHECK(stack.items().size() == 3);

    // And that is all of them.
    for (int second = 4; second < 20; ++second) {
        demo.update(at(kNow + second * milliseconds(1000)), sinks);
    }
    CHECK(stack.items().size() == 3);

    // Each has its log row, marked as a demo: the log outlives the notifications, and a row
    // saying someone was behind the user must not be mistaken for a real one.
    CHECK(rows(log) == Rows{"Camera reconnected (demo)", "Camera lost (demo)",
                            "Someone is behind you (demo, 2 people)"});
}
