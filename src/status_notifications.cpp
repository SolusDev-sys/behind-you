#include "status_notifications.hpp"

#include <array>
#include <cstddef>
#include <format>
#include <string_view>

namespace behind_you {

namespace {

// What losing the camera costs depends on whether anything was watching through it.
std::string_view pausedText(DetectionStatus detection) {
    const bool detecting =
        detection != DetectionStatus::Off && detection != DetectionStatus::Stopped;
    return detecting ? "Detection is paused until it returns."
                     : "The preview is paused until it returns.";
}

}  // namespace

void addAlertNotification(NotificationStack& stack, const AlertEvent& alert,
                          std::chrono::steady_clock::time_point now) {
    // Once per alert, so this is not a per-frame path; a stack buffer all the same, as the
    // text goes into the notification's fixed buffer anyway.
    std::array<char, 48> text{};
    const auto formatted = std::format_to_n(text.data(), text.size() - 1, "{} people in view",
                                            alert.result.people.size());
    stack.add(NotificationKind::Alert, "Someone is behind you",
              std::string_view(text.data(), formatted.out), now);
}

void StatusWatcher::update(CameraState camera, DetectionStatus detection,
                           std::chrono::steady_clock::time_point now,
                           NotificationStack& stack) {
    if (camera_ != camera) {
        switch (camera) {
        case CameraState::Opening:
            break;
        case CameraState::Running:
            // Only worth saying after a "lost" or "not available": the first frames of a
            // normal start are not news.
            if (camera_ == CameraState::Retrying || camera_ == CameraState::Failed) {
                if (cameraEverRan_) {
                    stack.add(NotificationKind::Info, "Camera reconnected",
                              "Frames are arriving again.", now);
                } else {
                    stack.add(NotificationKind::Info, "Camera connected",
                              "Frames are arriving.", now);
                }
            }
            cameraEverRan_ = true;
            break;
        case CameraState::Retrying:
            stack.add(NotificationKind::Warning,
                      cameraEverRan_ ? "Camera lost" : "Camera not available",
                      pausedText(detection), now);
            break;
        case CameraState::Failed:
            stack.add(NotificationKind::Warning, "Camera stopped",
                      "An error ended capture. See the console.", now);
            break;
        }
        camera_ = camera;
    }

    // Stopped is final, so this fires at most once.
    if (detection == DetectionStatus::Stopped && !detectionStopped_) {
        detectionStopped_ = true;
        stack.add(NotificationKind::Warning, "Detection stopped",
                  "An error ended detection. See the console.", now);
    }
}

void NotificationDemo::update(std::chrono::steady_clock::time_point now,
                              NotificationStack& stack) {
    struct Sample {
        NotificationKind kind;
        std::string_view title;
        std::string_view text;
    };
    static constexpr std::array<Sample, 3> kSamples = {{
        {NotificationKind::Info, "Camera reconnected", "Frames are arriving again."},
        {NotificationKind::Warning, "Camera lost", "Detection is paused until it returns."},
        {NotificationKind::Alert, "Someone is behind you", "2 people in view"},
    }};

    if (!start_) {
        start_ = now;
    }
    if (shown_ < static_cast<int>(kSamples.size()) &&
        now - *start_ >= (shown_ + 1) * kInterval) {
        const Sample& sample = kSamples[static_cast<std::size_t>(shown_)];
        stack.add(sample.kind, sample.title, sample.text, now);
        ++shown_;
    }
}

}  // namespace behind_you
