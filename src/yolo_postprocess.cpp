#include "yolo_postprocess.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace behind_you {

namespace {

constexpr int kBoxValues = 4;  // cx, cy, w, h
constexpr int kPersonClass = 0;

}  // namespace

Letterbox computeLetterbox(int frameWidth, int frameHeight, cv::Size input) {
    if (frameWidth <= 0 || frameHeight <= 0 || input.width <= 0 || input.height <= 0) {
        return {};
    }
    Letterbox lb;
    lb.scale = std::min(static_cast<float>(input.width) / static_cast<float>(frameWidth),
                        static_cast<float>(input.height) / static_cast<float>(frameHeight));
    lb.width = std::min(input.width,
                        static_cast<int>(std::lround(static_cast<float>(frameWidth) * lb.scale)));
    lb.height = std::min(
        input.height, static_cast<int>(std::lround(static_cast<float>(frameHeight) * lb.scale)));
    lb.padX = (input.width - lb.width) / 2;
    lb.padY = (input.height - lb.height) / 2;
    return lb;
}

int yoloCandidateCount(cv::Size input) {
    int count = 0;
    for (const int stride : {8, 16, 32}) {
        count += (input.width / stride) * (input.height / stride);
    }
    return count;
}

bool isYoloDetectionOutput(const cv::Mat& output, cv::Size input) {
    return output.dims == 3 && output.type() == CV_32F && output.size[0] == 1 &&
           output.size[1] == kYoloAttributes && output.size[2] == yoloCandidateCount(input);
}

bool decodePersons(const cv::Mat& output, const Letterbox& letterbox, cv::Size frame,
                   float minScore, std::vector<Detection>& out) {
    out.clear();
    if (output.dims != 3 || output.size[0] != 1 || output.size[1] <= kBoxValues + kPersonClass ||
        output.type() != CV_32F || !output.isContinuous() || letterbox.scale <= 0.0f) {
        return false;
    }
    const int attributes = output.size[1];
    const int candidates = output.size[2];
    // Attribute-major: all cx values, then all cy values, ... then each class's scores.
    const float* data = output.ptr<float>();
    const auto row = [&](int attribute) {
        return data + static_cast<std::ptrdiff_t>(attribute) * candidates;
    };
    const float* personScores = row(kBoxValues + kPersonClass);
    const float frameW = static_cast<float>(frame.width);
    const float frameH = static_cast<float>(frame.height);

    for (int i = 0; i < candidates; ++i) {
        const float score = personScores[i];
        if (score < minScore) {
            continue;
        }
        // Person must be the best class, as in Ultralytics' own labelling: a box the model
        // is surer is a dog or a poster should not count as someone behind the user.
        bool personIsBest = true;
        for (int c = kBoxValues + kPersonClass + 1; c < attributes; ++c) {
            if (row(c)[i] > score) {
                personIsBest = false;
                break;
            }
        }
        if (!personIsBest) {
            continue;
        }

        const float cx = row(0)[i];
        const float cy = row(1)[i];
        const float w = row(2)[i];
        const float h = row(3)[i];
        const float padX = static_cast<float>(letterbox.padX);
        const float padY = static_cast<float>(letterbox.padY);
        const float x0 = std::clamp((cx - 0.5f * w - padX) / letterbox.scale, 0.0f, frameW);
        const float y0 = std::clamp((cy - 0.5f * h - padY) / letterbox.scale, 0.0f, frameH);
        const float x1 = std::clamp((cx + 0.5f * w - padX) / letterbox.scale, 0.0f, frameW);
        const float y1 = std::clamp((cy + 0.5f * h - padY) / letterbox.scale, 0.0f, frameH);
        if (x1 <= x0 || y1 <= y0) {
            continue;  // entirely inside the padding
        }
        out.push_back({cv::Rect2f(x0, y0, x1 - x0, y1 - y0), score});
    }
    return true;
}

float intersectionOverUnion(const cv::Rect2f& a, const cv::Rect2f& b) {
    const float overlap = (a & b).area();
    const float combined = a.area() + b.area() - overlap;
    return combined > 0.0f ? overlap / combined : 0.0f;
}

void nonMaxSuppress(std::vector<Detection>& detections, float iouThreshold) {
    std::sort(detections.begin(), detections.end(),
              [](const Detection& a, const Detection& b) { return a.score > b.score; });
    // Everything before `kept` survived and outscores the candidate, so comparing against
    // the kept prefix is exactly greedy NMS, done in place.
    std::size_t kept = 0;
    for (std::size_t i = 0; i < detections.size(); ++i) {
        bool suppressed = false;
        for (std::size_t k = 0; k < kept; ++k) {
            if (intersectionOverUnion(detections[k].box, detections[i].box) > iouThreshold) {
                suppressed = true;
                break;
            }
        }
        if (!suppressed) {
            detections[kept++] = detections[i];
        }
    }
    detections.resize(kept);
}

}  // namespace behind_you