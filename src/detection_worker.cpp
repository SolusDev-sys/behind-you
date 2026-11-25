#include "detection_worker.hpp"

#include <chrono>
#include <format>
#include <iostream>
#include <utility>

#include "inference_pacer.hpp"
#include "stoppable_sleep.hpp"

namespace behind_you {

namespace {

using Ms = std::chrono::duration<float, std::milli>;

}  // namespace

DetectionWorker::DetectionWorker(const FrameSlot& frames, std::unique_ptr<Detector> detector,
                                 PresenceRules rules, Clock::duration minInterval)
    : frames_(frames),
      detector_(std::move(detector)),
      tracker_(rules),
      minInterval_(minInterval),
      // The readout restarts after the same gap that ends the tracker's streaks: one definition
      // of a pause for both, instead of averaging the gap in as a very slow result.
      rate_(0.1f, tracker_.rules().maxResultGap) {
    thread_ = std::jthread([this](std::stop_token stop) { run(stop); });
}

void DetectionWorker::countResult(Clock::time_point now) {
    const std::chrono::milliseconds maxGap = tracker_.rules().maxResultGap;
    std::scoped_lock lock(statsMutex_);
    ++stats_.results;
    stats_.inferenceMsTotal += static_cast<double>(back_.inferenceMs);
    if (lastResult_ && (maxGap.count() <= 0 || now - *lastResult_ <= maxGap)) {
        ++stats_.intervals;
        stats_.runningTime += now - *lastResult_;
    }
    lastResult_ = now;
}

void DetectionWorker::processFrame(Clock::time_point taken, std::uint64_t frameSequence) {
    if (!detector_->detect(frame_, back_.people)) {
        // No result for this frame. Readers must not keep showing the last one, and its rate,
        // as if detection were keeping up with the camera.
        failures_.recordFailure(detector_->lastError());
        failing_.store(true);
        rate_.reset();
        detectionFps_.store(0.0f);
        lastResult_.reset();
        return;
    }
    const auto done = Clock::now();
    failures_.recordSuccess();
    back_.frameSize = frame_.size();
    back_.frameSequence = frameSequence;
    back_.inferenceMs = Ms(done - taken).count();
    rate_.tick(done);
    detectionFps_.store(rate_.perSecond());
    countResult(done);

    // Every result reaches the tracker, so its "results in a row" are consecutive detector
    // results, not whichever ones a reader happened to see. Timed by when the frame was
    // taken: that is the moment the result describes.
    const int people = static_cast<int>(back_.people.size());
    if (const std::optional<PresenceAlert> alert = tracker_.update(people, taken)) {
        // A copy, as back_ itself goes to results_. At most one alert per cooldown, so this
        // copy's occasional allocation is not a per-frame one.
        alertBack_.result = back_;
        alertBack_.raisedAt = done;
        alertBack_.sinceFirstSeenMs = Ms(done - alert->firstSeen).count();
        alertBack_.sinceLastUnseenMs.reset();
        if (alert->lastUnseen) {
            alertBack_.sinceLastUnseenMs = Ms(done - *alert->lastUnseen).count();
        }
        alerts_.publish(alertBack_);
    }
    // Swapped in, not copied: back_ gets the previous result's storage to reuse.
    results_.publish(back_);
    // After the publish, so a reader never pairs "not failing" with the stale result.
    failing_.store(false);
}

void DetectionWorker::run(std::stop_token stop) {
    InferencePacer pacer(minInterval_);
    StoppableSleep sleep;
    std::uint64_t frameSequence = 0;
    try {
        while (frames_.waitForNewer(stop, frame_, frameSequence)) {
            const auto taken = Clock::now();
            const Clock::time_point nextStart = pacer.nextStart(taken);
            processFrame(taken, frameSequence);

            if (tracker_.confirming()) {
                // Someone may have come into view and the next results decide the alert: they
                // must not wait. Pacing starts over once that is settled.
                pacer.reset();
                continue;
            }
            // The one deliberate wait on this thread: it is the rate limit itself, placed
            // before the next frame is taken so that frame is the newest when its turn comes.
            if (!sleep.sleepUntil(stop, nextStart)) {
                break;
            }
        }
    } catch (const cv::Exception& e) {
        // Readers must not keep showing the last FPS and boxes as if detection were running.
        detectionFps_.store(0.0f);
        stopped_.store(true);
        // Printed here, unlike per-frame failures: the thread is ending, nothing real-time is
        // left to delay.
        std::cerr << std::format("detection: OpenCV error, detection stopped: {}\n", e.what());
    }
}

}  // namespace behind_you
