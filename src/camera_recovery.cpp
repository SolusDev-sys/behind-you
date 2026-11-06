#include "camera_recovery.hpp"

#include <algorithm>

namespace behind_you {

CameraRecovery::CameraRecovery(RecoveryTimings timings)
    : timings_(timings), backoff_(timings.initialBackoff) {}

void CameraRecovery::deviceOpened(Clock::time_point now) {
    deadline_ = now + timings_.startupGrace;
}

void CameraRecovery::frameReceived(Clock::time_point now) {
    deadline_ = now + timings_.stallTimeout;
    backoff_ = timings_.initialBackoff;
}

CameraRecovery::Decision CameraRecovery::readFailed(Clock::time_point now) const {
    return now < deadline_ ? Decision::KeepReading : Decision::Reopen;
}

std::chrono::milliseconds CameraRecovery::nextBackoff() {
    const auto delay = backoff_;
    backoff_ = std::min(backoff_ * 2, timings_.maxBackoff);
    return delay;
}

}  // namespace behind_you
