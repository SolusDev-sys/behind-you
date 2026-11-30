#include "main_view.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <imgui.h>
#include <imgui_internal.h>
#include <opencv2/core.hpp>

#include "app_window.hpp"
#include "camera_capture.hpp"
#include "detection_fakes.hpp"
#include "detection_view.hpp"
#include "detection_worker.hpp"
#include "event_log.hpp"
#include "frame_slot.hpp"
#include "frame_texture.hpp"
#include "notification_stack.hpp"

using behind_you::AppWindow;
using behind_you::CameraState;
using behind_you::DetectionView;
using behind_you::DetectionWorker;
using behind_you::EventLog;
using behind_you::FrameSlot;
using behind_you::FrameTexture;
using behind_you::kEventLogCapacity;
using behind_you::MainView;
using behind_you::MainViewInputs;
using behind_you::NotificationKind;
using behind_you::pollDetection;
using behind_you::test::eventually;
using behind_you::test::publishAndWait;
using behind_you::test::ScriptedDetector;

namespace {

using SteadyClock = std::chrono::steady_clock;

const SteadyClock::time_point kNow = SteadyClock::time_point{} + std::chrono::hours(2);

// The app's loop around a MainView, in a real window.
struct App {
    std::unique_ptr<AppWindow> window = AppWindow::create(L"behind-you test", 1000, 700);
    MainView view;
    EventLog log;
    MainViewInputs inputs = startInputs();

    static MainViewInputs startInputs() {
        MainViewInputs in;
        in.now = kNow;
        in.wallNow = std::chrono::system_clock::now();
        in.startedAt = kNow - std::chrono::minutes(5);
        return in;
    }

    // One iteration; false if no frame was started.
    bool frame() {
        if (!window->pumpMessages() || !window->beginFrame()) {
            return false;
        }
        view.draw(inputs, log);
        window->endFrame();
        return true;
    }
};

// Dear ImGui's viewports: only the main window's while nothing has an OS window of its own.
int viewportCount() {
    return ImGui::GetPlatformIO().Viewports.Size;
}

}  // namespace

TEST_CASE("MainView draws everything in the main window, also before the first picture") {
    App app;
    REQUIRE(app.window);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(app.frame());
    }
    CHECK(viewportCount() == 1);
    CHECK(app.view.previewShown());
    CHECK_FALSE(app.view.statisticsShown());
}

TEST_CASE("MainView draws the preview with detection boxes and the alert, and Statistics") {
    App app;
    REQUIRE(app.window);
    FrameTexture texture;
    REQUIRE(texture.update(app.window->device(), app.window->context(),
                           cv::Mat(720, 1280, CV_8UC3, cv::Scalar::all(60))));

    // Detection running, with a result of two people that has raised an alert.
    FrameSlot slot;
    std::atomic<int> calls{0};
    DetectionWorker worker(slot, std::make_unique<ScriptedDetector>(std::vector<int>{2, 2, 2},
                                                                    calls));
    DetectionView detection;
    detection.worker = &worker;
    for (int i = 0; i < 3; ++i) {
        REQUIRE(publishAndWait(slot, calls));
    }
    std::ostringstream console;
    REQUIRE(eventually([&] {
        pollDetection(detection, kNow, console);
        return detection.alertCount == 1 && detection.result.frameSequence == 3;
    }));
    detection.lastPopupMs = 180.0f;

    app.inputs.cameraState = CameraState::Running;
    app.inputs.cameraFps = 30.0f;
    app.inputs.texture = &texture;
    app.inputs.detection = &detection;
    app.log.add(NotificationKind::Alert, "Someone is behind you (2 people)",
                app.inputs.wallNow);
    app.view.showStatistics(true);
    for (int i = 0; i < 3; ++i) {
        REQUIRE(app.frame());
    }
    CHECK(viewportCount() == 1);
    CHECK(app.view.statisticsShown());
}

TEST_CASE("MainView draws a log with more rows than it keeps") {
    App app;
    REQUIRE(app.window);
    for (std::size_t i = 0; i < kEventLogCapacity + 100; ++i) {
        const NotificationKind kind =
            i % 3 == 0 ? NotificationKind::Warning : NotificationKind::Info;
        app.log.add(kind, std::to_string(i), app.inputs.wallNow);
    }
    for (int i = 0; i < 3; ++i) {
        REQUIRE(app.frame());
    }
    // A row added while it is drawn, as in the app.
    app.log.add(NotificationKind::Alert, "Someone is behind you (2 people)", app.inputs.wallNow);
    REQUIRE(app.frame());
    CHECK(app.log.size() == kEventLogCapacity);
}

TEST_CASE("The Statistics window stays inside the main window") {
    App app;
    REQUIRE(app.window);
    app.view.showStatistics(true);
    REQUIRE(app.frame());
    REQUIRE(app.frame());
    ImGuiWindow* const statistics = ImGui::FindWindowByName("Statistics");
    REQUIRE(statistics != nullptr);
    CHECK(statistics->Active);

    // Dragged far past the main window's top-left corner.
    REQUIRE(app.window->pumpMessages());
    REQUIRE(app.window->beginFrame());
    ImGui::SetWindowPos("Statistics", ImVec2(-5000.0f, -5000.0f));
    app.view.draw(app.inputs, app.log);
    app.window->endFrame();
    REQUIRE(app.frame());

    const ImGuiViewport* const main = ImGui::GetMainViewport();
    CHECK(statistics->ViewportId == main->ID);
    CHECK(statistics->Pos.x >= main->WorkPos.x);
    CHECK(statistics->Pos.y >= main->WorkPos.y);
    CHECK(statistics->Pos.x + statistics->Size.x <= main->WorkPos.x + main->WorkSize.x);
    CHECK(statistics->Pos.y + statistics->Size.y <= main->WorkPos.y + main->WorkSize.y);
    CHECK(viewportCount() == 1);

    app.view.showStatistics(false);
    REQUIRE(app.frame());
    CHECK_FALSE(statistics->Active);
}
