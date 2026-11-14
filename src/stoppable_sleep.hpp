#pragma once

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stop_token>

namespace behind_you {

// A sleep that returns as soon as stop is requested, so shutdown never waits one out.
// Construct once per thread: condition_variable_any allocates; sleeping does not.
class StoppableSleep {
public:
    // Both return false if stop was requested.
    bool sleepFor(std::stop_token stop, std::chrono::milliseconds duration) {
        std::unique_lock lock(mutex_);
        cv_.wait_for(lock, stop, duration, [] { return false; });
        return !stop.stop_requested();
    }

    bool sleepUntil(std::stop_token stop, std::chrono::steady_clock::time_point time) {
        std::unique_lock lock(mutex_);
        cv_.wait_until(lock, stop, time, [] { return false; });
        return !stop.stop_requested();
    }

private:
    std::mutex mutex_;
    std::condition_variable_any cv_;
};

}  // namespace behind_you
