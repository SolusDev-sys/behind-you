// Hidden benchmarks: run with  behind-you-tests.exe "[benchmark]"
// Not part of ctest. Per-stage cost of person detection at the camera's 1280x720, for every
// model export present in models/.

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <catch2/benchmark/catch_benchmark.hpp>
#include <catch2/catch_test_macros.hpp>
#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>

#include "opencv_threads.hpp"
#include "person_detector.hpp"
#include "test_paths.hpp"
#include "yolo_postprocess.hpp"

using namespace behind_you;

namespace {

cv::Mat randomFrame() {
    cv::Mat frame(720, 1280, CV_8UC3);
    cv::randu(frame, cv::Scalar::all(0), cv::Scalar::all(255));
    return frame;
}

}  // namespace

TEST_CASE("Person detection cost per stage at 1280x720", "[.][benchmark]") {
    const cv::Mat frame = randomFrame();
    for (const auto& file : test::kModels) {
        const std::filesystem::path model = std::filesystem::path(test::kModelsDir) / file.name;
        if (!std::filesystem::exists(model)) {
            WARN("skipped, not present: " << model.string());
            continue;
        }
        const std::string tag = std::string(" [") + file.name + "]";
        const cv::Size input(file.width, file.height);

        LetterboxPreprocessor pre(input);
        Letterbox lb;
        REQUIRE(pre.run(frame, lb));

        cv::dnn::Net net = cv::dnn::readNetFromONNX(model.string());
        net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        net.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
        net.setInput(pre.blob());
        cv::Mat output = net.forward();  // warm-up

        const std::unique_ptr<PersonDetector> detector = PersonDetector::load(model);
        REQUIRE(detector != nullptr);
        std::vector<Detection> people;
        people.reserve(512);

        BENCHMARK("preprocess" + tag) {
            return pre.run(frame, lb);
        };
        BENCHMARK("inference" + tag) {
            net.setInput(pre.blob());
            output = net.forward();
            return output.data;
        };
        BENCHMARK("postprocess" + tag) {
            decodePersons(output, lb, frame.size(), kMinPersonScore, people);
            nonMaxSuppress(people, kNmsIou);
            return people.size();
        };
        BENCHMARK("detect, all stages" + tag) {
            return detector->detect(frame, people);
        };
    }
}

TEST_CASE("Inference cost by OpenCV thread count", "[.][benchmark][threads]") {
    // The default model: thread count matters most for the one the app runs.
    const auto& file = test::kModels[2];
    const std::filesystem::path model = std::filesystem::path(test::kModelsDir) / file.name;
    if (!std::filesystem::exists(model)) {
        SKIP("model not present: " << model.string());
    }
    const int defaultThreads = cv::getNumThreads();
    WARN("OpenCV default threads: " << defaultThreads << ", CPUs: " << cv::getNumberOfCPUs());

    LetterboxPreprocessor pre({file.width, file.height});
    Letterbox lb;
    REQUIRE(pre.run(randomFrame(), lb));
    cv::dnn::Net net = cv::dnn::readNetFromONNX(model.string());
    net.setInput(pre.blob());
    cv::Mat output = net.forward();

    for (const int threads : {1, 2, 4, 8}) {
        const test::ScopedOpenCvThreads scoped(threads);
        BENCHMARK("forward, threads=" + std::to_string(threads)) {
            net.setInput(pre.blob());
            output = net.forward();
            return output.data;
        };
    }
}
