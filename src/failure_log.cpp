#include "failure_log.hpp"

#include <format>

#include "fixed_text.hpp"

namespace behind_you {

void FailureLog::recordFailure(const char* message) {
    std::scoped_lock lock(mutex_);
    if (!inBurst_) {
        inBurst_ = true;
        if (endPending_) {
            // The last burst's end was never printed, so for the reader it is still going on:
            // this failure continues it instead of adding an end and a start line.
            endPending_ = false;
        } else {
            startPrinted_ = false;
            burstFailures_ = 0;
            copyTruncated(message, message_);
        }
    }
    successes_ = 0;
    ++burstFailures_;
}

void FailureLog::recordSuccess() {
    std::scoped_lock lock(mutex_);
    if (inBurst_ && ++successes_ >= kSuccessesToRecover) {
        inBurst_ = false;
        endPending_ = true;
    }
}

void FailureLog::print(std::ostream& out) {
    // Copied out under the lock and printed after it: if the console blocks, only this thread
    // waits, never the one recording.
    std::array<char, kMaxMessage> message{};
    bool printStart = false;
    bool printEnd = false;
    std::uint64_t failures = 0;
    {
        std::scoped_lock lock(mutex_);
        printStart = (inBurst_ || endPending_) && !startPrinted_;
        printEnd = endPending_;
        if (printStart) {
            message = message_;
            startPrinted_ = true;
        }
        failures = burstFailures_;
        endPending_ = false;
    }
    if (printStart) {
        out << std::format("detection: inference failed: {}\n", message.data());
    }
    if (printEnd) {
        out << std::format("detection: recovered after {} failed frames\n", failures);
    }
}

}  // namespace behind_you
