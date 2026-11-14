#include "image_layout.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using behind_you::fitPreservingAspect;
using Catch::Matchers::WithinAbs;

TEST_CASE("fitPreservingAspect letterboxes a wide image into a tall area") {
    const auto size = fitPreservingAspect(640.0f, 480.0f, 400.0f, 1000.0f);
    CHECK_THAT(size.width, WithinAbs(400.0, 1e-3));
    CHECK_THAT(size.height, WithinAbs(300.0, 1e-3));
}

TEST_CASE("fitPreservingAspect pillarboxes into a wide area") {
    const auto size = fitPreservingAspect(640.0f, 480.0f, 2000.0f, 600.0f);
    CHECK_THAT(size.width, WithinAbs(800.0, 1e-3));
    CHECK_THAT(size.height, WithinAbs(600.0, 1e-3));
}

TEST_CASE("fitPreservingAspect fills an area with the same aspect exactly") {
    const auto size = fitPreservingAspect(640.0f, 480.0f, 1280.0f, 960.0f);
    CHECK_THAT(size.width, WithinAbs(1280.0, 1e-3));
    CHECK_THAT(size.height, WithinAbs(960.0, 1e-3));
}

TEST_CASE("fitPreservingAspect returns zero for degenerate input") {
    const auto check = [](float sw, float sh, float aw, float ah) {
        const auto size = fitPreservingAspect(sw, sh, aw, ah);
        CHECK(size.width == 0.0f);
        CHECK(size.height == 0.0f);
    };
    check(0.0f, 480.0f, 100.0f, 100.0f);
    check(640.0f, 0.0f, 100.0f, 100.0f);
    check(640.0f, 480.0f, 0.0f, 100.0f);
    check(640.0f, 480.0f, 100.0f, -5.0f);
}

TEST_CASE("mapToDisplay places a frame box on the scaled, offset preview") {
    using behind_you::ImageRect;
    using behind_you::mapToDisplay;
    // A 1280x720 frame drawn at half size, starting at (100, 50).
    const ImageRect r =
        mapToDisplay({540.0f, 160.0f, 200.0f, 400.0f}, {1280.0f, 720.0f}, 100.0f, 50.0f,
                     {640.0f, 360.0f});
    CHECK_THAT(r.x, WithinAbs(370.0, 1e-3));
    CHECK_THAT(r.y, WithinAbs(130.0, 1e-3));
    CHECK_THAT(r.width, WithinAbs(100.0, 1e-3));
    CHECK_THAT(r.height, WithinAbs(200.0, 1e-3));
}

TEST_CASE("mapToDisplay returns an empty rect for degenerate sizes") {
    using behind_you::mapToDisplay;
    const auto r = mapToDisplay({1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 720.0f}, 0.0f, 0.0f,
                                {640.0f, 360.0f});
    CHECK(r.width == 0.0f);
    CHECK(r.height == 0.0f);
}
