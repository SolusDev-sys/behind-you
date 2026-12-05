#include "main_layout.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace behind_you {

namespace {

// The splitter's grip, at 100% scale, in pixels.
constexpr float kGripDot = 2.0f;  // a dot's side
constexpr float kGripGap = 3.0f;  // between two dots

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

std::optional<std::array<ImageRect, 3>> splitterGrip(const ImageRect& splitter, float dpiScale) {
    if (dpiScale <= 0.0f) {
        return std::nullopt;
    }
    const float dot = std::max(1.0f, std::round(kGripDot * dpiScale));
    const float gap = std::round(kGripGap * dpiScale);
    const float length = 3.0f * dot + 2.0f * gap;
    if (dot > splitter.width || length > splitter.height) {
        return std::nullopt;
    }
    const float x = splitter.x + std::round((splitter.width - dot) * 0.5f);
    const float top = splitter.y + std::round((splitter.height - length) * 0.5f);
    std::array<ImageRect, 3> dots;
    for (std::size_t i = 0; i < dots.size(); ++i) {
        dots[i] = {x, top + static_cast<float>(i) * (dot + gap), dot, dot};
    }
    return dots;
}

}  // namespace behind_you
