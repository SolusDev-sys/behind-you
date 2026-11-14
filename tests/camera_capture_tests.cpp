#include "camera_capture.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <stop_token>
#include <string_view>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <opencv2/core.hpp>

#include "process_cpu.hpp"

using behind_you::CameraCapture;
using behind_you::CameraState;
using behind_you::test::processCpuSeconds;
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

TEST_CASE("Probe the real camera's mode and capture rate", "[.][camera]") {
    // Hidden: needs the webcam. Run with  behind-you-tests.exe "[camera]"
    behind_you::preferSoftwareVideoTransforms();  // as the app does, so timings match
    const auto opened = std::chrono::steady_clock::now();
    CameraCapture camera(0);
    const auto deadline = opened + std::chrono::seconds(30);
    while (camera.state() != CameraState::Running &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(camera.state() == CameraState::Running);
    WARN("first frame after " << std::chrono::duration<double>(
                                     std::chrono::steady_clock::now() - opened)
                                     .count()
                              << " s");

    // Let auto-exposure settle, then count frames over a fixed window: independent of the
    // smoothed readout, which is what is being checked against.
    std::this_thread::sleep_for(std::chrono::seconds(2));
    cv::Mat frame;
    std::uint64_t startSequence = 0;
    REQUIRE(camera.copyLatest(frame, startSequence));
    const auto start = std::chrono::steady_clock::now();
    const double cpuStart = processCpuSeconds();
    std::this_thread::sleep_for(std::chrono::seconds(5));
    const double cpu = processCpuSeconds() - cpuStart;
    std::uint64_t endSequence = startSequence;
    REQUIRE(camera.copyLatest(frame, endSequence));
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    WARN("mode " << frame.cols << "x" << frame.rows << ", counted "
                 << static_cast<double>(endSequence - startSequence) / seconds
                 << " FPS, readout " << camera.captureFps() << " FPS, CPU "
                 << 100.0 * cpu / seconds << "% of one core");
}

TEST_CASE("Waiting on CameraCapture's frames returns promptly when stop is requested") {
    // A missing device never delivers a frame, so the wait can only end through the stop.
    const CameraCapture camera(kMissingDeviceIndex);
    std::stop_source stop;
    cv::Mat frame;
    std::uint64_t sequence = 0;
    bool result = true;

    std::jthread waiter(
        [&] { result = camera.frames().waitForNewer(stop.get_token(), frame, sequence); });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const auto start = std::chrono::steady_clock::now();
    stop.request_stop();
    waiter.join();

    CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(100));
    CHECK_FALSE(result);
    CHECK(frame.empty());
}
