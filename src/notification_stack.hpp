#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "image_layout.hpp"

namespace behind_you {

// At most this many are on screen; one more drops one of them (see NotificationStack::add).
inline constexpr std::size_t kMaxNotifications = 3;

enum class NotificationKind { Alert, Warning, Info };

// One popup in the corner of the screen. The text is in fixed buffers, so adding one never
// allocates; text that does not fit is cut.
struct Notification {
    NotificationKind kind = NotificationKind::Info;
    // Counts up from 1 and is never reused, so whoever draws a notification can tell it from
    // the one that had its place before.
    std::uint64_t id = 0;
    std::chrono::steady_clock::time_point shownAt{};
    std::array<char, 48> title{};
    std::array<char, 96> text{};
};

struct NotificationTimings {
    // Fully visible for this long. There is no fade-in: a notification is an alert, and the
    // time until it can be read counts against the ~250 ms popup target.
    std::chrono::milliseconds hold{5000};
    // Then fading for this long before it is gone. Zero or less means it just disappears.
    std::chrono::milliseconds fadeOut{300};
};

// The notifications on screen and how long each has left. Pure logic with the time passed in,
// so it is testable without a window. Only touched by the UI thread.
class NotificationStack {
public:
    using Clock = std::chrono::steady_clock;

    explicit NotificationStack(NotificationTimings timings = {});

    // Shows a notification from `now`. If kMaxNotifications are already up, the oldest one that
    // is not an alert goes, and only if all are alerts the oldest alert: an alert is what the
    // app exists for, and of two alerts the newest is the one the user must not miss.
    void add(NotificationKind kind, std::string_view title, std::string_view text,
             Clock::time_point now);

    // Drops the notifications whose time is over. The others keep their order.
    void expire(Clock::time_point now);

    // 1 while the notification is held, falling linearly to 0 over the fade-out; 0 after it.
    float opacity(const Notification& notification, Clock::time_point now) const;

    // Oldest first.
    std::span<const Notification> items() const { return {items_.data(), count_}; }
    bool empty() const { return count_ == 0; }

    // The timings in use: those given, with negative values clamped to zero.
    const NotificationTimings& timings() const { return timings_; }

private:
    NotificationTimings timings_;
    std::array<Notification, kMaxNotifications> items_{};
    std::size_t count_ = 0;
    std::uint64_t nextId_ = 1;
};

// Sizes at 100% scale, in pixels. The size is fixed rather than fitted to the text: every
// notification then lines up with the others, and a window whose size is known up front is
// drawn in its very first frame (Dear ImGui hides an auto-sized one for a frame to measure it).
struct NotificationMetrics {
    float width = 320.0f;
    float height = 72.0f;
    float margin = 20.0f;  // between the stack and the edges of the work area
    float gap = 10.0f;     // between two notifications
};

// Where the notification `indexFromCorner` places up the stack is drawn, in the coordinates of
// `workArea` (the monitor without its taskbar). Index 0 sits in the bottom-right corner and
// each next one above the one before, so when the oldest goes the rest move down. The metrics
// are scaled by `dpiScale` and rounded to whole pixels, which keeps every gap the same.
// Returns an empty rect if the scale is not positive.
ImageRect notificationRect(std::size_t indexFromCorner, const ImageRect& workArea,
                           float dpiScale, const NotificationMetrics& metrics = {});

}  // namespace behind_you
