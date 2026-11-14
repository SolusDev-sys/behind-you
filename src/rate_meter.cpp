#include "rate_meter.hpp"

namespace behind_you {

void RateMeter::tick(Clock::time_point now) {
    if (haveLast_ && maxInterval_.count() > 0 && now - last_ > maxInterval_) {
        reset();
    }
    if (haveLast_) {
        const float interval = std::chrono::duration<float>(now - last_).count();
        if (interval > 0.0f) {
            meanInterval_ = meanInterval_ == 0.0f
                                ? interval
                                : meanInterval_ + smoothing_ * (interval - meanInterval_);
        }
    }
    last_ = now;
    haveLast_ = true;
}

void RateMeter::reset() {
    haveLast_ = false;
    meanInterval_ = 0.0f;
}

float RateMeter::perSecond() const {
    return meanInterval_ > 0.0f ? 1.0f / meanInterval_ : 0.0f;
}

}  // namespace behind_you
