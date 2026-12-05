#pragma once

#include <array>
#include <optional>

#include "image_layout.hpp"

namespace behind_you {

// Sizes at 100% scale, in pixels.
struct MainLayoutMetrics {
    float margin = 16.0f;    // around the two panes
    float splitter = 7.0f;   // between them: the strip that is dragged to resize them
    float minCameraWidth = 320.0f;
    float minLogWidth = 240.0f;
};

// The share of the panes' width the camera pane starts with, as in the design.
inline constexpr float kDefaultSplit = 0.7f;

// The main window's areas, in the coordinates of the work area they were laid out in.
struct MainLayout {
    ImageRect toolbar;     // across the top, edge to edge
    ImageRect cameraPane;  // left, below the toolbar
    ImageRect splitter;
    ImageRect logPane;     // right
};

// Lays out `work` (the main window's client area): the toolbar `toolbarHeight` high across the
// top, and below it the camera and log panes side by side, the camera pane taking `split` (0..1)
// of the width the two share. Each pane keeps its minimum width while there is room for both;
// in a window narrower than that the camera pane keeps its own and the log pane gets what is
// left, down to nothing.
//
// The split is a share rather than a width so that resizing the window resizes both panes.
// The metrics are scaled by `dpiScale`, and every edge is rounded to a whole pixel, so the panes
// and the splitter meet without a gap. Returns an empty layout if the scale is not positive.
MainLayout computeMainLayout(const ImageRect& work, float toolbarHeight, float split,
                             float dpiScale, const MainLayoutMetrics& metrics = {});

// The split after the splitter of computeMainLayout(work, ..., split, dpiScale, metrics) has
// been dragged by `dx` pixels: the camera pane's edge follows the mouse until a pane is at its
// minimum width.
float dragSplit(float split, float dx, const ImageRect& work, float dpiScale,
                const MainLayoutMetrics& metrics = {});

// The grip drawn on the splitter so that it can be seen to be draggable: three dots in a
// column, centred on it, in whole pixels so that they are drawn sharp. None where the splitter
// is too small to hold them or the scale is not positive.
std::optional<std::array<ImageRect, 3>> splitterGrip(const ImageRect& splitter, float dpiScale);

}  // namespace behind_you
