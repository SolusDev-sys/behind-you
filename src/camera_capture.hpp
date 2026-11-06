#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <stop_token>
#include <thread>

#include <opencv2/core.hpp>

namespace behind_you {

// Retrying: the device could not be opened or is not delivering frames (missing, held by another
// app, unplugged); it is being reopened with backoff.
// Failed: OpenCV threw; capture has stopped for good.
enum class CameraState { Opening, Running, Retrying, Failed };

const char* toString(CameraState state);

// Owns a webcam and a thread that reads frames from it. Consumers poll copyLatest(), so a slow
// consumer only ever skips frames and never makes the camera fall behind.
class CameraCapture {
public:
    explicit CameraCapture(int deviceIndex);

    CameraCapture(const CameraCapture&) = delete;
    CameraCapture& operator=(const CameraCapture&) = delete;

    CameraState state() const { return state_.load(); }
    float captureFps() const { return captureFps_.load(); }

    // Copies the newest frame into `out` if it is newer than `lastSequence`, then updates
    // `lastSequence`. `out` keeps its buffer between calls once it has the frame size.
    bool copyLatest(cv::Mat& out, std::uint64_t& lastSequence) const;

private:
    void run(std::stop_token stop, int deviceIndex);

    // Atomics: written by the capture thread, read by anyone.
    std::atomic<CameraState> state_{CameraState::Opening};
    std::atomic<float> captureFps_{0.0f};

    // Guarded by mutex_.
    mutable std::mutex mutex_;
    cv::Mat latest_;
    std::uint64_t sequence_ = 0;

    // Only touched by the capture thread.
    cv::Mat back_;

    // Declared last so it is destroyed (stopped and joined) before the members it uses.
    std::jthread thread_;
};

}  // namespace behind_you
