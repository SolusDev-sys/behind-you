#include "camera_capture.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string_view>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <opencv2/core.hpp>

using behind_you::CameraCapture;
using behind_you::CameraState;
using behind_you::toString;

namespace {

// No laptop has this many cameras, so opening it fails without depending on real hardware.
constexpr int kMissingDeviceIndex = 63;

}  // namespace

TEST_CASE("CameraCapture keeps retrying a missing device and still shuts down promptly") {
    auto camera = std::make_unique<CameraCapture>(kMissingDeviceIndex);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (camera->state() == CameraState::Opening &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    CHECK(camera->state() == CameraState::Retrying);

    cv::Mat frame;
    std::uint64_t sequence = 0;
    CHECK_FALSE(camera->copyLatest(frame, sequence));
    CHECK(frame.empty());

    // The thread is now in a backoff wait; stopping must interrupt it, not wait it out.
    const auto start = std::chrono::steady_clock::now();
    camera.reset();
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(250));
}

TEST_CASE("CameraCapture state names") {
    CHECK(std::string_view(toString(CameraState::Opening)) == "opening");
    CHECK(std::string_view(toString(CameraState::Running)) == "running");
    CHECK(std::string_view(toString(CameraState::Retrying)) == "retrying");
    CHECK(std::string_view(toString(CameraState::Failed)) == "failed");
}
