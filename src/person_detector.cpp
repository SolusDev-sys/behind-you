#include "person_detector.hpp"

#include <cstddef>
#include <format>
#include <fstream>
#include <ios>
#include <iostream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <opencv2/imgproc.hpp>

#include "fixed_text.hpp"
#include "path_text.hpp"

namespace behind_you {

namespace {

// Ultralytics pads with this grey; matching it keeps the model's inputs like its training data.
const cv::Scalar kPadColor(114, 114, 114);

// Enough for the candidates above threshold in a busy frame; the vector only grows past it.
constexpr std::size_t kCandidateCapacity = 512;

// YOLOv8's coarsest stride; input sides must be multiples of it.
constexpr int kStride = 32;

// The input size the ONNX file declares (static exports only), or an empty size.
cv::Size declaredInputSize(const cv::dnn::Net& net) {
    std::vector<cv::dnn::MatShape> inShapes;
    std::vector<cv::dnn::MatShape> outShapes;
    // Layer 0 is the network input; its output shape is what the model was exported with.
    net.getLayerShapes(cv::dnn::MatShape(), 0, inShapes, outShapes);
    if (outShapes.size() != 1 || outShapes[0].size() != 4) {
        return {};
    }
    const cv::dnn::MatShape& s = outShapes[0];
    if (s[0] != 1 || s[1] != 3 || s[2] <= 0 || s[3] <= 0 || s[2] % kStride != 0 ||
        s[3] % kStride != 0) {
        return {};
    }
    return {s[3], s[2]};
}

// The whole file, or nothing if it cannot be read. Read here, through std::filesystem, because
// OpenCV opens files by narrow string: a path with characters outside the ANSI code page (a
// user folder in another script) cannot be handed to it at all.
std::vector<uchar> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = file ? std::streamoff(file.tellg()) : std::streamoff(-1);
    if (size <= 0) {
        return {};
    }
    std::vector<uchar> bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return {};
    }
    return bytes;
}

// "1 x 56 x 8400", for the message about an export of the wrong kind.
std::string shapeText(const cv::Mat& mat) {
    std::string text;
    for (int i = 0; i < mat.dims; ++i) {
        text += std::format("{}{}", i == 0 ? "" : " x ", mat.size[i]);
    }
    return text;
}

}  // namespace

LetterboxPreprocessor::LetterboxPreprocessor(cv::Size input)
    : input_(input), canvas_(input, CV_8UC3, kPadColor), scaled_(input, CV_32FC3) {
    const int sizes[] = {1, 3, input.height, input.width};
    blob_.create(4, sizes, CV_32F);
    // OpenCV is BGR, the model wants RGB: B goes to plane 2, R to plane 0.
    for (int c = 0; c < 3; ++c) {
        planes_[static_cast<std::size_t>(c)] = cv::Mat(input, CV_32F, blob_.ptr<float>(0, 2 - c));
    }
}

bool LetterboxPreprocessor::run(const cv::Mat& bgr, Letterbox& letterbox) {
    if (bgr.empty() || bgr.type() != CV_8UC3) {
        return false;
    }
    letterbox = computeLetterbox(bgr.cols, bgr.rows, input_);
    if (letterbox.scale <= 0.0f) {
        return false;
    }
    if (bgr.size() != lastFrame_) {
        // The bands only move when the frame size does.
        canvas_.setTo(kPadColor);
        lastFrame_ = bgr.size();
    }
    cv::Mat content =
        canvas_(cv::Rect(letterbox.padX, letterbox.padY, letterbox.width, letterbox.height));
    // The ROI already has the target size and type, so resize writes into the canvas in place.
    cv::resize(bgr, content, content.size(), 0.0, 0.0, cv::INTER_LINEAR);
    canvas_.convertTo(scaled_, CV_32F, 1.0 / 255.0);
    // split() writes into the plane headers because their size and type already match.
    cv::split(scaled_, planes_.data());
    return true;
}

PersonDetector::PersonDetector(PrivateKey, cv::dnn::Net net, cv::Size input,
                               std::string outputName)
    : net_(std::move(net)),
      outputName_(std::move(outputName)),
      input_(input),
      preprocessor_(input) {}

std::unique_ptr<PersonDetector> PersonDetector::load(const std::filesystem::path& modelPath) {
    const std::string name = toUtf8(modelPath);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(modelPath, ec)) {
        std::cerr << std::format("detector: model not found: {}\n", name);
        return nullptr;
    }
    const std::vector<uchar> model = readFile(modelPath);
    if (model.empty()) {
        std::cerr << std::format("detector: could not read {}\n", name);
        return nullptr;
    }
    try {
        cv::dnn::Net net = cv::dnn::readNetFromONNX(model);
        if (net.empty()) {
            std::cerr << std::format("detector: could not read {}\n", name);
            return nullptr;
        }
        // The only backend/target pair this OpenCV build offers (see the startup diagnostic).
        net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        net.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);

        const cv::Size input = declaredInputSize(net);
        if (input.empty()) {
            std::cerr << std::format("detector: {} has no fixed 1 x 3 x H x W input with H and "
                                     "W multiples of {}\n",
                                     name, kStride);
            return nullptr;
        }

        // Named once here: forward() without a name lists every layer on each call to find
        // the last one, a few hundred allocations per frame.
        const std::vector<cv::String> outputs = net.getUnconnectedOutLayersNames();
        if (outputs.size() != 1) {
            std::cerr << std::format("detector: {} has {} outputs, expected 1\n", name,
                                     outputs.size());
            return nullptr;
        }

        auto detector =
            std::make_unique<PersonDetector>(PrivateKey{}, std::move(net), input, outputs.front());
        // Warm-up: OpenCV sets up layers lazily on the first forward, which would otherwise
        // land on the first camera frame. Its output also shows whether this is a detection
        // export at all.
        const cv::Mat blank(input, CV_8UC3, cv::Scalar::all(0));
        Letterbox lb;
        detector->preprocessor_.run(blank, lb);
        detector->net_.setInput(detector->preprocessor_.blob());
        detector->output_ = detector->net_.forward(detector->outputName_);
        if (!isYoloDetectionOutput(detector->output_, input)) {
            std::cerr << std::format("detector: {} is not a YOLOv8 detection export (expected "
                                     "output 1 x {} x {} for a {}x{} input, got {})\n",
                                     name, kYoloAttributes, yoloCandidateCount(input),
                                     input.width, input.height, shapeText(detector->output_));
            return nullptr;
        }
        return detector;
    } catch (const cv::Exception& e) {
        std::cerr << std::format("detector: failed to load {}: {}\n", name, e.what());
        return nullptr;
    }
}

bool PersonDetector::detect(const cv::Mat& bgr, std::vector<Detection>& out) {
    out.clear();
    lastError_[0] = '\0';
    if (out.capacity() < kCandidateCapacity) {
        out.reserve(kCandidateCapacity);
    }
    Letterbox lb;
    if (!preprocessor_.run(bgr, lb)) {
        // Reported like any other failure: a camera that only delivers such frames would
        // otherwise leave detection silently dead.
        copyTruncated("unusable frame (empty or not 8-bit BGR)", lastError_);
        return false;
    }
    try {
        net_.setInput(preprocessor_.blob());
        output_ = net_.forward(outputName_);
    } catch (const cv::Exception& e) {
        // Not printed here: this runs on the detection thread (see lastError()).
        copyTruncated(e.what(), lastError_);
        return false;
    }
    if (!decodePersons(output_, lb, bgr.size(), kMinPersonScore, out)) {
        copyTruncated("unexpected output shape", lastError_);
        return false;
    }
    nonMaxSuppress(out, kNmsIou);
    return true;
}

}  // namespace behind_you
