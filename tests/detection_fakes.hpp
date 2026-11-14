#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <utility>
#include <vector>

#include <opencv2/core.hpp>

#include "detection_worker.hpp"
#include "frame_slot.hpp"
#include "person_detector.hpp"
#include "yolo_postprocess.hpp"

// Stand-ins for the detector, for tests that drive a DetectionWorker: there are no images of
// people in the repository.
namespace behind_you::test {

// Reports a scripted number of people per call, or fails the call where the script says
// kFails. Calls past the end of the script see nobody.
class ScriptedDetector final : public Detector {
public:
    static constexpr int kFails = -1;

    ScriptedDetector(std::vector<int> peoplePerCall, std::atomic<int>& calls)
        : script_(std::move(peoplePerCall)), calls_(calls) {}

    bool detect(const cv::Mat&, std::vector<Detection>& out) override {
        const auto index = static_cast<std::size_t>(calls_.load());
        const int people = index < script_.size() ? script_[index] : 0;
        failed_ = people == kFails;
        out.assign(static_cast<std::size_t>(failed_ ? 0 : people),
                   Detection{{0.0f, 0.0f, 10.0f, 20.0f}, 0.9f});
        ++calls_;
        return !failed_;
    }

    const char* lastError() const override { return failed_ ? "fake failure" : ""; }

private:
    std::vector<int> script_;
    std::atomic<int>& calls_;
    bool failed_ = false;
};

// Fails the way a broken OpenCV call would: by throwing out of detect().
class ThrowingDetector final : public Detector {
public:
    explicit ThrowingDetector(std::atomic<int>& calls) : calls_(calls) {}

    bool detect(const cv::Mat&, std::vector<Detection>&) override {
        ++calls_;
        CV_Error(cv::Error::StsError, "fake failure");
    }

    const char* lastError() const override { return ""; }

private:
    std::atomic<int>& calls_;
};

// Polls until `condition` holds. Returns false if it still does not after `timeout`.
template <typename Condition>
bool eventually(Condition condition,
                std::chrono::milliseconds timeout = std::chrono::milliseconds(1000)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!condition()) {
        if (std::chrono::steady_clock::now() > deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

// Publishes one frame and waits until the worker has run detection on it, so every frame is
// processed (none skipped as stale) without reading any result.
inline bool publishAndWait(FrameSlot& slot, const std::atomic<int>& calls) {
    const int before = calls.load();
    cv::Mat frame(4, 4, CV_8UC3, cv::Scalar::all(0));
    slot.publish(frame);
    return eventually([&] { return calls.load() != before; });
}

// The worker publishes an alert right after detect() returns; give it a moment.
inline bool alertRaised(const DetectionWorker& worker, AlertEvent& alert, std::uint64_t& count) {
    return eventually([&] { return worker.copyLatestAlert(alert, count); },
                      std::chrono::milliseconds(200));
}

}  // namespace behind_you::test
