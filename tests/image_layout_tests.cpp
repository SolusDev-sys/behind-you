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
