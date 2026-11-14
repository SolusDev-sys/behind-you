#pragma once

#include <chrono>

namespace behind_you {

// Smoothed events-per-second from event timestamps. The moving average is over the intervals,
// not over 1/interval: frames that arrive in bursts (1 ms, then 65 ms) would otherwise make
// the short intervals dominate and read as hundreds of FPS.
class RateMeter {
public:
    using Clock = std::chrono::steady_clock;

    // `smoothing` is the weight of the newest interval; low keeps the readout steady.
    // An interval longer than `maxInterval` (if non-zero) is a pause, not part of the rate:
    // the history is forgotten as with reset(), so one long gap doesn't drag the readout
    // down for dozens of events afterwards.
    explicit RateMeter(float smoothing = 0.1f,
                       std::chrono::milliseconds maxInterval = std::chrono::milliseconds(0))
        : smoothing_(smoothing), maxInterval_(maxInterval) {}

    void tick(Clock::time_point now);
    // Forget history, e.g. after a gap that is not part of the rate (a camera reopen).
    void reset();
    // 0 until two ticks have been seen.
    float perSecond() const;

private:
    float smoothing_;
    std::chrono::milliseconds maxInterval_;
    bool haveLast_ = false;
    Clock::time_point last_{};
    float meanInterval_ = 0.0f;  // seconds; 0 = no interval yet
};

}  // namespace behind_you
