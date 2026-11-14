// Hidden benchmark: run with  behind-you-tests.exe "[worker]"
// Not part of ctest. What the detection thread costs with the camera's frames always waiting:
// results per second and CPU use, with the default model and the app's one OpenCV thread.

#include <chrono>
#include <filesystem>
#include <memory>
#include <stop_token>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <opencv2/core.hpp>

#include "detection_worker.hpp"
#include "frame_slot.hpp"
#include "opencv_threads.hpp"
#include "person_detector.hpp"
#include "process_cpu.hpp"
#include "test_paths.hpp"

using namespace behind_you;

TEST_CASE("Detection rate and CPU use at the camera's 30 FPS", "[.][benchmark][worker]") {
    using Clock = std::chrono::steady_clock;
    const auto& file = test::kModels[2];  // the app's default
    const std::filesystem::path model = std::filesystem::path(test::kModelsDir) / file.name;
    if (!std::filesystem::exists(model)) {
        SKIP("model not present: " << model.string());
    }
    const test::ScopedOpenCvThreads oneThread(1);  // as the app
    // Flat out, then the app's limit: the difference is what the limit saves.
    const std::chrono::microseconds interval =
        GENERATE(std::chrono::microseconds(0), kDetectionInterval);
    CAPTURE(interval.count());
    std::unique_ptr<PersonDetector> detector = PersonDetector::load(model);
    REQUIRE(detector != nullptr);

    // Noise shows nobody, like the user sitting alone: the state the app is in nearly always.
    cv::Mat source(720, 1280, CV_8UC3);
    cv::randu(source, cv::Scalar::all(0), cv::Scalar::all(255));

    FrameSlot slot;
    std::jthread camera([&](std::stop_token stop) {
        cv::Mat back;
        auto next = Clock::now();
        while (!stop.stop_requested()) {
            source.copyTo(back);
            slot.publish(back);
            next += std::chrono::microseconds(33333);
            std::this_thread::sleep_until(next);
        }
    });
    DetectionWorker worker(slot, std::move(detector), {}, interval);

    std::this_thread::sleep_for(std::chrono::seconds(2));  // settle
    const DetectionStats before = worker.stats();
    const double cpuBefore = test::processCpuSeconds();
    const auto start = Clock::now();
    std::this_thread::sleep_for(std::chrono::seconds(10));
    const DetectionStats after = worker.stats();
    const double cpu = test::processCpuSeconds() - cpuBefore;
    const double seconds = std::chrono::duration<double>(Clock::now() - start).count();

    const auto results = static_cast<double>(after.results - before.results);
    REQUIRE(results > 0.0);
    WARN("interval " << interval.count() << " us: detection " << results / seconds
                     << " results/s, mean inference "
                     << (after.inferenceMsTotal - before.inferenceMsTotal) / results
                     << " ms, process CPU " << 100.0 * cpu / seconds << "% of one core, readout "
                     << worker.detectionFps() << " FPS");
}
