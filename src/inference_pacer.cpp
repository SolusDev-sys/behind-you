#include "inference_pacer.hpp"

namespace behind_you {

InferencePacer::Clock::time_point InferencePacer::nextStart(Clock::time_point start) {
    if (interval_ <= Clock::duration::zero()) {
        return start;
    }
    // A start a whole interval late (a slow inference, a camera pause) begins a new schedule:
    // keeping the old one would mean a burst of back-to-back inferences to catch up with it.
    if (!due_ || start - *due_ >= interval_) {
        due_ = start;
    }
    *due_ += interval_;
    return *due_;
}

}  // namespace behind_you
