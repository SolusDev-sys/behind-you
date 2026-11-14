#pragma once

#include <vector>

#include <opencv2/core.hpp>

namespace behind_you {

// Starting values; tune on measurements, not by eye.
constexpr float kMinPersonScore = 0.40f;
constexpr float kNmsIou = 0.45f;

// How a camera frame is fitted into the model's input without distortion: scaled by
// `scale` to width x height, then centred with grey bands of padX / padY pixels. Model boxes map
// back with x_frame = (x_model - padX) / scale. scale is 0 for an unusable frame size.
struct Letterbox {
    float scale = 0.0f;
    int width = 0;
    int height = 0;
    int padX = 0;
    int padY = 0;
};

Letterbox computeLetterbox(int frameWidth, int frameHeight, cv::Size input);

// One person found in a frame: box in frame pixels and the model's confidence (0..1).
struct Detection {
    cv::Rect2f box;
    float score = 0.0f;
};

// Number of candidates a YOLOv8 head produces for an input (strides 8, 16 and 32).
int yoloCandidateCount(cv::Size input);

// Values per candidate in a YOLOv8 detection export with the COCO classes: 4 for the box and
// 80 class scores.
constexpr int kYoloAttributes = 84;

// True if `output` is shaped like the output of such an export for `input`: float,
// 1 x kYoloAttributes x yoloCandidateCount(input). The other single-output YOLOv8 exports
// differ in the middle dimension (pose: 56, oriented boxes: 20). They must not pass for a
// detection export: decodePersons would read their extra rows as class scores, find a
// "class" that outscores person for nearly every candidate, and never report anyone.
bool isYoloDetectionOutput(const cv::Mat& output, cv::Size input);

// Reads a YOLOv8 output of shape 1 x (4 + classes) x candidates, keeping candidates whose best
// class is person (class 0) with at least `minScore`. Boxes are mapped back to the frame and
// clamped to it. `out` is cleared first and keeps its capacity between calls. Returns false if
// the tensor's shape or type is not a YOLOv8 output.
bool decodePersons(const cv::Mat& output, const Letterbox& letterbox, cv::Size frame,
                   float minScore, std::vector<Detection>& out);

// Greedy non-maximum suppression in place: keeps the highest-scoring box of every group that
// overlaps by more than `iouThreshold`. Result is sorted by descending score. No allocation.
void nonMaxSuppress(std::vector<Detection>& detections, float iouThreshold);

float intersectionOverUnion(const cv::Rect2f& a, const cv::Rect2f& b);

}  // namespace behind_you