#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <ostream>

namespace behind_you {

// Lets a real-time thread report errors without doing console I/O itself (CLAUDE.md: no
// blocking calls on the detection thread; a console write blocks, e.g. while text is being
// selected in the console). The real-time thread records, another thread prints.
//
// Failures print as bursts: one line when a burst starts and one, with the number of failed
// frames, when it is over, so an error on every frame doesn't flood the console at one line
// per frame. A burst is over only after kSuccessesToRecover successes in a row: failures that
// alternate with successes are one burst, not a start and an end line for each of them.
class FailureLog {
public:
    static constexpr std::size_t kMaxMessage = 256;
    // About a second of frames at the detection rate.
    static constexpr int kSuccessesToRecover = 15;

    // Real-time thread. Never allocates or blocks on I/O; long messages are truncated.
    void recordFailure(const char* message);
    void recordSuccess();

    // Printing thread: writes whatever happened since the last call to `out`.
    void print(std::ostream& out);

private:
    // All guarded by mutex_.
    std::mutex mutex_;
    std::array<char, kMaxMessage> message_{};  // first message of the current or last burst
    bool inBurst_ = false;                     // failing, or not yet recovered for long enough
    int successes_ = 0;                        // successes in a row since the last failure
    bool startPrinted_ = false;                // the current/last burst's start was printed
    std::uint64_t burstFailures_ = 0;          // failures in the current/last burst
    bool endPending_ = false;                  // a burst ended and its end isn't printed yet
};

}  // namespace behind_you
