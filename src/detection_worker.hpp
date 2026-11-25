#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <stop_token>
#include <thread>
#include <vector>

#include <opencv2/core.hpp>

#include "failure_log.hpp"
#include "frame_slot.hpp"
#include "latest_slot.hpp"
#include "person_detector.hpp"
#include "presence_tracker.hpp"
#include "rate_meter.hpp"
#include "yolo_postprocess.hpp"

namespace behind_you {

// The detector's verdict on one camera frame.
struct DetectionResult {
    std::vector<Detection> people;   // frame pixels, highest score first
    cv::Size frameSize;              // the frame the boxes refer to
    std::uint64_t frameSequence = 0; // FrameSlot's sequence number of that frame
    float inferenceMs = 0.0f;        // time spent in Detector::detect
};

// An alert raised on the detection thread, with the result that raised it.
struct AlertEvent {
    DetectionResult result;
    // How long before the alert the detector took the first frame of the streak that showed the
    // people. It includes the inference on that frame and on every later one.
    float sinceFirstSeenMs = 0.0f;
    // The same for the frame before that one, which did not show them. They came into view
    // between those two frames, so the alert followed their appearance by something between
    // the two values (plus the camera's own delay, which nothing here can measure). Empty if
    // there was no such frame: start-up, or a pause before the streak.
    std::optional<float> sinceLastUnseenMs;
    // When the alert was raised: the moment both values above are measured to. Whoever shows
    // the alert can add its own delay from here.
    std::chrono::steady_clock::time_point raisedAt{};
};

// Totals since the worker started. Counted on the detection thread for every result, so they
// do not depend on how often anyone reads the results.
struct DetectionStats {
    std::uint64_t results = 0;
    double inferenceMsTotal = 0.0;
    // Result-to-result intervals with detection running throughout, and their total length.
    // Pauses (PresenceRules::maxResultGap) and intervals with a failed frame are left out.
    std::uint64_t intervals = 0;
    std::chrono::duration<double> runningTime{0.0};
};

// The least time between two inference starts while nothing is going on: 20 a second. The
// camera delivers 30 frames a second and the default model takes ~45-50 ms a frame, so without
// a limit inferences run back to back. This limit is about one inference long, so it leaves
// the thread little to wait for. Measured with the [worker] benchmark on the target laptop (3
// runs each, one session): 18-23 results/s at ~100% of one core without a limit, 19.0-19.4 at
// 94-99% with this one, 14.6-16.0 at 78-88% with 62.5 ms (16 a second, the slowest that holds
// the 15 of CLAUDE.md: 15 itself measured 14.98).
inline constexpr std::chrono::microseconds kDetectionInterval{50000};

// Runs person detection on its own thread, always on the newest frame (frames that arrive
// during an inference are skipped, never queued), and decides alerts there too: every result
// feeds the PresenceTracker, whether or not anyone reads it, so alerts don't depend on the UI
// drawing (it stops while the window is minimized or covered). `frames` must outlive the
// worker.
//
// Inferences start at least `minInterval` apart, except while the tracker is confirming a
// possible second person: those results come as fast as inference allows, because each one
// held back would add to the time until the alert.
class DetectionWorker {
public:
    DetectionWorker(const FrameSlot& frames, std::unique_ptr<Detector> detector,
                    PresenceRules rules = {},
                    std::chrono::steady_clock::duration minInterval = kDetectionInterval);

    DetectionWorker(const DetectionWorker&) = delete;
    DetectionWorker& operator=(const DetectionWorker&) = delete;

    // Copies the newest result into `out` if it is newer than `lastSequence`, then updates
    // `lastSequence`. `out.people` keeps its capacity between calls. For display: results that
    // arrive between two calls are skipped.
    bool copyLatest(DetectionResult& out, std::uint64_t& lastSequence) const {
        return results_.copyLatest(out, lastSequence);
    }

    // Copies the newest alert into `out` if more than `lastCount` alerts were raised, then
    // updates `lastCount`. Alerts are far apart (cooldown), so a reader polling every UI frame
    // sees each one.
    bool copyLatestAlert(AlertEvent& out, std::uint64_t& lastCount) const {
        return alerts_.copyLatest(out, lastCount);
    }

    float detectionFps() const { return detectionFps_.load(); }

    // True while the newest frame could not be processed (the reason goes to printFailures):
    // the last result is then about an older frame and must not be shown as current.
    bool failing() const { return failing_.load(); }

    // True once detection has stopped for good after an OpenCV error (logged to stderr). The
    // last result stays readable but no new results or alerts will come.
    bool stopped() const { return stopped_.load(); }

    DetectionStats stats() const {
        std::scoped_lock lock(statsMutex_);
        return stats_;
    }

    // Prints inference failures recorded since the last call. Call from a thread that may
    // block on console I/O (the UI thread), never from the detection thread.
    void printFailures(std::ostream& out) { failures_.print(out); }

private:
    using Clock = std::chrono::steady_clock;

    void run(std::stop_token stop);
    // Detection on frame_, taken at `taken`: publishes the result, or records the failure.
    void processFrame(Clock::time_point taken, std::uint64_t frameSequence);
    void countResult(Clock::time_point now);

    const FrameSlot& frames_;

    // Only touched by the detection thread.
    std::unique_ptr<Detector> detector_;
    PresenceTracker tracker_;
    Clock::duration minInterval_;
    RateMeter rate_;
    cv::Mat frame_;
    DetectionResult back_;
    AlertEvent alertBack_;
    // Empty after a failed frame, so that the interval across it is not counted.
    std::optional<Clock::time_point> lastResult_;

    // Atomic: written by the detection thread, read by anyone.
    std::atomic<float> detectionFps_{0.0f};
    std::atomic<bool> failing_{false};
    std::atomic<bool> stopped_{false};

    // Guarded by statsMutex_: written by the detection thread, read by anyone.
    mutable std::mutex statsMutex_;
    DetectionStats stats_;

    // Internally synchronised: written by the detection thread, read by anyone.
    FailureLog failures_;
    LatestSlot<DetectionResult> results_;
    LatestSlot<AlertEvent> alerts_;

    // Declared last so it is destroyed (stopped and joined) before the members it uses.
    std::jthread thread_;
};

}  // namespace behind_you
