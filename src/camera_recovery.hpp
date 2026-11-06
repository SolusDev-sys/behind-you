#pragma once

#include <chrono>

namespace behind_you {

struct RecoveryTimings {
    // How long a freshly (re)opened device may take to deliver its first frame. MSMF can return
    // empty reads for a while as the sensor starts up.
    std::chrono::milliseconds startupGrace{3000};
    // How long a running device may go without a frame before it is reopened.
    std::chrono::milliseconds stallTimeout{1000};
    // Delay before the first reopen attempt; doubled after each attempt up to maxBackoff.
    std::chrono::milliseconds initialBackoff{500};
    std::chrono::milliseconds maxBackoff{5000};
};

// Decides what the capture thread does when reads fail. Time is passed in, so the policy is
// testable without a camera. A device that stops (or never starts) delivering frames is reopened
// with backoff for as long as it takes: another app may be holding it, or it may come back.
class CameraRecovery {
public:
    using Clock = std::chrono::steady_clock;

    enum class Decision { KeepReading, Reopen };

    explicit CameraRecovery(RecoveryTimings timings = {});

    void deviceOpened(Clock::time_point now);
    void frameReceived(Clock::time_point now);
    Decision readFailed(Clock::time_point now) const;

    // Delay to wait before the next reopen attempt. Grows on each call; a frame resets it.
    std::chrono::milliseconds nextBackoff();

private:
    RecoveryTimings timings_;
    Clock::time_point deadline_{};
    std::chrono::milliseconds backoff_;
};

}  // namespace behind_you
