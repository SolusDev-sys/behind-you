// Milestone 4: live webcam preview with person detection and an event log in the main window,
// and a notification in the corner of the screen when someone appears behind the user.

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iostream>
#include <memory>
#include <optional>

#include <opencv2/core.hpp>

#include "app_options.hpp"
#include "app_window.hpp"
#include "camera_capture.hpp"
#include "detection_view.hpp"
#include "detection_worker.hpp"
#include "diagnostics.hpp"
#include "event_log.hpp"
#include "frame_texture.hpp"
#include "main_view.hpp"
#include "notification_stack.hpp"
#include "notification_view.hpp"
#include "path_text.hpp"
#include "person_detector.hpp"
#include "status_notifications.hpp"

namespace behind_you {

namespace {

using Clock = std::chrono::steady_clock;

constexpr int kCameraIndex = 0;
// At 100% scale. 1500x1000 at the target laptop's 125%, which fits a 1080p screen. Below the
// minimum the two panes no longer fit side by side at their minimum widths (main_layout.hpp).
constexpr int kWindowWidth = 1200;
constexpr int kWindowHeight = 800;
constexpr int kMinWindowWidth = 800;
constexpr int kMinWindowHeight = 520;

// 416x256: the fastest export, measured 28.8 ms per frame with OpenCV's 8 threads vs 59 ms for
// 640x384 and 107 ms for 640x640; with the app's 1 thread (kOpenCvThreads) it is ~50 ms, only
// just enough for the 20 results/s detection is paced to (kDetectionInterval). A 16:9 input
// wastes almost nothing on padding for the 1280x720 camera.
constexpr const char* kDefaultModel = "models/yolov8n_256x416.onnx";

constexpr int kOpenCvThreads = 1;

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

    const auto window = AppWindow::create(L"behind-you", kWindowWidth, kWindowHeight,
                                          kMinWindowWidth, kMinWindowHeight);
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
    EventLog eventLog;
    const EventSinks events{notifications, eventLog};
    StatusWatcher statusWatcher;
    std::optional<NotificationDemo> demo;
    if (options->demoNotifications) {
        demo.emplace();
    }
    // An alert's notification was added and has not been through a frame yet.
    bool alertPopupPending = false;
    MainView mainView;
    const Clock::time_point startedAt = Clock::now();

    while (window->pumpMessages()) {
        // All of this before beginFrame(), which starts no frame while the window is minimized
        // or hidden unless a notification needs one: alerts and failures must still be
        // logged then, and that is when a notification matters most.
        const Clock::time_point now = Clock::now();
        const EventTime eventTime{now, std::chrono::system_clock::now()};
        if (pollDetection(detection, now, std::cerr)) {
            reportAlert(detection.alert, eventTime, events);
            alertPopupPending = true;
        }
        const CameraState cameraState = camera.state();
        statusWatcher.update(cameraState, detectionStatus(worker.get(), cameraState), eventTime,
                             events);
        if (demo) {
            demo->update(eventTime, events);
        }
        notifications.expire(now);

        if (!window->beginFrame(notificationView.wantsFrame(notifications))) {
            continue;
        }
        // While the window is hidden the frame is for the notifications alone.
        if (window->visible()) {
            if (mainView.previewShown() && camera.copyLatest(frame, frameSequence)) {
                texture.update(window->device(), window->context(), frame);
            }
            MainViewInputs inputs;
            inputs.cameraState = cameraState;
            inputs.cameraFps = camera.captureFps();
            inputs.cameraIndex = kCameraIndex;
            inputs.texture = &texture;
            inputs.detection = &detection;
            inputs.now = now;
            inputs.wallNow = eventTime.wall;
            inputs.startedAt = startedAt;
            mainView.draw(inputs, eventLog);
        }
        notificationView.draw(notifications, now, *window);
        window->endFrame();

        if (alertPopupPending) {
            // endFrame() has moved the notification's window into the corner and presented
            // it, all in the frame that first drew it.
            const auto shown = window->popupsPresented();
            logPopupShown(std::cerr, detection.alert, shown);
            detection.lastPopupMs =
                detection.alert.sinceFirstSeenMs + popupDelayMs(detection.alert, shown);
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
