#pragma once

#include <chrono>
#include <cstdint>

#include <imgui.h>

#include "camera_capture.hpp"
#include "detection_view.hpp"
#include "event_log.hpp"
#include "frame_texture.hpp"
#include "image_layout.hpp"
#include "main_layout.hpp"

namespace behind_you {

// What the main window shows in one frame, as the UI thread sees it.
struct MainViewInputs {
    CameraState cameraState = CameraState::Opening;
    float cameraFps = 0.0f;
    int cameraIndex = 0;                       // shown as is, as the console logs it
    const FrameTexture* texture = nullptr;     // the newest frame; may not hold one yet
    const DetectionView* detection = nullptr;  // its worker is null when detection is off
    std::chrono::steady_clock::time_point now{};
    std::chrono::system_clock::time_point wallNow{};
    std::chrono::steady_clock::time_point startedAt{};  // for the uptime
};

// The main window's content (design/behind-you-diagrams.drawio.png): a toolbar with the
// camera's status, the Statistics button and the current rates; below it the camera preview
// and the event log side by side, with a splitter between them; and the Statistics window.
// All of it stays in the main window: none of it becomes an OS window of its own.
//
// Only touched by the UI thread.
class MainView {
public:
    // Call between AppWindow::beginFrame() and endFrame(), while the window is visible. `log`
    // is not const because the Log pane's Clear button empties it.
    void draw(const MainViewInputs& in, EventLog& log);

    // False while the Camera View pane is collapsed: nothing shows the frame then, so it need
    // not be copied or uploaded.
    bool previewShown() const { return previewShown_; }

    void showStatistics(bool show) { statisticsOpen_ = show; }
    bool statisticsShown() const { return statisticsOpen_; }

private:
    void drawToolbar(const MainViewInputs& in, DetectionStatus detection, const ImageRect& bar,
                     float padding);
    void drawSplitter(const ImageRect& splitter, const ImageRect& work, float scale);
    void drawCameraPane(const MainViewInputs& in, DetectionStatus detection,
                        const ImageRect& pane, float scale);
    void drawLogPane(EventLog& log, const ImageRect& pane, float scale);
    void drawLogTable(EventLog& log);
    void drawStatistics(const MainViewInputs& in, DetectionStatus detection,
                        const ImageRect& work);

    float split_ = kDefaultSplit;
    bool previewShown_ = true;
    bool statisticsOpen_ = false;
    bool autoScroll_ = true;
    // The log is scrolled to its end in the next frame (auto-scroll was just turned on).
    bool scrollToEnd_ = false;
    // EventLog::added() when the log was last drawn: a row added since scrolls it down.
    std::uint64_t logSeen_ = 0;
    // Below the Statistics button: where its window first opens.
    ImVec2 statisticsAnchor_{};
};

}  // namespace behind_you
