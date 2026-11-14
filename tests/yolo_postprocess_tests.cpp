#include "yolo_postprocess.hpp"

#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <opencv2/core.hpp>

using behind_you::computeLetterbox;
using behind_you::decodePersons;
using behind_you::Detection;
using behind_you::intersectionOverUnion;
using behind_you::isYoloDetectionOutput;
using behind_you::Letterbox;
using behind_you::nonMaxSuppress;
using behind_you::yoloCandidateCount;
using Catch::Matchers::WithinAbs;

namespace {

const cv::Size kInput(640, 640);
constexpr int kAttributes = 84;  // 4 box values + 80 COCO classes

// A YOLOv8-shaped output (1 x 84 x candidates), all zero.
cv::Mat makeOutput(int candidates) {
    const int sizes[] = {1, kAttributes, candidates};
    return cv::Mat(3, sizes, CV_32F, cv::Scalar::all(0));
}

void setCandidate(cv::Mat& output, int i, float cx, float cy, float w, float h, int cls,
                  float score) {
    const int candidates = output.size[2];
    float* data = output.ptr<float>();
    const auto at = [&](int attribute) -> float& { return data[attribute * candidates + i]; };
    at(0) = cx;
    at(1) = cy;
    at(2) = w;
    at(3) = h;
    at(4 + cls) = score;
}

}  // namespace

TEST_CASE("computeLetterbox fits common camera modes into the square input") {
    SECTION("1280x720: halved, grey bands above and below") {
        const Letterbox lb = computeLetterbox(1280, 720, kInput);
        CHECK(lb.scale == 0.5f);
        CHECK(lb.width == 640);
        CHECK(lb.height == 360);
        CHECK(lb.padX == 0);
        CHECK(lb.padY == 140);
    }
    SECTION("640x480: unscaled") {
        const Letterbox lb = computeLetterbox(640, 480, kInput);
        CHECK(lb.scale == 1.0f);
        CHECK(lb.height == 480);
        CHECK(lb.padY == 80);
    }
    SECTION("480x640 portrait: bands left and right") {
        const Letterbox lb = computeLetterbox(480, 640, kInput);
        CHECK(lb.padX == 80);
        CHECK(lb.padY == 0);
    }
    SECTION("square: fills the input") {
        const Letterbox lb = computeLetterbox(1000, 1000, kInput);
        CHECK(lb.width == 640);
        CHECK(lb.height == 640);
        CHECK(lb.padX == 0);
        CHECK(lb.padY == 0);
    }
    SECTION("unusable size") {
        CHECK(computeLetterbox(0, 720, kInput).scale == 0.0f);
    }
}

TEST_CASE("yoloCandidateCount matches the exports' candidate counts") {
    CHECK(yoloCandidateCount({640, 640}) == 8400);
    CHECK(yoloCandidateCount({640, 384}) == 5040);  // 80x48 + 40x24 + 20x12
    CHECK(yoloCandidateCount({416, 256}) == 2184);  // 52x32 + 26x16 + 13x8
}

TEST_CASE("isYoloDetectionOutput accepts only a detection export's output") {
    const auto shaped = [](int attributes, int candidates, int type = CV_32F) {
        const int sizes[] = {1, attributes, candidates};
        return cv::Mat(3, sizes, type, cv::Scalar::all(0));
    };
    CHECK(isYoloDetectionOutput(shaped(84, 8400), {640, 640}));
    CHECK(isYoloDetectionOutput(shaped(84, 2184), {416, 256}));

    // Regression: any output with at least 5 values per candidate was accepted, so a pose or
    // oriented-box export loaded without complaint and then never detected anyone.
    CHECK_FALSE(isYoloDetectionOutput(shaped(56, 8400), {640, 640}));  // yolov8n-pose
    CHECK_FALSE(isYoloDetectionOutput(shaped(20, 8400), {640, 640}));  // yolov8n-obb

    CHECK_FALSE(isYoloDetectionOutput(shaped(84, 8400), {416, 256}));  // another input size
    CHECK_FALSE(isYoloDetectionOutput(shaped(84, 8400, CV_8U), {640, 640}));
    CHECK_FALSE(isYoloDetectionOutput(cv::Mat(84, 8400, CV_32F), {640, 640}));  // 2 dimensions
    CHECK_FALSE(isYoloDetectionOutput(cv::Mat(), {640, 640}));
}

TEST_CASE("computeLetterbox fits 1280x720 into the 16:9 exports with little padding") {
    SECTION("640x384") {
        const Letterbox lb = computeLetterbox(1280, 720, {640, 384});
        CHECK(lb.scale == 0.5f);
        CHECK(lb.width == 640);
        CHECK(lb.height == 360);
        CHECK(lb.padX == 0);
        CHECK(lb.padY == 12);
    }
    SECTION("416x256") {
        const Letterbox lb = computeLetterbox(1280, 720, {416, 256});
        CHECK(lb.scale == 0.325f);
        CHECK(lb.width == 416);
        CHECK(lb.height == 234);
        CHECK(lb.padX == 0);
        CHECK(lb.padY == 11);
    }
}

TEST_CASE("decodePersons maps boxes back through a non-square letterbox") {
    cv::Mat output = makeOutput(1);
    // 416x256 input: scale 0.325, padY 11. A box centred at (208, 128), 65 x 130.
    setCandidate(output, 0, 208.0f, 128.0f, 65.0f, 130.0f, 0, 0.8f);
    const Letterbox lb = computeLetterbox(1280, 720, {416, 256});

    std::vector<Detection> people;
    REQUIRE(decodePersons(output, lb, cv::Size(1280, 720), 0.40f, people));

    REQUIRE(people.size() == 1);
    // x: (208 - 32.5) / 0.325 = 540;  y: (128 - 65 - 11) / 0.325 = 160.
    CHECK_THAT(people[0].box.x, WithinAbs(540.0, 1e-2));
    CHECK_THAT(people[0].box.y, WithinAbs(160.0, 1e-2));
    CHECK_THAT(people[0].box.width, WithinAbs(200.0, 1e-2));
    CHECK_THAT(people[0].box.height, WithinAbs(400.0, 1e-2));
}

TEST_CASE("decodePersons keeps people only and maps boxes back to the frame") {
    cv::Mat output = makeOutput(8);
    // Model space for a 1280x720 frame: scale 0.5, padY 140.
    setCandidate(output, 0, 320.0f, 320.0f, 100.0f, 200.0f, 0, 0.9f);   // person
    setCandidate(output, 1, 100.0f, 300.0f, 50.0f, 50.0f, 16, 0.95f);   // dog, not a person
    setCandidate(output, 2, 500.0f, 300.0f, 50.0f, 50.0f, 0, 0.30f);    // below threshold
    setCandidate(output, 3, 200.0f, 300.0f, 40.0f, 80.0f, 0, 0.60f);    // person ...
    setCandidate(output, 3, 200.0f, 300.0f, 40.0f, 80.0f, 62, 0.80f);   // ... but more a TV
    const Letterbox lb = computeLetterbox(1280, 720, kInput);

    std::vector<Detection> people;
    REQUIRE(decodePersons(output, lb, cv::Size(1280, 720), 0.40f, people));

    REQUIRE(people.size() == 1);
    CHECK(people[0].score == 0.9f);
    // x: (320 - 50) / 0.5 = 540;  y: (320 - 100 - 140) / 0.5 = 160.
    CHECK_THAT(people[0].box.x, WithinAbs(540.0, 1e-3));
    CHECK_THAT(people[0].box.y, WithinAbs(160.0, 1e-3));
    CHECK_THAT(people[0].box.width, WithinAbs(200.0, 1e-3));
    CHECK_THAT(people[0].box.height, WithinAbs(400.0, 1e-3));
}

TEST_CASE("decodePersons clamps boxes to the frame and drops boxes in the padding") {
    cv::Mat output = makeOutput(2);
    // Straddles the top band and the left edge.
    setCandidate(output, 0, 10.0f, 150.0f, 60.0f, 40.0f, 0, 0.8f);
    // Entirely inside the top band (y < 140).
    setCandidate(output, 1, 320.0f, 60.0f, 50.0f, 50.0f, 0, 0.8f);
    const Letterbox lb = computeLetterbox(1280, 720, kInput);

    std::vector<Detection> people;
    REQUIRE(decodePersons(output, lb, cv::Size(1280, 720), 0.40f, people));

    REQUIRE(people.size() == 1);
    CHECK(people[0].box.x == 0.0f);
    CHECK(people[0].box.y == 0.0f);
    // x1: (10 + 30) / 0.5 = 80;  y1: (150 + 20 - 140) / 0.5 = 60.
    CHECK_THAT(people[0].box.width, WithinAbs(80.0, 1e-3));
    CHECK_THAT(people[0].box.height, WithinAbs(60.0, 1e-3));
}

TEST_CASE("decodePersons rejects tensors that are not a YOLOv8 output") {
    const Letterbox lb = computeLetterbox(1280, 720, kInput);
    std::vector<Detection> people{{cv::Rect2f(0, 0, 1, 1), 1.0f}};

    CHECK_FALSE(decodePersons(cv::Mat(84, 8400, CV_32F), lb, cv::Size(1280, 720), 0.4f, people));
    CHECK(people.empty());
    const int wrongType[] = {1, 84, 10};
    CHECK_FALSE(decodePersons(cv::Mat(3, wrongType, CV_8U), lb, cv::Size(1280, 720), 0.4f,
                              people));
    CHECK_FALSE(decodePersons(makeOutput(10), Letterbox{}, cv::Size(1280, 720), 0.4f, people));
}

TEST_CASE("intersectionOverUnion") {
    CHECK(intersectionOverUnion({0, 0, 10, 10}, {0, 0, 10, 10}) == 1.0f);
    CHECK(intersectionOverUnion({0, 0, 10, 10}, {20, 0, 10, 10}) == 0.0f);
    CHECK_THAT(intersectionOverUnion({0, 0, 10, 10}, {5, 0, 10, 10}),
               WithinAbs(50.0 / 150.0, 1e-6));
    CHECK(intersectionOverUnion({0, 0, 0, 0}, {0, 0, 0, 0}) == 0.0f);
}

TEST_CASE("nonMaxSuppress keeps the best of overlapping boxes and all disjoint ones") {
    std::vector<Detection> detections = {
        {cv::Rect2f(0, 0, 100, 200), 0.70f},
        {cv::Rect2f(5, 5, 100, 200), 0.90f},     // overlaps the first, higher score
        {cv::Rect2f(500, 0, 100, 200), 0.50f},   // separate person
        {cv::Rect2f(10, 0, 100, 200), 0.60f},    // overlaps the first two
    };
    const auto capacity = detections.capacity();

    nonMaxSuppress(detections, 0.45f);

    REQUIRE(detections.size() == 2);
    CHECK(detections[0].score == 0.90f);
    CHECK(detections[1].score == 0.50f);
    CHECK(detections.capacity() == capacity);
}

TEST_CASE("nonMaxSuppress keeps two people standing close but not overlapping much") {
    std::vector<Detection> detections = {
        {cv::Rect2f(0, 0, 100, 200), 0.80f},
        {cv::Rect2f(70, 0, 100, 200), 0.75f},  // IoU = 30*200 / (2*20000 - 6000) ~ 0.18
    };
    nonMaxSuppress(detections, 0.45f);
    CHECK(detections.size() == 2);
}
