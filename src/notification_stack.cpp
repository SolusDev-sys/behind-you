#include "notification_stack.hpp"

#include <algorithm>
#include <cmath>

#include "fixed_text.hpp"

namespace behind_you {

namespace {

NotificationTimings sanitized(NotificationTimings timings) {
    timings.hold = std::max(timings.hold, std::chrono::milliseconds(0));
    timings.fadeOut = std::max(timings.fadeOut, std::chrono::milliseconds(0));
    return timings;
}

}  // namespace

NotificationStack::NotificationStack(NotificationTimings timings) : timings_(sanitized(timings)) {}

void NotificationStack::add(NotificationKind kind, std::string_view title, std::string_view text,
                            Clock::time_point now) {
    if (count_ == items_.size()) {
        auto dropped = std::ranges::find_if(items_, [](const Notification& item) {
            return item.kind != NotificationKind::Alert;
        });
        if (dropped == items_.end()) {
            dropped = items_.begin();
        }
        std::move(dropped + 1, items_.end(), dropped);
        --count_;
    }
    Notification& added = items_[count_++];
    added.kind = kind;
    added.id = nextId_++;
    added.shownAt = now;
    copyTruncated(title, added.title);
    copyTruncated(text, added.text);
}

void NotificationStack::expire(Clock::time_point now) {
    const auto lifetime = timings_.hold + timings_.fadeOut;
    const auto live = items_.begin() + static_cast<std::ptrdiff_t>(count_);
    // Checked one by one rather than cut off at the front: nothing here needs the times
    // given to add() to have been in order.
    const auto kept = std::remove_if(items_.begin(), live, [&](const Notification& item) {
        return now - item.shownAt >= lifetime;
    });
    count_ = static_cast<std::size_t>(kept - items_.begin());
}

float NotificationStack::opacity(const Notification& notification, Clock::time_point now) const {
    const auto fading = now - notification.shownAt - timings_.hold;
    if (fading <= Clock::duration::zero()) {
        return 1.0f;
    }
    if (fading >= timings_.fadeOut) {
        return 0.0f;
    }
    using Seconds = std::chrono::duration<float>;
    return 1.0f - Seconds(fading).count() / Seconds(timings_.fadeOut).count();
}

ImageRect notificationRect(std::size_t indexFromCorner, const ImageRect& workArea,
                           float dpiScale, const NotificationMetrics& metrics) {
    if (dpiScale <= 0.0f) {
        return {};
    }
    const float width = std::round(metrics.width * dpiScale);
    const float height = std::round(metrics.height * dpiScale);
    const float margin = std::round(metrics.margin * dpiScale);
    const float gap = std::round(metrics.gap * dpiScale);
    const float below = static_cast<float>(indexFromCorner) * (height + gap);
    return {workArea.x + workArea.width - margin - width,
            workArea.y + workArea.height - margin - height - below, width, height};
}

}  // namespace behind_you
