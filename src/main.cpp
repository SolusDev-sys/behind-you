// Milestone 3: live webcam preview with person detection, and a notification in the corner of
// the screen when someone appears behind the user.

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iostream>
#include <memory>
#include <optional>

#include <imgui.h>
#include <opencv2/core.hpp>

#include "app_options.hpp"
#include "app_window.hpp"
#include "camera_capture.hpp"
#include "detection_view.hpp"
#include "detection_worker.hpp"
#include "diagnostics.hpp"
#include "frame_texture.hpp"
#include "image_layout.hpp"
#include "notification_stack.hpp"
#include "notification_view.hpp"
#include "path_text.hpp"
#include "person_detector.hpp"
#include "status_notifications.hpp"

namespace behind_you {

namespace {

using Clock = std::chrono::steady_clock;

constexpr int kCameraIndex = 0;
constexpr int kWindowWidth = 1000;
constexpr int kWindowHeight = 720;

// 416x256: the fastest export, measured 28.8 ms per frame with OpenCV's 8 threads vs 59 ms for
// 640x384 and 107 ms for 640x640; with the app's 1 thread (kOpenCvThreads) it is ~50 ms, only
// just enough for the 20 results/s detection is paced to (kDetectionInterval). A 16:9 input
// wastes almost nothing on padding for the 1280x720 camera.
constexpr const char* kDefaultModel = "models/yolov8n_256x416.onnx";

constexpr int kOpenCvThreads = 1;

const ImU32 kBoxColor = IM_COL32(80, 220, 100, 255);
const ImVec4 kAlertColor(1.0f, 0.3f, 0.3f, 1.0f);

void drawDetectionBoxes(const DetectionView& view, ImVec2 imageMin, ImageSize imageSize) {
    if (view.result.frameSize.empty()) {
        return;
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImageSize frame{static_cast<float>(view.result.frameSize.width),
                          static_cast<float>(view.result.frameSize.height)};
    const float thickness = 2.0f * ImGui::GetStyle().FontScaleDpi;
    for (const Detection& person : view.result.people) {
        const ImageRect rectangle = mapToDisplay(
            {person.box.x, person.box.y, person.box.width, person.box.height}, frame,
            imageMin.x, imageMin.y, imageSize);
        draw->AddRect(ImVec2(rectangle.x, rectangle.y),
                      ImVec2(rectangle.x + rectangle.width, rectangle.y + rectangle.height),
                      kBoxColor, 0.0f, 0, thickness);
        // A stack buffer, not std::format: no heap allocation per box per frame.
        char label[16];
        const auto formatted =
            std::format_to_n(label, sizeof(label), "{:.2f}", person.score);
        draw->AddText(ImVec2(rectangle.x + thickness, rectangle.y + thickness), kBoxColor, label,
                      formatted.out);
    }
}

void drawDetectionStatus(const DetectionView& detection, DetectionStatus status,
                         CameraState camera) {
    switch (status) {
    case DetectionStatus::Off:
        ImGui::TextDisabled("Detection off: model not loaded (see the console).");
        break;
    case DetectionStatus::Stopped:
        ImGui::TextColored(kAlertColor, "Detection stopped after an error (see the console).");
        break;
    case DetectionStatus::Paused:
        ImGui::TextDisabled("Detection paused: camera %s", toString(camera));
        break;
    case DetectionStatus::Failing:
        ImGui::TextColored(kAlertColor, "Detection failing (see the console).");
        break;
    case DetectionStatus::Running:
        ImGui::Text("Detection: %d people  |  %.1f ms  |  %.1f FPS",
                    static_cast<int>(detection.result.people.size()),
                    static_cast<double>(detection.result.inferenceMs),
                    static_cast<double>(detection.worker->detectionFps()));
        break;
    }
}

void drawCameraWindow(const CameraCapture& camera, const FrameTexture& texture,
                      const DetectionView& detection) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(viewport->WorkSize, ImGuiCond_FirstUseEver);
    // Multi-viewports are on for the notifications only: without this, dragging the preview
    // over the edge of the app window would turn it into an OS window of its own.
    ImGui::SetNextWindowViewport(viewport->ID);

    if (ImGui::Begin("Camera")) {
        const CameraState state = camera.state();
        if (texture.valid()) {
            ImGui::Text("Camera %s  |  %dx%d  |  %.1f FPS", toString(state), texture.width(),
                        texture.height(), static_cast<double>(camera.captureFps()));
        } else {
            ImGui::Text("Camera %s", toString(state));
        }
        if (state == CameraState::Failed) {
            ImGui::TextDisabled("See the console for the reason.");
        }

        const DetectionStatus status = detectionStatus(detection.worker, state);
        drawDetectionStatus(detection, status, state);
        if (Clock::now() < detection.alertUntil) {
            ImGui::TextColored(kAlertColor, "ALERT: someone is behind you");
        } else {
            // Keeps the preview from jumping when the alert line appears.
            ImGui::TextUnformatted("");
        }

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImageSize size =
            fitPreservingAspect(static_cast<float>(texture.width()),
                                static_cast<float>(texture.height()), avail.x, avail.y);
        if (texture.valid() && size.width > 0.0f) {
            const ImVec2 cursor = ImGui::GetCursorPos();
            ImGui::SetCursorPos(ImVec2(cursor.x + (avail.x - size.width) * 0.5f,
                                       cursor.y + (avail.y - size.height) * 0.5f));
            ImGui::Image(texture.imTextureId(), ImVec2(size.width, size.height));
            // Boxes only while they describe what the camera shows now.
            if (status == DetectionStatus::Running) {
                drawDetectionBoxes(detection, ImGui::GetItemRectMin(), size);
            }
        }
    }
    ImGui::End();
}

int run(int argc, char** argv) {
    const std::optional<Options> options = parseArguments(argc, argv, std::cerr);
    if (!options) {
        return 2;
    }
    printDiagnostics(std::cout);

    // OpenCV's default (one thread per logical CPU) measured 28 ms per inference but ~5 cores
    // busy at 30 results/s; one thread is ~50 ms per inference, only just enough for the 20
    // results/s the detection thread paces itself to, for 3-4x less CPU per inference.
    cv::setNumThreads(kOpenCvThreads);
    preferSoftwareVideoTransforms();

    // Started first, so the device's start-up (well over a second to the first frame) overlaps
    // the model load and window creation instead of following them. Measured on the target
    // laptop this did not bring the first frame forward: ~1.6 s after launch either way, the
    // camera just takes ~150 ms longer when it starts alongside the rest.
    CameraCapture camera(kCameraIndex);

    // Loaded here, not on the detection thread: file I/O stays off that thread, and the warm-up
    // inference is done before it sees a frame. The default model is looked for in the working
    // directory (running from the repo root), then next to the executable.
    const std::array<std::filesystem::path, 2> modelDirs = {std::filesystem::path(),
                                                            executableDir()};
    const std::filesystem::path modelPath =
        resolveModelPath(options->model, kDefaultModel, modelDirs);
    std::unique_ptr<PersonDetector> detector = PersonDetector::load(modelPath);
    if (detector) {
        std::cout << std::format("detector: {}, input {}x{}\n", toUtf8(modelPath),
                                 detector->inputSize().width, detector->inputSize().height);
    } else {
        std::cerr << "detector: detection disabled; the preview still runs\n";
    }
    // stdout is fully buffered when redirected; the diagnostics must not wait for exit.
    std::cout.flush();

    const auto window = AppWindow::create(L"behind-you", kWindowWidth, kWindowHeight);
    if (!window) {
        return 1;
    }

    // The worker is declared after the camera so it stops before the camera it reads from; the
    // texture after the window so it is released while the D3D device still exists.
    std::unique_ptr<DetectionWorker> worker;
    if (detector) {
        worker = std::make_unique<DetectionWorker>(camera.frames(), std::move(detector));
    }
    FrameTexture texture;
    cv::Mat frame;
    std::uint64_t frameSequence = 0;
    DetectionView detection;
    detection.worker = worker.get();

    NotificationStack notifications;
    NotificationView notificationView;
    StatusWatcher statusWatcher;
    std::optional<NotificationDemo> demo;
    if (options->demoNotifications) {
        demo.emplace();
    }
    // An alert's notification was added and has not been through a frame yet.
    bool alertPopupPending = false;

    while (window->pumpMessages()) {
        // All of this before beginFrame(), which starts no frame while the window is minimized
        // or hidden unless a notification needs one: alerts and failures must still be
        // logged then, and that is when a notification matters most.
        const Clock::time_point now = Clock::now();
        if (pollDetection(detection, now, std::cerr)) {
            addAlertNotification(notifications, detection.alert, now);
            alertPopupPending = true;
        }
        const CameraState cameraState = camera.state();
        statusWatcher.update(cameraState, detectionStatus(worker.get(), cameraState), now,
                             notifications);
        if (demo) {
            demo->update(now, notifications);
        }
        notifications.expire(now);

        if (!window->beginFrame(notificationView.wantsFrame(notifications))) {
            continue;
        }
        // While the window is hidden the frame is for the notifications alone.
        if (window->visible()) {
            if (camera.copyLatest(frame, frameSequence)) {
                texture.update(window->device(), window->context(), frame);
            }
            drawCameraWindow(camera, texture, detection);
        }
        notificationView.draw(notifications, now, *window);
        window->endFrame();

        if (alertPopupPending) {
            // endFrame() has moved the notification's window into the corner and presented
            // it, all in the frame that first drew it.
            logPopupShown(std::cerr, detection.alert, window->popupsPresented());
            alertPopupPending = false;
        }
    }
    if (worker) {
        printDetectionSummary(std::cerr, worker->stats());
    }
    return 0;
}

}  // namespace

}  // namespace behind_you

int main(int argc, char** argv) {
    return behind_you::run(argc, argv);
}
