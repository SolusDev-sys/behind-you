#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <ostream>

#include "camera_capture.hpp"
#include "detection_worker.hpp"

namespace behind_you {

// How long the on-screen ALERT stays up after the tracker fires.
inline constexpr std::chrono::seconds kAlertDisplay{3};

// The UI thread's side of detection: the newest result to draw and until when the alert shows.
// Everything here is only touched by the UI thread.
struct DetectionView {
    DetectionWorker* worker = nullptr;  // null when no model could be loaded
    DetectionResult result;
    std::uint64_t sequence = 0;
    AlertEvent alert;
    std::uint64_t alertCount = 0;
    std::chrono::steady_clock::time_point alertUntil{};
    // The last alert's popup: when it was shown, counted from the first frame that showed the
    // people (see logPopupShown). Empty until a popup was shown.
    std::optional<float> lastPopupMs;
};

// Takes over what the worker produced since the last call, and writes the console lines about
// it to `log`: inference failures and each alert. The alert decision itself runs on the
// detection thread; this only shows and logs it. Returns true if an alert arrived (it is then
// in view.alert), so the caller can raise its notification. Does nothing without a worker.
bool pollDetection(DetectionView& view, std::chrono::steady_clock::time_point now,
                   std::ostream& log);

// What the UI may say about detection. Only Running means the last result describes what the
// camera shows now; in every other state its people count, boxes and rate are stale.
enum class DetectionStatus {
    Off,      // no model was loaded
    Stopped,  // ended for good after an OpenCV error
    Paused,   // the camera is not delivering frames
    Failing,  // the newest frame could not be processed
    Running,
};

DetectionStatus detectionStatus(const DetectionWorker* worker, CameraState camera);

// "off", "stopped", "paused", "failing" or "running".
const char* toString(DetectionStatus status);

// The console lines for one alert: how long it took, then each person's score and box, which
// make a false alert diagnosable without saving any image.
void logAlert(std::ostream& out, const AlertEvent& alert);

// The console line for an alert's popup, once it is on screen at `shown`: how long that took
// from the alert, and so from the two frames that bound the person's appearance. The popup
// target (CLAUDE.md) is measured from the appearance, which lies between those two.
void logPopupShown(std::ostream& out, const AlertEvent& alert,
                   std::chrono::steady_clock::time_point shown);

// How long after the alert was raised its popup was on screen at `shown`.
float popupDelayMs(const AlertEvent& alert, std::chrono::steady_clock::time_point shown);

// The line printed at exit. Nothing if detection never produced two results in a row.
void printDetectionSummary(std::ostream& out, const DetectionStats& stats);

}  // namespace behind_you
