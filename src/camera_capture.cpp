#include "camera_capture.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>

#include <opencv2/videoio.hpp>

#include "camera_recovery.hpp"

namespace behind_you {

namespace {

// Pause after a failed read so a device that fails instantly doesn't spin a core.
constexpr auto kFailedReadPause = std::chrono::milliseconds(10);

// Weight of the newest sample in the FPS moving average; low enough to keep the readout steady.
constexpr float kFpsSmoothing = 0.1f;

// A sleep that returns as soon as stop is requested, so shutdown never waits out a backoff.
// Constructed once per thread: condition_variable_any allocates.
class StoppableSleep {
public:
    // Returns false if stop was requested.
    bool sleepFor(std::stop_token stop, std::chrono::milliseconds duration) {
        std::unique_lock lock(mutex_);
        cv_.wait_for(lock, stop, duration, [] { return false; });
        return !stop.stop_requested();
    }

private:
    std::mutex mutex_;
    std::condition_variable_any cv_;
};

// The single place the device is opened, so a reopen gets exactly the same configuration.
bool openDevice(cv::VideoCapture& cap, int deviceIndex, bool logFailure) {
    if (!cap.open(deviceIndex, cv::CAP_MSMF)) {
        if (logFailure) {
            std::fprintf(stderr, "camera: failed to open device %d (MSMF); retrying\n",
                         deviceIndex);
        }
        return false;
    }
    return true;
}

}  // namespace

const char* toString(CameraState state) {
    switch (state) {
    case CameraState::Opening:
        return "opening";
    case CameraState::Running:
        return "running";
    case CameraState::Retrying:
        return "retrying";
    case CameraState::Failed:
        return "failed";
    }
    return "unknown";
}

CameraCapture::CameraCapture(int deviceIndex)
    : thread_([this, deviceIndex](std::stop_token stop) { run(stop, deviceIndex); }) {}

bool CameraCapture::copyLatest(cv::Mat& out, std::uint64_t& lastSequence) const {
    std::scoped_lock lock(mutex_);
    if (sequence_ == lastSequence || latest_.empty()) {
        return false;
    }
    latest_.copyTo(out);
    lastSequence = sequence_;
    return true;
}

void CameraCapture::run(std::stop_token stop, int deviceIndex) {
    using Clock = CameraRecovery::Clock;
    try {
        // Opened on this thread so the device is also released here, and the slow MSMF
        // startup never blocks the UI.
        cv::VideoCapture cap;
        StoppableSleep sleep;
        CameraRecovery recovery;
        bool needsReopen = !openDevice(cap, deviceIndex, true);
        if (!needsReopen) {
            recovery.deviceOpened(Clock::now());
        }
        bool everDelivered = false;
        bool haveFrameTime = false;
        Clock::time_point lastFrameTime{};

        while (!stop.stop_requested()) {
            if (needsReopen) {
                state_.store(CameraState::Retrying);
                // The gap would otherwise be averaged into the readout as a near-zero sample.
                captureFps_.store(0.0f);
                haveFrameTime = false;

                cap.release();
                // Reopen failures are not logged: a missing camera would print a line every
                // backoff period forever. The message that started the retry says why.
                do {
                    if (!sleep.sleepFor(stop, recovery.nextBackoff())) {
                        return;
                    }
                } while (!openDevice(cap, deviceIndex, false));
                recovery.deviceOpened(Clock::now());
                needsReopen = false;
            }

            if (cap.read(back_) && !back_.empty()) {
                const auto now = Clock::now();
                const float seconds = std::chrono::duration<float>(now - lastFrameTime).count();
                if (haveFrameTime && seconds > 0.0f) {
                    const float previous = captureFps_.load();
                    const float sample = 1.0f / seconds;
                    captureFps_.store(previous == 0.0f
                                          ? sample
                                          : previous + kFpsSmoothing * (sample - previous));
                }
                if (!haveFrameTime) {
                    // Once per (re)open: the mode MSMF picked is otherwise invisible.
                    std::fprintf(stderr, "camera: device %d %s %dx%d\n", deviceIndex,
                                 everDelivered ? "reconnected at" : "running at", back_.cols,
                                 back_.rows);
                    everDelivered = true;
                }
                lastFrameTime = now;
                haveFrameTime = true;
                recovery.frameReceived(now);

                {
                    std::scoped_lock lock(mutex_);
                    // Swap instead of copy: both buffers keep the frame size, so read() reuses
                    // them.
                    cv::swap(back_, latest_);
                    ++sequence_;
                }
                state_.store(CameraState::Running);
                continue;
            }

            if (recovery.readFailed(Clock::now()) == CameraRecovery::Decision::KeepReading) {
                sleep.sleepFor(stop, kFailedReadPause);
                continue;
            }
            std::fprintf(stderr, "camera: device %d %s; retrying\n", deviceIndex,
                         haveFrameTime ? "stopped delivering frames" : "delivered no frames");
            needsReopen = true;
        }
    } catch (const cv::Exception& e) {
        std::fprintf(stderr, "camera: OpenCV error: %s\n", e.what());
        state_.store(CameraState::Failed);
    }
}

}  // namespace behind_you
