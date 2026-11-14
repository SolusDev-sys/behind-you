#include "person_detector.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>

#include "allocation_counter.hpp"
#include "opencv_threads.hpp"
#include "temp_dir.hpp"
#include "test_paths.hpp"

using behind_you::Detection;
using behind_you::test::AllocationCounter;
using behind_you::Letterbox;
using behind_you::LetterboxPreprocessor;
using behind_you::PersonDetector;
using behind_you::test::ScopedOpenCvThreads;
using behind_you::test::TempDir;
using Catch::Matchers::WithinAbs;

namespace {

float blobAt(const cv::Mat& blob, int channel, int y, int x) {
    return blob.ptr<float>(0, channel)[y * blob.size[3] + x];
}

}  // namespace

TEST_CASE("LetterboxPreprocessor builds an RGB, 0..1, grey-padded NCHW blob") {
    LetterboxPreprocessor pre({8, 8});
    // 8x4 frame -> scale 1, bands of 2 rows above and below.
    const cv::Mat bgr(4, 8, CV_8UC3, cv::Scalar(10, 20, 30));  // B=10 G=20 R=30
    Letterbox lb;
    REQUIRE(pre.run(bgr, lb));
    CHECK(lb.padY == 2);

    const cv::Mat& blob = pre.blob();
    REQUIRE(blob.dims == 4);
    CHECK(blob.size[0] == 1);
    CHECK(blob.size[1] == 3);
    CHECK(blob.size[2] == 8);
    CHECK(blob.size[3] == 8);

    // Content rows: plane 0 is R, plane 2 is B.
    CHECK_THAT(blobAt(blob, 0, 3, 4), WithinAbs(30.0 / 255.0, 1e-6));
    CHECK_THAT(blobAt(blob, 1, 3, 4), WithinAbs(20.0 / 255.0, 1e-6));
    CHECK_THAT(blobAt(blob, 2, 3, 4), WithinAbs(10.0 / 255.0, 1e-6));
    // Bands are Ultralytics' grey.
    CHECK_THAT(blobAt(blob, 0, 0, 0), WithinAbs(114.0 / 255.0, 1e-6));
    CHECK_THAT(blobAt(blob, 2, 7, 7), WithinAbs(114.0 / 255.0, 1e-6));
}

TEST_CASE("LetterboxPreprocessor reuses its buffers across frames") {
    LetterboxPreprocessor pre({64, 64});
    const cv::Mat frame(36, 64, CV_8UC3, cv::Scalar::all(50));
    Letterbox lb;
    REQUIRE(pre.run(frame, lb));
    const void* const data = pre.blob().data;
    REQUIRE(pre.run(frame, lb));
    REQUIRE(pre.run(cv::Mat(64, 48, CV_8UC3, cv::Scalar::all(50)), lb));
    CHECK(pre.blob().data == data);
}

TEST_CASE("LetterboxPreprocessor rejects unusable frames") {
    LetterboxPreprocessor pre({64, 64});
    Letterbox lb;
    CHECK_FALSE(pre.run(cv::Mat(), lb));
    CHECK_FALSE(pre.run(cv::Mat(36, 64, CV_8UC1), lb));
    CHECK_FALSE(pre.run(cv::Mat(36, 64, CV_8UC4), lb));
}

TEST_CASE("PersonDetector::load reports a missing model") {
    CHECK(PersonDetector::load("does-not-exist/yolov8n.onnx") == nullptr);
}

TEST_CASE("PersonDetector::load rejects a file that is not a model") {
    // This source file is certainly not an ONNX graph.
    CHECK(PersonDetector::load(__FILE__) == nullptr);
}

TEST_CASE("LetterboxPreprocessor handles a non-square input") {
    LetterboxPreprocessor pre({16, 8});
    const cv::Mat bgr(9, 16, CV_8UC3, cv::Scalar(10, 20, 30));  // scale 8/9 -> 14 x 8
    Letterbox lb;
    REQUIRE(pre.run(bgr, lb));
    const cv::Mat& blob = pre.blob();
    CHECK(blob.size[2] == 8);
    CHECK(blob.size[3] == 16);
    CHECK(lb.padX == 1);
    CHECK(lb.padY == 0);
    CHECK_THAT(blobAt(blob, 0, 4, 0), WithinAbs(114.0 / 255.0, 1e-6));  // left band
    CHECK_THAT(blobAt(blob, 0, 4, 8), WithinAbs(30.0 / 255.0, 1e-6));   // content, R
}

TEST_CASE("LetterboxPreprocessor allocates only cv::resize's internal buffers per frame") {
    LetterboxPreprocessor pre({416, 256});
    const cv::Mat frame(720, 1280, CV_8UC3, cv::Scalar::all(80));
    Letterbox lb;
    REQUIRE(pre.run(frame, lb));  // the first frame sizes the buffers

    constexpr int kFrames = 10;
    bool allOk = true;
    AllocationCounter allocations;
    for (int i = 0; i < kFrames; ++i) {
        allOk = pre.run(frame, lb) && allOk;
    }
    const std::uint64_t count = allocations.count();
    CHECK(allOk);
    // Measured with OpenCV 4.14: cv::resize (INTER_LINEAR) allocates 2 small work buffers per
    // call inside OpenCV. Our own buffers (canvas, float image, blob) must not add any.
    CHECK(count <= 2 * kFrames);
}

TEST_CASE("Post-processing allocates nothing per frame") {
    const cv::Size input(416, 256);
    const cv::Size frame(1280, 720);
    const Letterbox lb = behind_you::computeLetterbox(frame.width, frame.height, input);
    const int sizes[] = {1, 84, behind_you::yoloCandidateCount(input)};
    cv::Mat output(3, sizes, CV_32F, cv::Scalar(0));
    // Overlapping person candidates, so decode and NMS both do real work.
    for (int i = 0; i < 5; ++i) {
        output.ptr<float>(0, 0)[i] = 200.0f + static_cast<float>(i);  // cx
        output.ptr<float>(0, 1)[i] = 128.0f;                           // cy
        output.ptr<float>(0, 2)[i] = 60.0f;                            // w
        output.ptr<float>(0, 3)[i] = 120.0f;                           // h
        output.ptr<float>(0, 4)[i] = 0.9f - 0.1f * static_cast<float>(i);  // person score
    }
    std::vector<Detection> people;
    people.reserve(512);  // as PersonDetector::detect does once

    bool allOk = true;
    AllocationCounter allocations;
    for (int i = 0; i < 10; ++i) {
        allOk = behind_you::decodePersons(output, lb, frame, 0.4f, people) && allOk;
        behind_you::nonMaxSuppress(people, 0.45f);
    }
    const std::uint64_t count = allocations.count();
    CHECK(allOk);
    CHECK(people.size() == 1);
    CHECK(count == 0);
}

namespace {

constexpr int kMeasuredCalls = 5;

// Allocations made by kMeasuredCalls calls of `step`, after one warm-up call. The total, not a
// per-call average: integer division would round up to kMeasuredCalls - 1 stray allocations
// away on each side of a comparison.
template <typename Step>
std::uint64_t allocationsOverCalls(Step step) {
    step();
    AllocationCounter allocations;
    for (int i = 0; i < kMeasuredCalls; ++i) {
        step();
    }
    return allocations.count();
}

}  // namespace

TEST_CASE("PersonDetector::detect allocates no more than OpenCV's own forward pass") {
    // Regression: detect() called net.forward() without an output name, so OpenCV built a
    // vector of every layer's name on each frame just to pick the last one.
    const auto& file = GENERATE(from_range(behind_you::test::kModels));
    const std::filesystem::path model =
        std::filesystem::path(behind_you::test::kModelsDir) / file.name;
    if (!std::filesystem::exists(model)) {
        SKIP("model not present: " << model.string() << " (see models/README.md)");
    }
    CAPTURE(file.name);
    // As in the app; also keeps thread-pool start-up out of the count.
    const ScopedOpenCvThreads oneThread(1);

    // The floor: what OpenCV DNN allocates internally for one inference, which is outside
    // our control (thousands per frame with OpenCV 4.14).
    cv::dnn::Net net = cv::dnn::readNetFromONNX(model.string());
    net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
    net.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
    const int blobSizes[] = {1, 3, file.height, file.width};
    const cv::Mat blob(4, blobSizes, CV_32F, cv::Scalar(0.5));
    const std::string outputName = net.getUnconnectedOutLayersNames().front();
    cv::Mat output;
    const std::uint64_t floor = allocationsOverCalls([&] {
        net.setInput(blob);
        output = net.forward(outputName);
    });

    const std::unique_ptr<PersonDetector> detector = PersonDetector::load(model);
    REQUIRE(detector != nullptr);
    const cv::Mat frame(720, 1280, CV_8UC3, cv::Scalar::all(80));
    std::vector<Detection> people;
    const std::uint64_t detect = allocationsOverCalls([&] { detector->detect(frame, people); });

    CAPTURE(floor, detect);
    // On top of the floor only cv::resize's 2 work buffers per call (see the preprocessing
    // test).
    CHECK(detect <= floor + 2 * kMeasuredCalls);
}

TEST_CASE("PersonDetector with the real models") {
    const auto& file = GENERATE(from_range(behind_you::test::kModels));
    const std::filesystem::path model =
        std::filesystem::path(behind_you::test::kModelsDir) / file.name;
    if (!std::filesystem::exists(model)) {
        SKIP("model not present: " << model.string() << " (see models/README.md)");
    }
    CAPTURE(file.name);
    const std::unique_ptr<PersonDetector> detector = PersonDetector::load(model);
    REQUIRE(detector != nullptr);
    CHECK(detector->inputSize() == cv::Size(file.width, file.height));

    std::vector<Detection> people;
    SECTION("finds nobody in a blank frame") {
        REQUIRE(detector->detect(cv::Mat(720, 1280, CV_8UC3, cv::Scalar::all(0)), people));
        CHECK(people.empty());
    }
    SECTION("rejects a frame that is not BGR") {
        CHECK_FALSE(detector->detect(cv::Mat(720, 1280, CV_8UC4, cv::Scalar::all(0)), people));
        CHECK(people.empty());
        // Regression: an unusable frame left no reason behind, so nothing was ever logged.
        CHECK_FALSE(std::string_view(detector->lastError()).empty());
    }
}

// A copy would share its buffers with the original: cv::Mat copies are shallow, and the
// preprocessor's plane headers point into its own blob.
static_assert(!std::is_copy_constructible_v<LetterboxPreprocessor>);
static_assert(!std::is_copy_assignable_v<LetterboxPreprocessor>);
static_assert(!std::is_copy_constructible_v<PersonDetector>);
static_assert(!std::is_copy_assignable_v<PersonDetector>);

TEST_CASE("PersonDetector::load copes with a path outside the ANSI code page") {
    // Regression: load() began with modelPath.string(), which throws std::system_error for a
    // path the ANSI code page cannot express, e.g. the model beside an exe under a user folder
    // named in another script. The app then ended at start-up instead of running without
    // detection. Cyrillic and CJK together fit no single ANSI code page.
    const TempDir dir(L"behind-you-\u0412\u043b\u0430\u0434-\u6a21\u578b");

    SECTION("a missing model is reported, not thrown") {
        std::unique_ptr<PersonDetector> detector;
        REQUIRE_NOTHROW(detector = PersonDetector::load(dir.path() / "missing.onnx"));
        CHECK(detector == nullptr);
    }
    SECTION("a model in such a folder loads") {
        const auto& file = behind_you::test::kModels[2];
        const std::filesystem::path source =
            std::filesystem::path(behind_you::test::kModelsDir) / file.name;
        if (!std::filesystem::exists(source)) {
            SKIP("model not present: " << source.string() << " (see models/README.md)");
        }
        const std::filesystem::path model = dir.path() / file.name;
        std::filesystem::copy_file(source, model);
        std::unique_ptr<PersonDetector> detector;
        REQUIRE_NOTHROW(detector = PersonDetector::load(model));
        REQUIRE(detector != nullptr);
        CHECK(detector->inputSize() == cv::Size(file.width, file.height));
    }
}
