#include "opencv_threads.hpp"

#include <stdexcept>

#include <catch2/catch_test_macros.hpp>
#include <opencv2/core.hpp>

using behind_you::test::ScopedOpenCvThreads;

TEST_CASE("ScopedOpenCvThreads puts the thread count back when the scope ends") {
    const int before = cv::getNumThreads();
    {
        const ScopedOpenCvThreads one(1);
        CHECK(cv::getNumThreads() == 1);
    }
    CHECK(cv::getNumThreads() == before);
}

TEST_CASE("ScopedOpenCvThreads puts the thread count back when the scope ends by exception") {
    // Regression: a test set one thread and restored the count on its last line, so a failed
    // REQUIRE before it left the rest of the run (other tests, the benchmarks) on one thread.
    const int before = cv::getNumThreads();
    try {
        const ScopedOpenCvThreads one(1);
        throw std::runtime_error("stands in for a failed REQUIRE");
    } catch (const std::runtime_error&) {
        CHECK(cv::getNumThreads() == before);
    }
}
