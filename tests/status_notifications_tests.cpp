#include "status_notifications.hpp"

#include <chrono>
#include <string_view>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "camera_capture.hpp"
#include "detection_view.hpp"
#include "detection_worker.hpp"
#include "notification_stack.hpp"

using behind_you::addAlertNotification;
using behind_you::AlertEvent;
using behind_you::CameraState;
using behind_you::Detection;
using behind_you::DetectionStatus;
using behind_you::Notification;
using behind_you::NotificationKind;
using behind_you::NotificationStack;
using behind_you::StatusWatcher;

namespace {

using TimePoint = NotificationStack::Clock::time_point;

constexpr TimePoint kNow = TimePoint{} + std::chrono::seconds(100);

std::string_view title(const Notification& notification) {
    return notification.title.data();
}

std::string_view text(const Notification& notification) {
    return notification.text.data();
}

// A watcher fed one state at a time, with detection running unless said otherwise.
struct Watch {
    StatusWatcher watcher;
    NotificationStack stack;

    void camera(CameraState state, DetectionStatus detection = DetectionStatus::Running) {
        watcher.update(state, detection, kNow, stack);
    }
    const Notification& last() const { return stack.items().back(); }
};

}  // namespace

TEST_CASE("addAlertNotification says someone is behind the user and how many are in view") {
    NotificationStack stack;
    AlertEvent alert;
    alert.result.people.assign(3, Detection{});

    addAlertNotification(stack, alert, kNow);

    REQUIRE(stack.items().size() == 1);
    const Notification& shown = stack.items()[0];
    CHECK(shown.kind == NotificationKind::Alert);
    CHECK(title(shown) == "Someone is behind you");
    CHECK(text(shown) == "3 people in view");
    CHECK(shown.shownAt == kNow);
}

TEST_CASE("StatusWatcher says nothing about a normal start") {
    Watch watch;
    watch.camera(CameraState::Opening, DetectionStatus::Paused);
    watch.camera(CameraState::Opening, DetectionStatus::Paused);
    watch.camera(CameraState::Running);
    watch.camera(CameraState::Running);
    CHECK(watch.stack.empty());
}

TEST_CASE("StatusWatcher says nothing when the camera is already running at the first look") {
    Watch watch;
    watch.camera(CameraState::Running);
    CHECK(watch.stack.empty());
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

    // The first call only starts the clock.
    demo.update(kNow, stack);
    demo.update(kNow + milliseconds(999), stack);
    CHECK(stack.empty());

    demo.update(kNow + milliseconds(1000), stack);
    REQUIRE(stack.items().size() == 1);
    CHECK(stack.items()[0].kind == NotificationKind::Info);
    CHECK(stack.items()[0].shownAt == kNow + milliseconds(1000));

    demo.update(kNow + milliseconds(1999), stack);
    CHECK(stack.items().size() == 1);
    demo.update(kNow + milliseconds(2000), stack);
    REQUIRE(stack.items().size() == 2);
    CHECK(stack.items()[1].kind == NotificationKind::Warning);

    demo.update(kNow + milliseconds(3000), stack);
    REQUIRE(stack.items().size() == 3);
    CHECK(stack.items()[2].kind == NotificationKind::Alert);
    CHECK(title(stack.items()[2]) == "Someone is behind you");

    // All three are up together: the first is held for longer than the others take to come.
    stack.expire(kNow + milliseconds(3000));
    CHECK(stack.items().size() == 3);

    // And that is all of them.
    for (int second = 4; second < 20; ++second) {
        demo.update(kNow + second * milliseconds(1000), stack);
    }
    CHECK(stack.items().size() == 3);
}
