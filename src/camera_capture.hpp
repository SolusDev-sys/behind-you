#pragma once

#include <atomic>
#include <cstdint>
#include <stop_token>
#include <thread>

#include <opencv2/core.hpp>

#include "frame_slot.hpp"

namespace behind_you {

// Retrying: the device could not be opened or is not delivering frames (missing, held by another
// app, unplugged); it is being reopened with backoff.
// Failed: OpenCV threw; capture has stopped for good.
enum class CameraState { Opening, Running, Retrying, Failed };

const char* toString(CameraState state);

// Process-wide camera setup: turns Media Foundation's hardware transforms off unless the user
// set OPENCV_VIDEOIO_MSMF_ENABLE_HW_TRANSFORMS. Changes the environment, so call it once at
// startup before any thread starts and before the first CameraCapture opens a device.
void preferSoftwareVideoTransforms();

// Owns a webcam and a thread that reads frames from it. Consumers take the newest frame with
// copyLatest() (polling, for the UI) or frames().waitForNewer() (blocking, for the detection
// thread), so a slow consumer only ever skips frames and never makes the camera fall behind.
class CameraCapture {
public:
    explicit CameraCapture(int deviceIndex);

    CameraCapture(const CameraCapture&) = delete;
    CameraCapture& operator=(const CameraCapture&) = delete;

    CameraState state() const { return state_.load(); }
    float captureFps() const { return captureFps_.load(); }

    // Copies the newest frame into `out` if it is newer than `lastSequence`, then updates
    // `lastSequence`. `out` keeps its buffer between calls once it has the frame size.
    bool copyLatest(cv::Mat& out, std::uint64_t& lastSequence) const {
        return slot_.copyLatest(out, lastSequence);
    }

    // The frames themselves, for a consumer that waits for each new one (the detection
    // thread uses FrameSlot::waitForNewer).
    const FrameSlot& frames() const { return slot_; }

private:
    void run(std::stop_token stop, int deviceIndex);

    // Atomics: written by the capture thread, read by anyone.
    std::atomic<CameraState> state_{CameraState::Opening};
    std::atomic<float> captureFps_{0.0f};

    // Thread-safe on its own.
    FrameSlot slot_;

    // Only touched by the capture thread.
    cv::Mat back_;

    // Declared last so it is destroyed (stopped and joined) before the members it uses.
    std::jthread thread_;
};

}  // namespace behind_you
