#include "detection_worker.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <sstream>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <opencv2/core.hpp>

#include "detection_fakes.hpp"
#include "frame_slot.hpp"
#include "person_detector.hpp"
#include "yolo_postprocess.hpp"

using behind_you::AlertEvent;
using behind_you::Detection;
using behind_you::DetectionResult;
using behind_you::DetectionWorker;
using behind_you::Detector;
using behind_you::FrameSlot;

using behind_you::PresenceRules;
using behind_you::test::alertRaised;
using behind_you::test::eventually;
using behind_you::test::publishAndWait;
using behind_you::test::ThrowingDetector;
using FakeDetector = behind_you::test::ScriptedDetector;
using namespace std::chrono_literals;

TEST_CASE("DetectionWorker publishes nothing without frames and stops promptly") {
    FrameSlot slot;
    std::atomic<int> calls{0};
    auto worker = std::make_unique<DetectionWorker>(
        slot, std::make_unique<FakeDetector>(std::vector<int>{}, calls));
    std::this_thread::sleep_for(50ms);

    DetectionResult result;
    std::uint64_t sequence = 0;
    CHECK_FALSE(worker->copyLatest(result, sequence));
    CHECK(worker->detectionFps() == 0.0f);
    CHECK(calls.load() == 0);

    // The thread is blocked waiting for a frame; destruction must interrupt that wait.
    const auto start = std::chrono::steady_clock::now();
    worker.reset();
    CHECK(std::chrono::steady_clock::now() - start < 250ms);
}

TEST_CASE("DetectionWorker reports that it stopped after an OpenCV error") {
    // Regression: the thread logged and exited, but readers kept the last FPS and results
    // with nothing to tell them detection was over.
    FrameSlot slot;
    std::atomic<int> calls{0};
    DetectionWorker worker(slot, std::make_unique<ThrowingDetector>(calls));
    CHECK_FALSE(worker.stopped());

    REQUIRE(publishAndWait(slot, calls));
    const auto deadline = std::chrono::steady_clock::now() + 200ms;
    while (!worker.stopped() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    CHECK(worker.stopped());
    CHECK(worker.detectionFps() == 0.0f);
}

TEST_CASE("DetectionWorker raises an alert with nobody reading its results") {
    // Regression: the alert decision ran on the UI thread after beginFrame(), so nothing
    // alerted while the window was minimized or covered (beginFrame() returns false then).
    FrameSlot slot;
    std::atomic<int> calls{0};
    DetectionWorker worker(slot, std::make_unique<FakeDetector>(std::vector<int>{2, 2, 2}, calls));
    for (int i = 0; i < 3; ++i) {
        REQUIRE(publishAndWait(slot, calls));
    }

    AlertEvent alert;
    std::uint64_t alertCount = 0;
    REQUIRE(alertRaised(worker, alert, alertCount));
    CHECK(alertCount == 1);
    CHECK(alert.result.people.size() == 2);
    CHECK(alert.result.frameSequence == 3);
    CHECK(alert.sinceFirstSeenMs >= 0.0f);
    CHECK_FALSE(alert.sinceLastUnseenMs.has_value());  // they were there from the first frame
}

TEST_CASE("DetectionWorker judges every result in a row, not the ones a reader saw") {
    // Regression: the UI fed the tracker only the newest result per UI frame, so a dropout
    // between two reads (2, 2, [1], 2, 2) went unseen and counted as five in a row.
    FrameSlot slot;
    std::atomic<int> calls{0};
    DetectionWorker worker(
        slot, std::make_unique<FakeDetector>(std::vector<int>{2, 2, 1, 2, 2, 2}, calls));
    AlertEvent alert;
    std::uint64_t alertCount = 0;
    for (int i = 0; i < 5; ++i) {
        REQUIRE(publishAndWait(slot, calls));
    }
    CHECK_FALSE(alertRaised(worker, alert, alertCount));

    // The third 2 in a row after the dropout does alert.
    REQUIRE(publishAndWait(slot, calls));
    REQUIRE(alertRaised(worker, alert, alertCount));
    CHECK(alert.result.frameSequence == 6);
}

TEST_CASE("DetectionWorker reports a failed frame instead of leaving the last result current") {
    // Regression: when detect() returned false the loop just went on, so readers kept the last
    // people count, boxes and FPS with nothing to tell them these were stale.
    FrameSlot slot;
    std::atomic<int> calls{0};
    const int fails = FakeDetector::kFails;
    DetectionWorker worker(slot,
                           std::make_unique<FakeDetector>(std::vector<int>{1, fails, 1}, calls));
    DetectionResult result;
    std::uint64_t sequence = 0;
    REQUIRE(publishAndWait(slot, calls));
    REQUIRE(eventually([&] { return worker.copyLatest(result, sequence); }));
    CHECK_FALSE(worker.failing());

    REQUIRE(publishAndWait(slot, calls));
    REQUIRE(eventually([&] { return worker.failing(); }));
    CHECK(worker.detectionFps() == 0.0f);
    CHECK_FALSE(worker.copyLatest(result, sequence));
    std::ostringstream log;
    worker.printFailures(log);
    CHECK(log.str() == "detection: inference failed: fake failure\n");

    REQUIRE(publishAndWait(slot, calls));
    REQUIRE(eventually([&] { return !worker.failing(); }));
    CHECK(worker.copyLatest(result, sequence));
}

TEST_CASE("DetectionWorker counts every result itself, whoever reads them") {
    // Regression: the exit summary counted the results the UI thread happened to poll.
    FrameSlot slot;
    std::atomic<int> calls{0};
    const int fails = FakeDetector::kFails;
    DetectionWorker worker(
        slot, std::make_unique<FakeDetector>(std::vector<int>{1, 1, fails, 1, 1}, calls));
    for (int i = 0; i < 5; ++i) {
        REQUIRE(publishAndWait(slot, calls));
    }
    REQUIRE(eventually([&] { return worker.stats().results == 4; }));
    const behind_you::DetectionStats stats = worker.stats();
    // The interval across the failed frame is not time detection was running.
    CHECK(stats.intervals == 2);
    CHECK(stats.runningTime.count() > 0.0);
}

TEST_CASE("DetectionWorker times an alert from the first frame that showed the people") {
    // Regression: the worker timed the streak with its own unclamped copy of minPeople; with
    // minPeople = 0 it never restarted, and alerts reported the time since the worker started.
    PresenceRules rules;
    rules.minPeople = 0;  // the tracker clamps this to 1
    FrameSlot slot;
    std::atomic<int> calls{0};
    DetectionWorker worker(
        slot, std::make_unique<FakeDetector>(std::vector<int>{0, 0, 1, 1, 1}, calls), rules);
    REQUIRE(publishAndWait(slot, calls));
    REQUIRE(publishAndWait(slot, calls));
    std::this_thread::sleep_for(300ms);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(publishAndWait(slot, calls));
    }
    AlertEvent alert;
    std::uint64_t alertCount = 0;
    REQUIRE(alertRaised(worker, alert, alertCount));
    CHECK(alert.sinceFirstSeenMs < 250.0f);
    REQUIRE(alert.sinceLastUnseenMs.has_value());
    CHECK(*alert.sinceLastUnseenMs - alert.sinceFirstSeenMs >= 299.0f);
}

TEST_CASE("DetectionWorker stamps an alert with the time it was raised") {
    // The popup's delay is measured from this stamp, so it must be the moment of the alert:
    // after the frames that raised it were published, and no later than it could be read.
    FrameSlot slot;
    std::atomic<int> calls{0};
    DetectionWorker worker(slot,
                           std::make_unique<FakeDetector>(std::vector<int>{2, 2, 2}, calls));
    const auto before = std::chrono::steady_clock::now();
    for (int i = 0; i < 3; ++i) {
        REQUIRE(publishAndWait(slot, calls));
    }
    AlertEvent alert;
    std::uint64_t alertCount = 0;
    REQUIRE(alertRaised(worker, alert, alertCount));
    const auto after = std::chrono::steady_clock::now();

    CHECK(alert.raisedAt > before);
    CHECK(alert.raisedAt <= after);
}

TEST_CASE("DetectionWorker does not complete a streak across a pause") {
    // Regression: results before and after a camera dropout counted as consecutive.
    PresenceRules rules;
    rules.maxResultGap = 300ms;
    FrameSlot slot;
    std::atomic<int> calls{0};
    DetectionWorker worker(
        slot, std::make_unique<FakeDetector>(std::vector<int>{2, 2, 2, 2, 2}, calls), rules);
    AlertEvent alert;
    std::uint64_t alertCount = 0;
    REQUIRE(publishAndWait(slot, calls));
    REQUIRE(publishAndWait(slot, calls));
    std::this_thread::sleep_for(700ms);
    REQUIRE(publishAndWait(slot, calls));
    CHECK_FALSE(alertRaised(worker, alert, alertCount));
    REQUIRE(publishAndWait(slot, calls));
    REQUIRE(publishAndWait(slot, calls));
    CHECK(alertRaised(worker, alert, alertCount));
}

TEST_CASE("DetectionWorker spaces inferences out when frames are always waiting") {
    // Regression: with the camera faster than inference a frame was always waiting, so the
    // loop never blocked and kept a core busy for as long as the app ran.
    FrameSlot slot;
    std::atomic<int> calls{0};
    DetectionWorker worker(slot, std::make_unique<FakeDetector>(std::vector<int>{}, calls), {},
                           50ms);
    int published = 0;
    const auto end = std::chrono::steady_clock::now() + 500ms;
    while (std::chrono::steady_clock::now() < end) {
        cv::Mat frame(4, 4, CV_8UC3, cv::Scalar::all(0));
        slot.publish(frame);
        ++published;
        std::this_thread::sleep_for(1ms);
    }
    const int inferences = calls.load();
    CAPTURE(published, inferences);
    // One per 50 ms for 500 ms. Unpaced, the instant fake would run once per published frame.
    CHECK(published > 20);
    CHECK(inferences >= 5);
    CHECK(inferences <= 12);
}

TEST_CASE("DetectionWorker does not hold results back while confirming a second person") {
    // A paced second result would come after 10 s, far past what publishAndWait waits.
    FrameSlot slot;
    std::atomic<int> calls{0};
    DetectionWorker worker(slot, std::make_unique<FakeDetector>(std::vector<int>{2, 2, 2}, calls),
                           {}, 10s);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(publishAndWait(slot, calls));
    }
    AlertEvent alert;
    std::uint64_t alertCount = 0;
    CHECK(alertRaised(worker, alert, alertCount));
}

TEST_CASE("DetectionWorker stops promptly while it waits out its interval") {
    FrameSlot slot;
    std::atomic<int> calls{0};
    auto worker = std::make_unique<DetectionWorker>(
        slot, std::make_unique<FakeDetector>(std::vector<int>{1}, calls), PresenceRules{}, 10s);
    REQUIRE(publishAndWait(slot, calls));
    std::this_thread::sleep_for(20ms);  // now waiting for its next start, 10 s away

    const auto start = std::chrono::steady_clock::now();
    worker.reset();
    CHECK(std::chrono::steady_clock::now() - start < 250ms);
}
