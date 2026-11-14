#pragma once

#include <opencv2/core.hpp>

namespace behind_you::test {

// Sets OpenCV's thread count for a scope and puts the previous one back when the scope ends,
// also when it ends by exception (a failed REQUIRE, an OpenCV error). The setting is
// process-wide, so one that leaks changes every later test and benchmark of the run.
class ScopedOpenCvThreads {
public:
    explicit ScopedOpenCvThreads(int threads) : previous_(cv::getNumThreads()) {
        cv::setNumThreads(threads);
    }
    ~ScopedOpenCvThreads() { cv::setNumThreads(previous_); }

    ScopedOpenCvThreads(const ScopedOpenCvThreads&) = delete;
    ScopedOpenCvThreads& operator=(const ScopedOpenCvThreads&) = delete;

private:
    int previous_;
};

}  // namespace behind_you::test
