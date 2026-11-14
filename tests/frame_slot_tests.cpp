#include "frame_slot.hpp"

#include <chrono>
#include <cstdint>
#include <stop_token>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <opencv2/core.hpp>

using behind_you::FrameSlot;

namespace {

cv::Mat frameOf(int value) {
    return cv::Mat(4, 4, CV_8UC3, cv::Scalar::all(value));
}

int valueOf(const cv::Mat& frame) {
    return frame.at<cv::Vec3b>(0, 0)[0];
}

}  // namespace

TEST_CASE("FrameSlot hands out only frames newer than the caller's") {
    FrameSlot slot;
    cv::Mat out;
    std::uint64_t sequence = 0;
    CHECK_FALSE(slot.copyLatest(out, sequence));

    cv::Mat frame = frameOf(1);
    slot.publish(frame);
    REQUIRE(slot.copyLatest(out, sequence));
    CHECK(valueOf(out) == 1);
    CHECK_FALSE(slot.copyLatest(out, sequence));

    // Two publishes before the next read: only the newest is seen.
    frame = frameOf(2);
    slot.publish(frame);
    frame = frameOf(3);
    slot.publish(frame);
    REQUIRE(slot.copyLatest(out, sequence));
    CHECK(valueOf(out) == 3);
}

TEST_CASE("FrameSlot::publish swaps buffers instead of copying") {
    FrameSlot slot;
    cv::Mat first = frameOf(1);
    slot.publish(first);
    cv::Mat second = frameOf(2);
    const void* const secondData = second.data;
    slot.publish(second);
    // `second` now holds the first frame's buffer, ready for the producer to reuse.
    CHECK(second.data != secondData);
    CHECK(valueOf(second) == 1);
}

TEST_CASE("FrameSlot::waitForNewer wakes up for a published frame") {
    FrameSlot slot;
    std::stop_source stop;
    cv::Mat out;
    std::uint64_t sequence = 0;
    std::jthread producer([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        cv::Mat frame = frameOf(7);
        slot.publish(frame);
    });
    REQUIRE(slot.waitForNewer(stop.get_token(), out, sequence));
    CHECK(valueOf(out) == 7);
}

TEST_CASE("FrameSlot::waitForNewer returns false promptly when stopped with no frame") {
    FrameSlot slot;
    std::stop_source stop;
    cv::Mat out;
    std::uint64_t sequence = 0;
    bool result = true;
    std::jthread waiter([&] { result = slot.waitForNewer(stop.get_token(), out, sequence); });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    stop.request_stop();
    waiter.join();
    CHECK_FALSE(result);
}

TEST_CASE("FrameSlot::waitForNewer reports a stop even when a newer frame is waiting") {
    // Regression: wait(lock, stop, pred) returns pred(), which is true while a newer frame
    // exists. With the camera at 30 FPS and inference at ~50 ms there almost always was one,
    // so the detection thread ignored the stop and shutdown took up to 11 s.
    FrameSlot slot;
    cv::Mat frame = frameOf(1);
    slot.publish(frame);
    std::stop_source stop;
    stop.request_stop();

    cv::Mat out;
    std::uint64_t sequence = 0;
    CHECK_FALSE(slot.waitForNewer(stop.get_token(), out, sequence));
    CHECK(out.empty());
    CHECK(sequence == 0);
}
