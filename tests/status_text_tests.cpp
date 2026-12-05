#include "status_text.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "allocation_counter.hpp"
#include "camera_capture.hpp"
#include "detection_view.hpp"

using behind_you::CameraState;
using behind_you::cameraStatus;
using behind_you::DetectionStatus;
using behind_you::detectionNotice;
using behind_you::formatCameraLabel;
using behind_you::formatStatsText;
using behind_you::StatusText;
using behind_you::StatusTone;
using behind_you::test::AllocationCounter;

TEST_CASE("cameraStatus names each camera state and how it reads") {
    CHECK(cameraStatus(CameraState::Opening).text == "Connecting");
    CHECK(cameraStatus(CameraState::Opening).tone == StatusTone::Pending);
    CHECK(cameraStatus(CameraState::Running).text == "Connected");
    CHECK(cameraStatus(CameraState::Running).tone == StatusTone::Good);
    CHECK(cameraStatus(CameraState::Retrying).text == "Reconnecting");
    CHECK(cameraStatus(CameraState::Retrying).tone == StatusTone::Pending);
    CHECK(cameraStatus(CameraState::Failed).text == "Failed");
    CHECK(cameraStatus(CameraState::Failed).tone == StatusTone::Bad);
}

TEST_CASE("formatStatsText shows both rates and the inference time while all runs") {
    std::array<char, 96> out{};
    const std::string_view text = formatStatsText(out, CameraState::Running, 30.04f,
                                                  DetectionStatus::Running, 19.36f, 48.25f);
    CHECK(text == "Camera 30.0 FPS | Detection 19.4 FPS | 48.2 ms");
    CHECK(std::string_view(out.data()) == text);
}

TEST_CASE("formatStatsText leaves out numbers that would be stale") {
    std::array<char, 96> out{};
    CHECK(formatStatsText(out, CameraState::Retrying, 30.0f, DetectionStatus::Paused, 19.0f,
                          48.0f) == "Camera -- | Detection paused");
    CHECK(formatStatsText(out, CameraState::Running, 30.0f, DetectionStatus::Off, 0.0f, 0.0f) ==
          "Camera 30.0 FPS | Detection off");
    CHECK(formatStatsText(out, CameraState::Running, 30.0f, DetectionStatus::Failing, 19.0f,
                          48.0f) == "Camera 30.0 FPS | Detection failing");
    CHECK(formatStatsText(out, CameraState::Failed, 0.0f, DetectionStatus::Stopped, 0.0f,
                          0.0f) == "Camera -- | Detection stopped");
}

TEST_CASE("formatStatsText cuts what does not fit and still ends it") {
    std::array<char, 12> out{};
    out.fill('#');
    const std::string_view text = formatStatsText(out, CameraState::Running, 30.0f,
                                                  DetectionStatus::Running, 19.0f, 48.0f);
    CHECK(text == "Camera 30.0");
    CHECK(std::string_view(out.data()) == "Camera 30.0");
    CHECK(formatStatsText(std::span<char>(), CameraState::Running, 30.0f,
                          DetectionStatus::Running, 19.0f, 48.0f)
              .empty());
}

TEST_CASE("formatCameraLabel numbers the camera as the console does, from 0") {
    std::array<char, 32> out{};
    const std::string_view text = formatCameraLabel(out, 0, 1280, 720);
    CHECK(text == "CAM 00  1280x720");
    CHECK(std::string_view(out.data()) == text);
    CHECK(formatCameraLabel(out, 1, 640, 480) == "CAM 01  640x480");
}

TEST_CASE("detectionNotice explains why there are no boxes, and is empty while running") {
    std::array<char, 96> out{};
    StatusText notice = detectionNotice(out, DetectionStatus::Running, CameraState::Running);
    CHECK(notice.text.empty());

    notice = detectionNotice(out, DetectionStatus::Paused, CameraState::Retrying);
    CHECK(notice.text == "Detection paused: camera retrying");
    CHECK(notice.tone == StatusTone::Neutral);

    notice = detectionNotice(out, DetectionStatus::Off, CameraState::Running);
    CHECK(notice.text == "Detection off: model not loaded (see the console).");
    CHECK(notice.tone == StatusTone::Neutral);

    notice = detectionNotice(out, DetectionStatus::Stopped, CameraState::Running);
    CHECK(notice.text == "Detection stopped after an error (see the console).");
    CHECK(notice.tone == StatusTone::Bad);

    notice = detectionNotice(out, DetectionStatus::Failing, CameraState::Running);
    CHECK(notice.text == "Detection failing (see the console).");
    CHECK(notice.tone == StatusTone::Bad);
}

TEST_CASE("The status texts do not allocate") {
    std::array<char, 96> out{};
    AllocationCounter allocations;
    formatStatsText(out, CameraState::Running, 30.0f, DetectionStatus::Running, 19.0f, 48.0f);
    formatStatsText(out, CameraState::Opening, 0.0f, DetectionStatus::Paused, 0.0f, 0.0f);
    detectionNotice(out, DetectionStatus::Paused, CameraState::Opening);
    formatCameraLabel(out, 0, 1280, 720);
    const std::uint64_t count = allocations.count();
    CHECK(count == 0);
}
