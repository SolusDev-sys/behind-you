#pragma once

#include <span>
#include <string_view>

#include "camera_capture.hpp"
#include "detection_view.hpp"

namespace behind_you {

// How a status reads at a glance; the view picks the colour for each.
enum class StatusTone { Neutral, Good, Pending, Bad };

struct StatusText {
    std::string_view text;
    StatusTone tone = StatusTone::Neutral;
};

// The camera's state for the toolbar: "Connected", "Reconnecting", ...
StatusText cameraStatus(CameraState state);

// The toolbar's numbers: "Camera 30.0 FPS | Detection 19.4 FPS | 48.2 ms". A part whose
// numbers would be stale says why instead ("Camera --", "Detection paused"): only a running
// camera has a rate, and only Running detection has a current result (see DetectionStatus).
// Written into `out` and ended with '\0', cut to fit; returns what was written.
std::string_view formatStatsText(std::span<char> out, CameraState camera, float cameraFps,
                                 DetectionStatus detection, float detectionFps,
                                 float inferenceMs);

// The preview's camera badge: "CAM 00  1280x720". The index is the OpenCV device index as it
// is, so that it matches the number the console logs ("camera: device 0 ..."). Written into
// `out` as formatStatsText does.
std::string_view formatCameraLabel(std::span<char> out, int cameraIndex, int width, int height);

// Why there are no detection boxes on the preview, for a badge over it: "Detection paused:
// camera Retrying", ... Written into `out` as formatStatsText does. Empty text while detection
// is Running, which needs no badge.
StatusText detectionNotice(std::span<char> out, DetectionStatus detection, CameraState camera);

}  // namespace behind_you
