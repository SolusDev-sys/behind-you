#pragma once

#include <chrono>
#include <optional>

#include "camera_capture.hpp"
#include "detection_view.hpp"
#include "detection_worker.hpp"
#include "event_log.hpp"
#include "notification_stack.hpp"

namespace behind_you {

// When something happened, by both clocks: the steady one times its notification, the wall
// clock gives its log row the time of day.
struct EventTime {
    std::chrono::steady_clock::time_point steady;
    std::chrono::system_clock::time_point wall;
};

// Where events are reported: a notification in the corner of the screen, a row in the Log
// pane, or both.
struct EventSinks {
    NotificationStack& notifications;
    EventLog& log;
};

// An alert, someone behind the user: a notification and a log row.
void reportAlert(const AlertEvent& alert, const EventTime& when, EventSinks sinks);

// Turns changes of the camera and of detection into notifications and log rows. With the
// window minimized nothing else tells the user that the app has stopped watching: a lost
// camera would otherwise look exactly like a quiet room.
//
// Reports when a state is entered, not while it lasts, so a camera that stays lost says so
// once. A normal start (the camera opening, then running, and detection starting) raises no
// notification, only log rows, so that the log says when watching began. Pure logic, only
// touched by the UI thread.
class StatusWatcher {
public:
    // Call with the current states, e.g. once per UI loop iteration.
    void update(CameraState camera, DetectionStatus detection, const EventTime& now,
                EventSinks sinks);

private:
    // Empty until the first update: the state seen then is entered, whatever it is.
    std::optional<CameraState> camera_;
    bool cameraEverRan_ = false;
    bool detectionEverRan_ = false;
    bool detectionOffLogged_ = false;
    bool detectionStopped_ = false;
};

// --demo-notifications: one notification of each kind, the first a second after the first
// update and the others a second apart, so all three are up together before the first goes.
// A second person or a failing camera is hard to produce on demand; this shows the stacking
// and the vanishing without either. Each also gets its log row.
class NotificationDemo {
public:
    static constexpr std::chrono::milliseconds kInterval{1000};

    void update(const EventTime& now, EventSinks sinks);

private:
    std::optional<std::chrono::steady_clock::time_point> start_;
    int shown_ = 0;
};

}  // namespace behind_you
