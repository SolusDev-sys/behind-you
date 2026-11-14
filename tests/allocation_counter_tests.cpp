#include "allocation_counter.hpp"

#include <cstdint>
#include <memory>

#include <catch2/catch_test_macros.hpp>
#include <opencv2/core.hpp>

using behind_you::test::AllocationCounter;

TEST_CASE("AllocationCounter counts allocations in the exe and in OpenCV's DLLs") {
    SECTION("nothing allocated") {
        AllocationCounter allocations;
        CHECK(allocations.count() == 0);
    }
    SECTION("operator new in code compiled into the exe") {
        AllocationCounter allocations;
        auto block = std::make_unique<int[]>(1000);
        const std::uint64_t count = allocations.count();
        CHECK(block != nullptr);
        CHECK(count >= 1);
    }
    SECTION("cv::Mat data, allocated inside opencv_core") {
        AllocationCounter allocations;
        const cv::Mat image(100, 100, CV_8UC3);
        const std::uint64_t count = allocations.count();
        CHECK(!image.empty());
        CHECK(count >= 1);
    }
}
