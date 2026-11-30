#include "detection_view.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "camera_capture.hpp"
#include "detection_fakes.hpp"
#include "detection_worker.hpp"
#include "frame_slot.hpp"

using behind_you::AlertEvent;
using behind_you::CameraState;
using behind_you::Detection;
using behind_you::DetectionStats;
using behind_you::DetectionStatus;
using behind_you::detectionStatus;
using behind_you::DetectionView;
using behind_you::DetectionWorker;
using behind_you::FrameSlot;
using behind_you::kAlertDisplay;
using behind_you::logAlert;
using behind_you::logPopupShown;
using behind_you::pollDetection;
using behind_you::popupDelayMs;
using behind_you::printDetectionSummary;
using behind_you::test::eventually;
using behind_you::test::publishAndWait;
using behind_you::test::ScriptedDetector;
using behind_you::test::ThrowingDetector;
using Catch::Matchers::ContainsSubstring;

namespace {

using TimePoint = std::chrono::steady_clock::time_point;

std::string alertText(const AlertEvent& alert) {
    std::ostringstream out;
    logAlert(out, alert);
    return out.str();
}

std::string summaryText(const DetectionStats& stats) {
    std::ostringstream out;
    printDetectionSummary(out, stats);
    return out.str();
}

std::unique_ptr<DetectionWorker> scriptedWorker(const FrameSlot& slot, std::vector<int> script,
                                                std::atomic<int>& calls) {
    return std::make_unique<DetectionWorker>(
        slot, std::make_unique<ScriptedDetector>(std::move(script), calls));
}

}  // namespace

TEST_CASE("logAlert says how long the alert took, from both frames that bound it") {
    // Regression: the line gave the alerting result's inference time but called it that of
    // "the first result that showed them", and left out the wait before that result.
    AlertEvent alert;
    alert.result.people = {Detection{{100.0f, 50.0f, 200.0f, 400.0f}, 0.91f},
                           Detection{{640.4f, 80.0f, 150.0f, 300.6f}, 0.5f}};
    alert.sinceFirstSeenMs = 152.4f;
    alert.sinceLastUnseenMs = 219.0f;
    CHECK(alertText(alert) ==
          "alert: 2 people; 152 ms after taking the first frame that showed them, "
          "219 ms after the last that did not\n"
          "  person 0.91 at x=100 y=50 w=200 h=400\n"
          "  person 0.50 at x=640 y=80 w=150 h=301\n");
}

TEST_CASE("logAlert leaves out the last unseen frame when there was none") {
    AlertEvent alert;
    alert.sinceFirstSeenMs = 100.0f;
    CHECK(alertText(alert) ==
          "alert: 0 people; 100 ms after taking the first frame that showed them\n");
}

TEST_CASE("printDetectionSummary reports the rate over the time detection ran") {
    DetectionStats stats;
    stats.results = 201;
    stats.inferenceMsTotal = 10050.0;
    stats.intervals = 200;
    stats.runningTime = std::chrono::seconds(10);
    CHECK(summaryText(stats) ==
          "detection: 201 results; 20.0 FPS over 10.0 s without pauses; mean inference "
          "50.0 ms\n");
}

TEST_CASE("printDetectionSummary prints nothing without two results in a row") {
    CHECK(summaryText({}).empty());
    DetectionStats single;
    single.results = 1;
    single.inferenceMsTotal = 50.0;
    CHECK(summaryText(single).empty());
}

TEST_CASE("logPopupShown adds the popup's own delay to both of the alert's times") {
    AlertEvent alert;
    alert.raisedAt = TimePoint{} + std::chrono::seconds(50);
    alert.sinceFirstSeenMs = 152.4f;
    alert.sinceLastUnseenMs = 219.0f;

    std::ostringstream out;
    logPopupShown(out, alert, alert.raisedAt + std::chrono::milliseconds(20));
    CHECK(out.str() ==
          "popup: shown 20 ms after the alert; 172 ms after taking the first frame that showed "
          "them, 239 ms after the last that did not\n");
}

TEST_CASE("logPopupShown leaves out the last unseen frame when there was none") {
    AlertEvent alert;
    alert.raisedAt = TimePoint{} + std::chrono::seconds(50);
    alert.sinceFirstSeenMs = 100.0f;

    std::ostringstream out;
    logPopupShown(out, alert, alert.raisedAt + std::chrono::milliseconds(7));
    CHECK(out.str() ==
          "popup: shown 7 ms after the alert; 107 ms after taking the first frame that showed "
          "them\n");
}

TEST_CASE("popupDelayMs counts from the alert being raised") {
    AlertEvent alert;
    alert.raisedAt = TimePoint{} + std::chrono::seconds(50);
    CHECK(popupDelayMs(alert, alert.raisedAt + std::chrono::microseconds(23500)) == 23.5f);
    CHECK(popupDelayMs(alert, alert.raisedAt) == 0.0f);
}

TEST_CASE("pollDetection does nothing without a worker") {
    DetectionView view;
    std::ostringstream log;
    CHECK_FALSE(pollDetection(view, TimePoint{}, log));
    CHECK(log.str().empty());
    CHECK(view.alertCount == 0);
}

TEST_CASE("pollDetection reports an alert once, in the call that takes it over") {
    // The caller raises the notification on this, so it must be true exactly once per alert.
    FrameSlot slot;
    std::atomic<int> calls{0};
    const auto worker = scriptedWorker(slot, {2, 2, 2}, calls);
    DetectionView view;
    view.worker = worker.get();
    std::ostringstream log;

    // Results without an alert are not one.
    REQUIRE(publishAndWait(slot, calls));
    REQUIRE(eventually([&] {
        const bool alerted = pollDetection(view, TimePoint{}, log);
        CHECK_FALSE(alerted);
        return view.result.frameSequence == 1;
    }));

    REQUIRE(publishAndWait(slot, calls));
    REQUIRE(publishAndWait(slot, calls));
    int alerts = 0;
    REQUIRE(eventually([&] {
        alerts += pollDetection(view, TimePoint{}, log) ? 1 : 0;
        return view.alertCount == 1 && view.result.frameSequence == 3;
    }));
    CHECK(alerts == 1);
    CHECK(view.alert.result.people.size() == 2);

    for (int i = 0; i < 10; ++i) {
        CHECK_FALSE(pollDetection(view, TimePoint{}, log));
    }
}

TEST_CASE("pollDetection takes the newest result and logs each alert once") {
    FrameSlot slot;
    std::atomic<int> calls{0};
    const auto worker = scriptedWorker(slot, {2, 2, 2}, calls);
    DetectionView view;
    view.worker = worker.get();
    for (int i = 0; i < 3; ++i) {
        REQUIRE(publishAndWait(slot, calls));
    }

    const TimePoint now = TimePoint{} + std::chrono::seconds(100);
    std::ostringstream log;
    REQUIRE(eventually([&] {
        pollDetection(view, now, log);
        return view.alertCount == 1 && view.result.frameSequence == 3;
    }));
    CHECK(view.alertUntil == now + kAlertDisplay);
    CHECK(view.result.people.size() == 2);
    CHECK_THAT(log.str(), ContainsSubstring("alert: 2 people; "));
    CHECK_THAT(log.str(), ContainsSubstring("  person 0.90 at x=0 y=0 w=10 h=20\n"));

    // Nothing new: nothing more to say, and the alert keeps its end time.
    std::ostringstream again;
    pollDetection(view, now + std::chrono::seconds(1), again);
    CHECK(again.str().empty());
    CHECK(view.alertUntil == now + kAlertDisplay);
}

TEST_CASE("pollDetection passes inference failures on to the log") {
    FrameSlot slot;
    std::atomic<int> calls{0};
    const auto worker = scriptedWorker(slot, {ScriptedDetector::kFails}, calls);
    DetectionView view;
    view.worker = worker.get();
    REQUIRE(publishAndWait(slot, calls));

    std::ostringstream log;
    REQUIRE(eventually([&] {
        pollDetection(view, TimePoint{}, log);
        return !log.str().empty();
    }));
    CHECK(log.str() == "detection: inference failed: fake failure\n");
}

TEST_CASE("detectionStatus is Running only while the last result is current") {
    FrameSlot slot;
    std::atomic<int> calls{0};

    CHECK(detectionStatus(nullptr, CameraState::Running) == DetectionStatus::Off);

    SECTION("a healthy worker follows the camera") {
        const auto worker = scriptedWorker(slot, {1}, calls);
        CHECK(detectionStatus(worker.get(), CameraState::Running) == DetectionStatus::Running);
        CHECK(detectionStatus(worker.get(), CameraState::Opening) == DetectionStatus::Paused);
        CHECK(detectionStatus(worker.get(), CameraState::Retrying) == DetectionStatus::Paused);
        CHECK(detectionStatus(worker.get(), CameraState::Failed) == DetectionStatus::Paused);
    }
    SECTION("a failed frame") {
        // Regression: this case showed the last people count, boxes and FPS as live.
        const auto worker = scriptedWorker(slot, {ScriptedDetector::kFails}, calls);
        REQUIRE(publishAndWait(slot, calls));
        REQUIRE(eventually([&] { return worker->failing(); }));
        CHECK(detectionStatus(worker.get(), CameraState::Running) == DetectionStatus::Failing);
        CHECK(detectionStatus(worker.get(), CameraState::Retrying) == DetectionStatus::Paused);
    }
    SECTION("a worker that stopped after an OpenCV error") {
        DetectionWorker worker(slot, std::make_unique<ThrowingDetector>(calls));
        REQUIRE(publishAndWait(slot, calls));
        REQUIRE(eventually([&] { return worker.stopped(); }));
        CHECK(detectionStatus(&worker, CameraState::Running) == DetectionStatus::Stopped);
        CHECK(detectionStatus(&worker, CameraState::Retrying) == DetectionStatus::Stopped);
    }
}
