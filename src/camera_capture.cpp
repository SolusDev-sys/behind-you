#include "camera_capture.hpp"

#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <format>
#include <iostream>
#include <vector>

#include <opencv2/videoio.hpp>

#include "camera_recovery.hpp"
#include "rate_meter.hpp"
#include "stoppable_sleep.hpp"

namespace behind_you {

namespace {

// Pause after a failed read so a device that fails instantly doesn't spin a core.
constexpr auto kFailedReadPause = std::chrono::milliseconds(10);

constexpr int kRequestedWidth = 1280;
constexpr int kRequestedHeight = 720;

// The single place the device is opened, so a reopen gets exactly the same configuration.
bool openDevice(cv::VideoCapture& cap, int deviceIndex, bool logFailure) {
    // Without a request MSMF opens at 640x480, a narrower view than 720p on the target laptop's
    // camera. A camera that can't do 720p keeps the mode MSMF picks; the per-open log line
    // shows it. Passed at open so the stream is configured once.
    const std::vector<int> params = {cv::CAP_PROP_FRAME_WIDTH, kRequestedWidth,
                                     cv::CAP_PROP_FRAME_HEIGHT, kRequestedHeight};
    if (!cap.open(deviceIndex, cv::CAP_MSMF, params)) {
        if (logFailure) {
            std::cerr << std::format("camera: failed to open device {} (MSMF); retrying\n",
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

// Media Foundation hardware transforms (camera decode/convert, unrelated to DNN inference) are
// on in OpenCV by default. On the target laptop (UHD 630) they made the first 720p frame take
// ~6 s instead of ~2 s, with the same detection FPS and CPU (3 runs each). So they are off
// unless the user sets OPENCV_VIDEOIO_MSMF_ENABLE_HW_TRANSFORMS=1, e.g. on a machine where they
// help. OpenCV reads the variable at the first open, so this must run before it.
void preferSoftwareVideoTransforms() {
    constexpr const char* kName = "OPENCV_VIDEOIO_MSMF_ENABLE_HW_TRANSFORMS";
    std::size_t size = 0;
    if (getenv_s(&size, nullptr, 0, kName) == 0 && size == 0) {
        _putenv_s(kName, "0");
    }
}

CameraCapture::CameraCapture(int deviceIndex) {
    thread_ = std::jthread([this, deviceIndex](std::stop_token stop) { run(stop, deviceIndex); });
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
        RateMeter rate;
        bool everDelivered = false;
        bool deliveredSinceOpen = false;

        while (!stop.stop_requested()) {
            if (needsReopen) {
                state_.store(CameraState::Retrying);
                // The gap would otherwise be averaged into the readout as a near-zero sample.
                rate.reset();
                captureFps_.store(0.0f);
                deliveredSinceOpen = false;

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
                rate.tick(now);
                captureFps_.store(rate.perSecond());
                if (!deliveredSinceOpen) {
                    // Once per (re)open: the mode MSMF picked is otherwise invisible.
                    std::cerr << std::format("camera: device {} {} {}x{}\n", deviceIndex,
                                             everDelivered ? "reconnected at" : "running at",
                                             back_.cols, back_.rows);
                    everDelivered = true;
                    deliveredSinceOpen = true;
                }
                recovery.frameReceived(now);

                // Swap, not copy: both buffers keep the frame size, so read() reuses them.
                slot_.publish(back_);
                state_.store(CameraState::Running);
                continue;
            }

            if (recovery.readFailed(Clock::now()) == CameraRecovery::Decision::KeepReading) {
                sleep.sleepFor(stop, kFailedReadPause);
                continue;
            }
            std::cerr << std::format(
                "camera: device {} {}; retrying\n", deviceIndex,
                deliveredSinceOpen ? "stopped delivering frames" : "delivered no frames");
            needsReopen = true;
        }
    } catch (const cv::Exception& e) {
        std::cerr << std::format("camera: OpenCV error: {}\n", e.what());
        state_.store(CameraState::Failed);
    }
}

}  // namespace behind_you
