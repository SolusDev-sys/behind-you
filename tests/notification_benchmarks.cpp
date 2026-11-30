// Hidden benchmark: run with  behind-you-tests.exe "[popup]"
// Not part of ctest. How long the UI takes from an alert being raised to its notification
// being presented, in the app's loop around a real window, with the window visible and
// minimized. A fake detector raises the alerts (there are no images of people in the
// repository), so this is the UI's share alone: add it to what detection takes (the "alert:"
// console line) for the popup target. "Presented" is when the frame was handed to Windows; the
// desktop compositor shows it at its next refresh, up to ~17 ms later at 60 Hz.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <sstream>
#include <stop_token>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <opencv2/core.hpp>
#include <windows.h>

#include "app_window.hpp"
#include "camera_capture.hpp"
#include "detection_fakes.hpp"
#include "detection_view.hpp"
#include "detection_worker.hpp"
#include "event_log.hpp"
#include "frame_slot.hpp"
#include "frame_texture.hpp"
#include "main_view.hpp"
#include "notification_stack.hpp"
#include "notification_view.hpp"
#include "presence_tracker.hpp"
#include "status_notifications.hpp"

using namespace behind_you;

TEST_CASE("Time from an alert to its notification being presented", "[.][benchmark][popup]") {
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;
    constexpr std::size_t kAlerts = 30;
    const bool minimized = GENERATE(false, true);

    // The app's size (main.cpp).
    const auto window = AppWindow::create(L"behind-you benchmark", 1200, 800, 800, 520);
    REQUIRE(window);
    if (minimized) {
        ShowWindow(window->nativeHandle(), SW_SHOWMINNOACTIVE);
    }

    // Three results with two people raise an alert, three without end the episode: an alert
    // every six frames, 200 ms apart at the camera's 30 FPS.
    std::vector<int> script;
    for (std::size_t i = 0; i < kAlerts; ++i) {
        script.insert(script.end(), {2, 2, 2, 0, 0, 0});
    }
    std::atomic<int> calls{0};
    PresenceRules rules;
    rules.cooldown = 0ms;
    FrameSlot slot;
    DetectionWorker worker(slot, std::make_unique<test::ScriptedDetector>(script, calls), rules,
                           Clock::duration::zero());
    // Frames arrive on their own clock, as from the camera, so alerts fall anywhere within the
    // UI loop's wait (a vsync when visible, its 10 ms sleep when minimized).
    std::jthread camera([&](std::stop_token stop) {
        const cv::Mat source(720, 1280, CV_8UC3, cv::Scalar::all(40));
        cv::Mat back;
        auto next = Clock::now();
        while (!stop.stop_requested()) {
            source.copyTo(back);
            slot.publish(back);
            next += 33333us;
            std::this_thread::sleep_until(next);
        }
    });

    DetectionView detection;
    detection.worker = &worker;
    // Short-lived, so each notification is gone before the next alert, as it nearly always is
    // in the app: the delay then includes opening the notification's window.
    NotificationStack stack({80ms, 0ms});
    NotificationView view;
    FrameTexture texture;
    cv::Mat frame;
    std::uint64_t frameSequence = 0;
    std::ostringstream log;
    EventLog eventLog;
    MainView mainView;
    const auto start = Clock::now();

    std::vector<double> delaysMs;
    std::size_t alertsWhileHidden = 0;
    const auto deadline = Clock::now() + 30s;
    while (delaysMs.size() < kAlerts && Clock::now() < deadline && window->pumpMessages()) {
        const auto now = Clock::now();
        const bool alerted = pollDetection(detection, now, log);
        if (alerted) {
            reportAlert(detection.alert, {now, std::chrono::system_clock::now()},
                        {stack, eventLog});
        }
        stack.expire(now);
        if (!window->beginFrame(view.wantsFrame(stack))) {
            continue;
        }
        if (window->visible()) {
            // The main window's share of a frame, as in the app.
            if (mainView.previewShown() && slot.copyLatest(frame, frameSequence)) {
                texture.update(window->device(), window->context(), frame);
            }
            MainViewInputs inputs;
            inputs.cameraState = CameraState::Running;
            inputs.cameraFps = 30.0f;
            inputs.texture = &texture;
            inputs.detection = &detection;
            inputs.now = now;
            inputs.wallNow = std::chrono::system_clock::now();
            inputs.startedAt = start;
            mainView.draw(inputs, eventLog);
        }
        view.draw(stack, now, *window);
        window->endFrame();
        if (alerted) {
            delaysMs.push_back(std::chrono::duration<double, std::milli>(
                                   window->popupsPresented() - detection.alert.raisedAt)
                                   .count());
            if (!window->visible()) {
                ++alertsWhileHidden;
            }
        }
    }
    REQUIRE(delaysMs.size() == kAlerts);
    // With the screen locked Windows reports every window as hidden, and the "visible" case
    // would silently measure the minimized one.
    if (!minimized && alertsWhileHidden > 0) {
        FAIL("the window was hidden for " << alertsWhileHidden << " of " << kAlerts
                                          << " alerts: is the screen locked or off?");
    }

    std::ranges::sort(delaysMs);
    WARN((minimized ? "minimized" : "visible")
         << ": alert to notification presented, " << kAlerts << " alerts: min "
         << delaysMs.front() << " ms, median " << delaysMs[kAlerts / 2] << " ms, max "
         << delaysMs.back() << " ms");
}
