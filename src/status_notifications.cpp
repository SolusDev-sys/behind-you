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

// A notification and its log row. The row is one line in a table, so it gets its own, shorter
// text rather than the notification's two.
void notify(EventSinks sinks, const EventTime& when, NotificationKind kind,
            std::string_view title, std::string_view text, std::string_view logText) {
    sinks.notifications.add(kind, title, text, when.steady);
    sinks.log.add(kind, logText, when.wall);
}

}  // namespace

void reportAlert(const AlertEvent& alert, const EventTime& when, EventSinks sinks) {
    // Once per alert, so this is not a per-frame path; stack buffers all the same, as the text
    // goes into fixed buffers anyway.
    const std::size_t people = alert.result.people.size();
    std::array<char, 48> text{};
    const auto formatted =
        std::format_to_n(text.data(), text.size() - 1, "{} people in view", people);
    std::array<char, 48> row{};
    const auto rowFormatted =
        std::format_to_n(row.data(), row.size() - 1, "Someone is behind you ({} people)", people);
    notify(sinks, when, NotificationKind::Alert, "Someone is behind you",
           std::string_view(text.data(), formatted.out),
           std::string_view(row.data(), rowFormatted.out));
}

void StatusWatcher::update(CameraState camera, DetectionStatus detection, const EventTime& now,
                           EventSinks sinks) {
    if (camera_ != camera) {
        switch (camera) {
        case CameraState::Opening:
            break;
        case CameraState::Running:
            // Only worth a notification after a "lost" or "not available": the first frames
            // of a normal start are not news. The log says so either way.
            if (camera_ == CameraState::Retrying || camera_ == CameraState::Failed) {
                if (cameraEverRan_) {
                    notify(sinks, now, NotificationKind::Info, "Camera reconnected",
                           "Frames are arriving again.", "Camera reconnected");
                } else {
                    notify(sinks, now, NotificationKind::Info, "Camera connected",
                           "Frames are arriving.", "Camera connected");
                }
            } else {
                sinks.log.add(NotificationKind::Info, "Camera connected", now.wall);
            }
            cameraEverRan_ = true;
            break;
        case CameraState::Retrying: {
            const std::string_view title = cameraEverRan_ ? "Camera lost" : "Camera not available";
            notify(sinks, now, NotificationKind::Warning, title, pausedText(detection), title);
            break;
        }
        case CameraState::Failed:
            notify(sinks, now, NotificationKind::Warning, "Camera stopped",
                   "An error ended capture. See the console.", "Camera stopped after an error");
            break;
        }
        camera_ = camera;
    }

    // Off is the state from the start (no model): no news worth a notification, but the log
    // says why nothing will ever be detected.
    if (detection == DetectionStatus::Off && !detectionOffLogged_) {
        detectionOffLogged_ = true;
        sinks.log.add(NotificationKind::Warning, "Detection off: model not loaded", now.wall);
    }
    if (detection == DetectionStatus::Running && !detectionEverRan_) {
        detectionEverRan_ = true;
        sinks.log.add(NotificationKind::Info, "Detection started", now.wall);
    }
    // Stopped is final, so this fires at most once.
    if (detection == DetectionStatus::Stopped && !detectionStopped_) {
        detectionStopped_ = true;
        notify(sinks, now, NotificationKind::Warning, "Detection stopped",
               "An error ended detection. See the console.", "Detection stopped after an error");
    }
}

void NotificationDemo::update(const EventTime& now, EventSinks sinks) {
    struct Sample {
        NotificationKind kind;
        std::string_view title;
        std::string_view text;
        std::string_view logText;
    };
    static constexpr std::array<Sample, 3> kSamples = {{
        {NotificationKind::Info, "Camera reconnected", "Frames are arriving again.",
         "Camera reconnected (demo)"},
        {NotificationKind::Warning, "Camera lost", "Detection is paused until it returns.",
         "Camera lost (demo)"},
        {NotificationKind::Alert, "Someone is behind you", "2 people in view",
         "Someone is behind you (demo, 2 people)"},
    }};

    if (!start_) {
        start_ = now.steady;
    }
    if (shown_ < static_cast<int>(kSamples.size()) &&
        now.steady - *start_ >= (shown_ + 1) * kInterval) {
        const Sample& sample = kSamples[static_cast<std::size_t>(shown_)];
        notify(sinks, now, sample.kind, sample.title, sample.text, sample.logText);
        ++shown_;
    }
}

}  // namespace behind_you
