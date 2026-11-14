#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>

#include "yolo_postprocess.hpp"

namespace behind_you {

// Turns a BGR camera frame into the YOLOv8 input blob (1 x 3 x H x W float, RGB, 0..1,
// letterboxed with Ultralytics' grey 114). All buffers are allocated once and reused.
class LetterboxPreprocessor {
public:
    explicit LetterboxPreprocessor(cv::Size input);

    // Not copyable: cv::Mat copies share their buffer, and planes_ points into blob_, so a copy
    // would write into the original's canvas and blob.
    LetterboxPreprocessor(const LetterboxPreprocessor&) = delete;
    LetterboxPreprocessor& operator=(const LetterboxPreprocessor&) = delete;

    // Returns false for an empty or non-CV_8UC3 frame. On success blob() holds the input.
    bool run(const cv::Mat& bgr, Letterbox& letterbox);

    const cv::Mat& blob() const { return blob_; }

private:
    cv::Size input_;
    cv::Mat canvas_;   // H x W BGR, grey bands + resized frame
    cv::Mat scaled_;   // H x W float BGR, 0..1
    cv::Mat blob_;     // 1 x 3 x H x W float
    std::array<cv::Mat, 3> planes_;  // headers over blob_'s planes, in B, G, R order
    cv::Size lastFrame_;
};

// Finds people in a frame. The app uses PersonDetector; tests drive DetectionWorker with a
// fake, since no images of people are kept in the repository.
class Detector {
public:
    virtual ~Detector() = default;

    // People in `bgr`, highest score first. `out` keeps its capacity between calls. Returns
    // false (out empty) if the frame is unusable or detection failed; lastError() then says
    // which. Must not print: it runs on the detection thread.
    virtual bool detect(const cv::Mat& bgr, std::vector<Detection>& out) = 0;

    // Why the last detect() returned false; empty if it returned true.
    virtual const char* lastError() const = 0;
};

// YOLOv8n person detector on OpenCV DNN (CPU).
class PersonDetector final : public Detector {
    struct PrivateKey {
        explicit PrivateKey() = default;
    };

public:
    // Reads the ONNX file, takes the input size from the model (the exports in use are
    // 640x640, 640x384 and 416x256), and runs one warm-up inference that checks the output
    // shape, so a wrong export fails here rather than on the first frame. Returns nullptr (and
    // logs why) if the file is missing, unreadable or not a YOLOv8 detection export.
    static std::unique_ptr<PersonDetector> load(const std::filesystem::path& modelPath);

    // Use load(); the key keeps construction private while allowing std::make_unique.
    PersonDetector(PrivateKey, cv::dnn::Net net, cv::Size input, std::string outputName);
    PersonDetector(const PersonDetector&) = delete;
    PersonDetector& operator=(const PersonDetector&) = delete;

    bool detect(const cv::Mat& bgr, std::vector<Detection>& out) override;

    const char* lastError() const override { return lastError_.data(); }

    // Width x height the model takes.
    cv::Size inputSize() const { return input_; }

private:
    cv::dnn::Net net_;
    std::string outputName_;
    cv::Size input_;
    LetterboxPreprocessor preprocessor_;
    cv::Mat output_;
    std::array<char, 256> lastError_{};  // fixed size: filled on the detection thread
};

}  // namespace behind_you
