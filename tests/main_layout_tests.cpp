#include "main_layout.hpp"

#include <array>
#include <cmath>
#include <optional>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "image_layout.hpp"

using behind_you::computeMainLayout;
using behind_you::dragSplit;
using behind_you::ImageRect;
using behind_you::kDefaultSplit;
using behind_you::MainLayout;
using behind_you::splitterGrip;

namespace {

constexpr float kToolbar = 40.0f;
// Not kDefaultSplit: the widths below are worked out for this split, and the default is a
// design choice that may change.
constexpr float kSplit = 0.62f;

float right(const ImageRect& rect) {
    return rect.x + rect.width;
}

float bottom(const ImageRect& rect) {
    return rect.y + rect.height;
}

bool whole(float value) {
    return std::floor(value) == value;
}

// The panes and the splitter fill the row between the margins, in whole pixels, with no gap
// and no overlap.
void checkSeamless(const MainLayout& layout, const ImageRect& work, float margin) {
    CHECK(layout.cameraPane.x == work.x + margin);
    CHECK(right(layout.cameraPane) == layout.splitter.x);
    CHECK(right(layout.splitter) == layout.logPane.x);
    CHECK(right(layout.logPane) == right(work) - margin);
    for (const ImageRect& rect : {layout.cameraPane, layout.splitter, layout.logPane}) {
        CHECK(whole(rect.x));
        CHECK(whole(rect.width));
        CHECK(rect.y == layout.cameraPane.y);
        CHECK(rect.height == layout.cameraPane.height);
    }
}

// The grip's dots are whole-pixel squares inside the splitter, centred across it within half a
// pixel, the middle one centred along it within half a pixel.
void checkGripInside(const std::array<ImageRect, 3>& dots, const ImageRect& splitter) {
    for (const ImageRect& dot : dots) {
        CHECK(whole(dot.x));
        CHECK(whole(dot.y));
        CHECK(whole(dot.width));
        CHECK(dot.width == dot.height);
        CHECK(dot.x >= splitter.x);
        CHECK(right(dot) <= right(splitter));
        CHECK(dot.y >= splitter.y);
        CHECK(bottom(dot) <= bottom(splitter));
        CHECK(std::abs((dot.x - splitter.x) - (right(splitter) - right(dot))) <= 1.0f);
    }
    const float middle = dots[1].y + dots[1].height * 0.5f;
    CHECK(std::abs(middle - (splitter.y + splitter.height * 0.5f)) <= 0.5f);
}

}  // namespace

TEST_CASE("computeMainLayout puts the toolbar on top and the two panes below it") {
    const ImageRect work{0.0f, 0.0f, 1200.0f, 800.0f};
    const MainLayout layout = computeMainLayout(work, kToolbar, kSplit, 1.0f);

    CHECK(layout.toolbar.x == 0.0f);
    CHECK(layout.toolbar.y == 0.0f);
    CHECK(layout.toolbar.width == 1200.0f);
    CHECK(layout.toolbar.height == kToolbar);

    // Margins of 16 below the toolbar and at the bottom; a 7 pixel splitter.
    CHECK(layout.cameraPane.y == kToolbar + 16.0f);
    CHECK(bottom(layout.cameraPane) == 800.0f - 16.0f);
    CHECK(layout.splitter.width == 7.0f);
    // The 1161 pixels the panes share, 62% to the camera.
    CHECK(layout.cameraPane.width == 720.0f);
    CHECK(layout.logPane.width == 441.0f);
    checkSeamless(layout, work, 16.0f);
}

TEST_CASE("computeMainLayout lays out in the work area's own coordinates") {
    // With multi-viewports the main viewport's work area is in screen coordinates.
    const ImageRect work{-1500.0f, 200.0f, 1200.0f, 800.0f};
    const MainLayout layout = computeMainLayout(work, kToolbar, kDefaultSplit, 1.0f);
    CHECK(layout.toolbar.x == -1500.0f);
    CHECK(layout.toolbar.y == 200.0f);
    CHECK(layout.cameraPane.y == 200.0f + kToolbar + 16.0f);
    checkSeamless(layout, work, 16.0f);
}

TEST_CASE("computeMainLayout keeps the split when the window is resized") {
    const float width = GENERATE(900.0f, 1200.0f, 1920.0f, 3840.0f);
    const ImageRect work{0.0f, 0.0f, width, 800.0f};
    const MainLayout layout = computeMainLayout(work, kToolbar, kDefaultSplit, 1.0f);

    const float shared = layout.cameraPane.width + layout.logPane.width;
    CHECK(shared == width - 2.0f * 16.0f - 7.0f);
    CHECK(layout.cameraPane.width / shared == Catch::Approx(kDefaultSplit).margin(1.0 / shared));
    checkSeamless(layout, work, 16.0f);
}

TEST_CASE("computeMainLayout keeps both panes at their minimum width") {
    const ImageRect work{0.0f, 0.0f, 1200.0f, 800.0f};
    CHECK(computeMainLayout(work, kToolbar, 0.0f, 1.0f).cameraPane.width == 320.0f);
    CHECK(computeMainLayout(work, kToolbar, -3.0f, 1.0f).cameraPane.width == 320.0f);
    CHECK(computeMainLayout(work, kToolbar, 1.0f, 1.0f).logPane.width == 240.0f);
    CHECK(computeMainLayout(work, kToolbar, 7.0f, 1.0f).logPane.width == 240.0f);
}

TEST_CASE("In a window too narrow for both panes the camera pane keeps its width") {
    // 361 pixels to share, less than the 560 both minimums need.
    const ImageRect work{0.0f, 0.0f, 400.0f, 600.0f};
    MainLayout layout = computeMainLayout(work, kToolbar, kDefaultSplit, 1.0f);
    CHECK(layout.cameraPane.width == 320.0f);
    CHECK(layout.logPane.width == 41.0f);
    checkSeamless(layout, work, 16.0f);

    // Narrower than the camera pane's minimum: it takes everything, the log pane nothing.
    const ImageRect narrow{0.0f, 0.0f, 300.0f, 600.0f};
    layout = computeMainLayout(narrow, kToolbar, kDefaultSplit, 1.0f);
    CHECK(layout.cameraPane.width == 261.0f);
    CHECK(layout.logPane.width == 0.0f);
    checkSeamless(layout, narrow, 16.0f);
}

TEST_CASE("computeMainLayout never makes a negative size") {
    const ImageRect tiny{0.0f, 0.0f, 10.0f, 30.0f};
    const MainLayout layout = computeMainLayout(tiny, kToolbar, kDefaultSplit, 1.0f);
    CHECK(layout.toolbar.height == 30.0f);
    for (const ImageRect& rect : {layout.cameraPane, layout.splitter, layout.logPane}) {
        CHECK(rect.width >= 0.0f);
        CHECK(rect.height >= 0.0f);
    }
}

TEST_CASE("computeMainLayout scales its metrics to whole pixels") {
    const ImageRect work{0.0f, 0.0f, 1500.0f, 1000.0f};
    const MainLayout layout = computeMainLayout(work, 50.4f, kDefaultSplit, 1.25f);
    CHECK(layout.toolbar.height == 50.0f);
    CHECK(layout.cameraPane.y == 50.0f + 20.0f);
    CHECK(layout.splitter.width == 9.0f);  // 8.75 rounded
    checkSeamless(layout, work, 20.0f);

    CHECK(computeMainLayout(work, kToolbar, 0.0f, 1.25f).cameraPane.width == 400.0f);
    CHECK(computeMainLayout(work, kToolbar, 1.0f, 1.25f).logPane.width == 300.0f);
}

TEST_CASE("computeMainLayout returns an empty layout for a scale that is not positive") {
    const ImageRect work{0.0f, 0.0f, 1200.0f, 800.0f};
    const MainLayout layout = computeMainLayout(work, kToolbar, kDefaultSplit, 0.0f);
    CHECK(layout.cameraPane.width == 0.0f);
    CHECK(layout.logPane.width == 0.0f);
    CHECK(layout.toolbar.width == 0.0f);
}

TEST_CASE("dragSplit moves the camera pane's edge with the mouse") {
    const ImageRect work{0.0f, 0.0f, 1200.0f, 800.0f};
    const auto cameraWidth = [&](float split) {
        return computeMainLayout(work, kToolbar, split, 1.0f).cameraPane.width;
    };

    CHECK(cameraWidth(dragSplit(kSplit, 0.0f, work, 1.0f)) == 720.0f);
    CHECK(cameraWidth(dragSplit(kSplit, 100.0f, work, 1.0f)) == 820.0f);
    CHECK(cameraWidth(dragSplit(kSplit, -100.0f, work, 1.0f)) == 620.0f);
    CHECK(cameraWidth(dragSplit(kSplit, -1000.0f, work, 1.0f)) == 320.0f);

    const float wide = dragSplit(kSplit, 1000.0f, work, 1.0f);
    CHECK(computeMainLayout(work, kToolbar, wide, 1.0f).logPane.width == 240.0f);
}

TEST_CASE("dragSplit starts from where the pane is, not from a split past its minimum") {
    // A split past a minimum must not have to be dragged back over the distance the pane
    // never moved.
    const ImageRect work{0.0f, 0.0f, 1200.0f, 800.0f};
    const float split = dragSplit(0.0f, 10.0f, work, 1.0f);
    CHECK(computeMainLayout(work, kToolbar, split, 1.0f).cameraPane.width == 330.0f);
}

TEST_CASE("dragSplit keeps the split where nothing can be laid out") {
    const ImageRect none{0.0f, 0.0f, 20.0f, 800.0f};
    CHECK(dragSplit(0.4f, 50.0f, none, 1.0f) == 0.4f);
    const ImageRect work{0.0f, 0.0f, 1200.0f, 800.0f};
    CHECK(dragSplit(0.4f, 50.0f, work, 0.0f) == 0.4f);
}

TEST_CASE("splitterGrip centres three dots on the splitter") {
    const ImageRect work{0.0f, 0.0f, 1200.0f, 800.0f};
    const ImageRect splitter = computeMainLayout(work, kToolbar, kDefaultSplit, 1.0f).splitter;
    const std::optional<std::array<ImageRect, 3>> grip = splitterGrip(splitter, 1.0f);
    REQUIRE(grip);

    // 2 pixel dots, 3 apart, in the 7 pixel wide, 728 pixel high splitter at y 56. The 5 pixels
    // beside the dots cannot be split evenly: 3 go to the left, 2 to the right.
    const std::array<ImageRect, 3>& dots = *grip;
    for (const ImageRect& dot : dots) {
        CHECK(dot.x == splitter.x + 3.0f);
        CHECK(dot.width == 2.0f);
    }
    CHECK(dots[0].y == 414.0f);
    CHECK(dots[1].y == 419.0f);
    CHECK(dots[2].y == 424.0f);
    checkGripInside(dots, splitter);
}

TEST_CASE("splitterGrip scales to whole pixels") {
    // A 9 pixel splitter at 125% (8.75 rounded), with 3 pixel dots 4 apart (2.5 and 3.75
    // rounded): 3 pixels either side of them.
    const ImageRect work{0.0f, 0.0f, 1500.0f, 1000.0f};
    const ImageRect splitter = computeMainLayout(work, kToolbar, kDefaultSplit, 1.25f).splitter;
    REQUIRE(splitter.width == 9.0f);
    const std::optional<std::array<ImageRect, 3>> grip = splitterGrip(splitter, 1.25f);
    REQUIRE(grip);
    CHECK((*grip)[0].width == 3.0f);
    CHECK((*grip)[0].x == splitter.x + 3.0f);
    CHECK((*grip)[1].y - (*grip)[0].y == 7.0f);
    checkGripInside(*grip, splitter);
}

TEST_CASE("splitterGrip draws nothing where it does not fit") {
    // Shorter than the grip's 12 pixels; narrower than a dot.
    CHECK_FALSE(splitterGrip(ImageRect{0.0f, 0.0f, 7.0f, 11.0f}, 1.0f));
    CHECK_FALSE(splitterGrip(ImageRect{0.0f, 0.0f, 1.0f, 100.0f}, 1.0f));
    CHECK_FALSE(splitterGrip(ImageRect{0.0f, 0.0f, 7.0f, 100.0f}, 0.0f));
    // Exactly the grip's height is enough.
    CHECK(splitterGrip(ImageRect{0.0f, 0.0f, 7.0f, 12.0f}, 1.0f));
}
