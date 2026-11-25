#pragma once

#include <chrono>
#include <optional>

#include "camera_capture.hpp"
#include "detection_view.hpp"
#include "detection_worker.hpp"
#include "notification_stack.hpp"

namespace behind_you {

// The notification for an alert: someone is behind the user.
void addAlertNotification(NotificationStack& stack, const AlertEvent& alert,
                          std::chrono::steady_clock::time_point now);

// Turns changes of the camera and of detection into notifications. With the window minimized
// nothing else tells the user that the app has stopped watching: a lost camera would otherwise
// look exactly like a quiet room.
//
// Notifies when a state is entered, not while it lasts, so a camera that stays lost says so
// once. A normal start (the camera opening, then running) raises nothing. Pure logic, only
// touched by the UI thread.
class StatusWatcher {
public:
    // Call with the current states, e.g. once per UI loop iteration.
    void update(CameraState camera, DetectionStatus detection,
                std::chrono::steady_clock::time_point now, NotificationStack& stack);

private:
    // Empty until the first update: the state seen then is entered, whatever it is.
    std::optional<CameraState> camera_;
    bool cameraEverRan_ = false;
    bool detectionStopped_ = false;
};

// --demo-notifications: one notification of each kind, the first a second after the first
// update and the others a second apart, so all three are up together before the first goes.
// A second person or a failing camera is hard to produce on demand; this shows the stacking
// and the vanishing without either.
class NotificationDemo {
public:
    static constexpr std::chrono::milliseconds kInterval{1000};

    void update(std::chrono::steady_clock::time_point now, NotificationStack& stack);

private:
    std::optional<std::chrono::steady_clock::time_point> start_;
    int shown_ = 0;
};

}  // namespace behind_you
