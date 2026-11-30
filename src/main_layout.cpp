#include "main_layout.hpp"

#include <algorithm>
#include <cmath>

namespace behind_you {

namespace {

// The metrics at `dpiScale`, in whole pixels.
MainLayoutMetrics scaled(const MainLayoutMetrics& metrics, float dpiScale) {
    return {std::round(metrics.margin * dpiScale), std::round(metrics.splitter * dpiScale),
            std::round(metrics.minCameraWidth * dpiScale),
            std::round(metrics.minLogWidth * dpiScale)};
}

// The width the two panes share: the work area less the margins and the splitter.
float sharedWidth(const ImageRect& work, const MainLayoutMetrics& px) {
    return std::max(0.0f, std::round(work.width) - 2.0f * px.margin - px.splitter);
}

// The camera pane's width for `wanted`, kept to both panes' minimums while both fit.
float clampCameraWidth(float wanted, float shared, const MainLayoutMetrics& px) {
    const float most = shared - px.minLogWidth;
    if (most < px.minCameraWidth) {
        return std::min(px.minCameraWidth, shared);
    }
    return std::clamp(std::round(wanted), px.minCameraWidth, most);
}

}  // namespace

MainLayout computeMainLayout(const ImageRect& work, float toolbarHeight, float split,
                             float dpiScale, const MainLayoutMetrics& metrics) {
    if (dpiScale <= 0.0f) {
        return {};
    }
    const MainLayoutMetrics px = scaled(metrics, dpiScale);
    const float left = std::round(work.x);
    const float top = std::round(work.y);
    const float width = std::max(0.0f, std::round(work.width));
    const float height = std::max(0.0f, std::round(work.height));
    const float toolbar = std::clamp(std::round(toolbarHeight), 0.0f, height);

    const float shared = sharedWidth(work, px);
    const float camera = clampCameraWidth(shared * std::clamp(split, 0.0f, 1.0f), shared, px);
    const float logWidth = shared - camera;
    const float panesTop = top + toolbar + px.margin;
    const float panesHeight = std::max(0.0f, height - toolbar - 2.0f * px.margin);

    MainLayout layout;
    layout.toolbar = {left, top, width, toolbar};
    layout.cameraPane = {left + px.margin, panesTop, camera, panesHeight};
    layout.splitter = {layout.cameraPane.x + camera, panesTop, px.splitter, panesHeight};
    layout.logPane = {layout.splitter.x + px.splitter, panesTop, logWidth, panesHeight};
    return layout;
}

float dragSplit(float split, float dx, const ImageRect& work, float dpiScale,
                const MainLayoutMetrics& metrics) {
    if (dpiScale <= 0.0f) {
        return split;
    }
    const MainLayoutMetrics px = scaled(metrics, dpiScale);
    const float shared = sharedWidth(work, px);
    if (shared <= 0.0f) {
        return split;
    }
    // From the width the pane has on screen, not from `split`: a split past a minimum would
    // otherwise have to be dragged back that far before the pane moved at all.
    const float camera = clampCameraWidth(shared * std::clamp(split, 0.0f, 1.0f), shared, px);
    return clampCameraWidth(camera + dx, shared, px) / shared;
}

}  // namespace behind_you
