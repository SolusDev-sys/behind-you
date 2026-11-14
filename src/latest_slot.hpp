#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <stop_token>
#include <utility>

namespace behind_you {

// How LatestSlot copies a value out, and whether a published value may be handed out at all.
// Specialise for types where plain assignment is wrong (cv::Mat assignment shares the buffer,
// so the reader would see the producer's next frame being written into it).
template <typename T>
struct SlotTraits {
    static void copy(const T& from, T& to) { to = from; }
    static bool hasContent(const T&) { return true; }
};

// Hands the newest value from one producer thread to any number of consumers. Only the newest
// value is kept, so a slow consumer skips values and never makes the producer wait. Used for
// camera frames, detection results and alerts.
template <typename T>
class LatestSlot {
public:
    // Producer: swaps `value` into the slot (so `value` gets the previous one back to reuse its
    // storage) and wakes waiting consumers.
    void publish(T& value) {
        {
            std::scoped_lock lock(mutex_);
            using std::swap;
            swap(value, latest_);
            ++sequence_;
        }
        ready_.notify_all();
    }

    // Copies the newest value into `out` if it is newer than `lastSequence`, then updates
    // `lastSequence`. The sequence counts publishes, starting from 1.
    bool copyLatest(T& out, std::uint64_t& lastSequence) const {
        std::scoped_lock lock(mutex_);
        return copyIfNewer(out, lastSequence);
    }

    // Like copyLatest(), but waits until there is a newer value. Returns false, without
    // copying, once `stop` is requested, even if a newer value is available.
    bool waitForNewer(std::stop_token stop, T& out, std::uint64_t& lastSequence) const {
        std::unique_lock lock(mutex_);
        ready_.wait(lock, stop, [&] { return isNewer(lastSequence); });
        // Checked explicitly: wait() returns the predicate, which is true whenever a newer
        // value exists, so with values arriving faster than they are consumed it would never
        // report the stop and the consumer would never exit.
        if (stop.stop_requested()) {
            return false;
        }
        return copyIfNewer(out, lastSequence);
    }

private:
    bool isNewer(std::uint64_t lastSequence) const {
        return sequence_ != lastSequence && SlotTraits<T>::hasContent(latest_);
    }

    bool copyIfNewer(T& out, std::uint64_t& lastSequence) const {
        if (!isNewer(lastSequence)) {
            return false;
        }
        SlotTraits<T>::copy(latest_, out);
        lastSequence = sequence_;
        return true;
    }

    // All guarded by mutex_; ready_ is notified after each publish().
    mutable std::mutex mutex_;
    mutable std::condition_variable_any ready_;
    T latest_{};
    std::uint64_t sequence_ = 0;
};

}  // namespace behind_you