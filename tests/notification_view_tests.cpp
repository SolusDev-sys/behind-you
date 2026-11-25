#include "notification_view.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <memory>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <imgui.h>
#include <windows.h>

#include "app_window.hpp"
#include "image_layout.hpp"
#include "notification_stack.hpp"

using behind_you::AppWindow;
using behind_you::ImageRect;
using behind_you::kMaxNotifications;
using behind_you::NotificationKind;
using behind_you::notificationRect;
using behind_you::NotificationStack;
using behind_you::NotificationTimings;
using behind_you::NotificationView;
using std::chrono::milliseconds;

namespace {

using TimePoint = NotificationStack::Clock::time_point;

constexpr TimePoint kStart = TimePoint{} + std::chrono::seconds(100);
constexpr NotificationTimings kTimings{milliseconds(5000), milliseconds(300)};

// The app's loop around a NotificationView, with the time passed in: the stack decides by
// that time what is shown and how opaque, and the view puts it on the real desktop.
struct Desktop {
    std::unique_ptr<AppWindow> window = AppWindow::create(L"behind-you test", 320, 240);
    NotificationStack stack{kTimings};
    NotificationView view;

    // One iteration. False if no frame was started (nothing to draw and the window hidden).
    bool frame(TimePoint now) {
        if (!draw(now)) {
            return false;
        }
        present();
        return true;
    }

    // An iteration split where the app's loop has drawn the notifications but endFrame() has
    // not yet moved their windows or presented what they show.
    bool draw(TimePoint now) {
        stack.expire(now);
        if (!window->pumpMessages() || !window->beginFrame(view.wantsFrame(stack))) {
            return false;
        }
        view.draw(stack, now, *window);
        return true;
    }
    void present() { window->endFrame(); }

    // Two iterations: the state after a frame that changed nothing, as most of the app's are.
    void settle(TimePoint now) {
        frame(now);
        frame(now);
    }

    void add(NotificationKind kind, TimePoint now) { stack.add(kind, "Title", "Text", now); }
};

// The OS windows Dear ImGui has open besides the main one: the notifications', whether they
// show one or wait off screen.
std::vector<HWND> notificationWindows() {
    std::vector<HWND> windows;
    const ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    for (int i = 1; i < platform.Viewports.Size; ++i) {
        const ImGuiViewport* viewport = platform.Viewports[i];
        if (viewport->PlatformWindowCreated) {
            windows.push_back(static_cast<HWND>(viewport->PlatformHandleRaw));
        }
    }
    return windows;
}

RECT windowRect(HWND hwnd) {
    RECT rect{};
    REQUIRE(GetWindowRect(hwnd, &rect));
    return rect;
}

LONG_PTR exStyle(HWND hwnd) {
    return GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
}

// The opacity Windows composes the window with, 0..255. A window that is not layered is opaque.
int windowAlpha(HWND hwnd) {
    if ((exStyle(hwnd) & WS_EX_LAYERED) == 0) {
        return 255;
    }
    BYTE alpha = 0;
    DWORD flags = 0;
    REQUIRE(GetLayeredWindowAttributes(hwnd, nullptr, &alpha, &flags));
    REQUIRE((flags & LWA_ALPHA) != 0);
    return alpha;
}

bool onAnyMonitor(HWND hwnd) {
    const RECT desktop{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                       GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                       GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    const RECT rect = windowRect(hwnd);
    RECT overlap{};
    return IntersectRect(&overlap, &rect, &desktop) != FALSE;
}

// The notification windows a user can see: on a monitor and not fully transparent.
std::vector<HWND> shownWindows() {
    std::vector<HWND> shown;
    for (const HWND hwnd : notificationWindows()) {
        if (IsWindowVisible(hwnd) && onAnyMonitor(hwnd) && windowAlpha(hwnd) > 0) {
            shown.push_back(hwnd);
        }
    }
    return shown;
}

// Where the notification `indexFromCorner` places up the stack belongs, from Windows' own
// idea of the primary monitor rather than Dear ImGui's.
RECT expectedRect(std::size_t indexFromCorner) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    REQUIRE(GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &info));
    const ImageRect workArea{static_cast<float>(info.rcWork.left),
                             static_cast<float>(info.rcWork.top),
                             static_cast<float>(info.rcWork.right - info.rcWork.left),
                             static_cast<float>(info.rcWork.bottom - info.rcWork.top)};
    const ImageRect rect = notificationRect(indexFromCorner, workArea,
                                            ImGui::GetPlatformIO().Monitors[0].DpiScale);
    return RECT{static_cast<LONG>(rect.x), static_cast<LONG>(rect.y),
                static_cast<LONG>(rect.x + rect.width), static_cast<LONG>(rect.y + rect.height)};
}

bool sameRect(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

bool contains(const std::vector<HWND>& windows, HWND hwnd) {
    return std::ranges::find(windows, hwnd) != windows.end();
}

// Clicks go through to the windows of other programs, and nothing can activate it.
bool hasPopupStyles(HWND hwnd) {
    constexpr LONG_PTR kStyles = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    return (exStyle(hwnd) & kStyles) == kStyles;
}

// The notification window at `indexFromCorner`, or nullptr.
HWND windowAt(std::size_t indexFromCorner) {
    for (const HWND hwnd : notificationWindows()) {
        if (sameRect(windowRect(hwnd), expectedRect(indexFromCorner))) {
            return hwnd;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("NotificationView shows nothing and wants no frame without notifications") {
    Desktop desktop;
    REQUIRE(desktop.window);
    CHECK_FALSE(desktop.view.wantsFrame(desktop.stack));

    desktop.settle(kStart);
    CHECK(shownWindows().empty());
    CHECK_FALSE(desktop.view.wantsFrame(desktop.stack));
}

TEST_CASE("NotificationView keeps its windows open while they have nothing to show") {
    // Opening a window only when its notification comes is what made the popup slow: see
    // the measurements at NotificationView. So they are opened by the first frame and wait
    // where nobody sees them.
    Desktop desktop;
    REQUIRE(desktop.window);
    desktop.settle(kStart);

    const std::vector<HWND> windows = notificationWindows();
    REQUIRE(windows.size() == kMaxNotifications);
    for (const HWND hwnd : windows) {
        CHECK_FALSE(onAnyMonitor(hwnd));
        // Also transparent, should Windows ever move one back into view.
        CHECK(windowAlpha(hwnd) == 0);
    }

    // And they stay: the same windows, frame after frame.
    desktop.settle(kStart + milliseconds(1000));
    CHECK(notificationWindows() == windows);
}

TEST_CASE("A notification is on screen in the corner of the primary monitor in one frame") {
    // One frame, not two: the time until it is on screen counts against the popup target.
    Desktop desktop;
    REQUIRE(desktop.window);

    SECTION("in a window that was waiting") {
        desktop.settle(kStart);
        REQUIRE(notificationWindows().size() == kMaxNotifications);
    }
    SECTION("in a window opened in the same frame") {
        REQUIRE(notificationWindows().empty());
    }

    desktop.add(NotificationKind::Alert, kStart);
    CHECK(desktop.view.wantsFrame(desktop.stack));
    REQUIRE(desktop.frame(kStart));

    const std::vector<HWND> shown = shownWindows();
    REQUIRE(shown.size() == 1);
    CHECK(shown[0] != desktop.window->nativeHandle());
    CHECK(sameRect(windowRect(shown[0]), expectedRect(0)));
    CHECK(windowAlpha(shown[0]) == 255);
}

TEST_CASE("The notification windows are on top, let the mouse through and cannot be activated") {
    Desktop desktop;
    REQUIRE(desktop.window);
    desktop.add(NotificationKind::Alert, kStart);
    desktop.settle(kStart);
    REQUIRE(shownWindows().size() == 1);

    // All of them, also the ones waiting: one of those shows the next notification.
    const std::vector<HWND> windows = notificationWindows();
    REQUIRE(windows.size() == kMaxNotifications);
    for (const HWND hwnd : windows) {
        const LONG_PTR style = exStyle(hwnd);
        CHECK((style & WS_EX_TOPMOST) != 0);
        // Both are needed for clicks to reach the windows of other programs underneath.
        CHECK((style & WS_EX_LAYERED) != 0);
        CHECK((style & WS_EX_TRANSPARENT) != 0);
        CHECK((style & WS_EX_NOACTIVATE) != 0);
        // No taskbar button and no place in Alt+Tab.
        CHECK((style & WS_EX_TOOLWINDOW) != 0);
        // Not owned by the main window: an owned window is hidden when its owner is
        // minimized, which is exactly when the notification is needed.
        CHECK(GetWindow(hwnd, GW_OWNER) == nullptr);
    }
}

TEST_CASE("A notification window has its styles from the frame that opens it") {
    // Regression guard: the styles used to come one frame after the window was opened, so for
    // a frame it caught clicks meant for other programs and could be activated.
    Desktop desktop;
    REQUIRE(desktop.window);
    REQUIRE(desktop.frame(kStart));

    const std::vector<HWND> windows = notificationWindows();
    REQUIRE(windows.size() == kMaxNotifications);
    for (const HWND hwnd : windows) {
        CHECK(hasPopupStyles(hwnd));
        CHECK(windowAlpha(hwnd) == 0);
    }
}

TEST_CASE("The first notification of an app started minimized has its styles at once") {
    Desktop desktop;
    REQUIRE(desktop.window);
    const HWND main = desktop.window->nativeHandle();
    // Before any frame: no notification window exists yet.
    ShowWindow(main, SW_SHOWMINNOACTIVE);
    REQUIRE(IsIconic(main));
    REQUIRE(notificationWindows().empty());

    desktop.add(NotificationKind::Alert, kStart);
    REQUIRE(desktop.frame(kStart));

    const std::vector<HWND> shown = shownWindows();
    REQUIRE(shown.size() == 1);
    CHECK(hasPopupStyles(shown[0]));
    CHECK(sameRect(windowRect(shown[0]), expectedRect(0)));
    CHECK(windowAlpha(shown[0]) == 255);
    for (const HWND hwnd : notificationWindows()) {
        CHECK(hasPopupStyles(hwnd));
    }
}

TEST_CASE("A waiting window becomes visible only once its notification is presented") {
    // Regression guard: the opacity was raised before endFrame() moved the window into the
    // corner and presented the notification, so for a moment it showed an empty box there.
    Desktop desktop;
    REQUIRE(desktop.window);
    desktop.settle(kStart);

    desktop.add(NotificationKind::Alert, kStart);
    REQUIRE(desktop.draw(kStart));
    for (const HWND hwnd : notificationWindows()) {
        CHECK(windowAlpha(hwnd) == 0);
    }

    desktop.present();
    const std::vector<HWND> shown = shownWindows();
    REQUIRE(shown.size() == 1);
    CHECK(windowAlpha(shown[0]) == 255);
}

TEST_CASE("A window taken over by a new notification is hidden until that one is presented") {
    // Regression guard: the fourth notification gets the window of the oldest, which was fully
    // visible; it kept showing the old text, at the new place, until the present.
    Desktop desktop;
    REQUIRE(desktop.window);
    REQUIRE(kMaxNotifications == 3);
    desktop.add(NotificationKind::Info, kStart);
    desktop.add(NotificationKind::Info, kStart + milliseconds(100));
    desktop.add(NotificationKind::Info, kStart + milliseconds(200));
    const TimePoint held = kStart + milliseconds(1000);
    desktop.settle(held);
    REQUIRE(shownWindows().size() == 3);
    const HWND oldest = windowAt(0);
    REQUIRE(oldest != nullptr);
    REQUIRE(windowAlpha(oldest) == 255);

    desktop.add(NotificationKind::Alert, held);
    REQUIRE(desktop.draw(held));
    CHECK(windowAlpha(oldest) == 0);

    desktop.present();
    // The newest is at the top of the stack, fully visible.
    CHECK(windowAt(2) == oldest);
    CHECK(windowAlpha(oldest) == 255);
    CHECK(shownWindows().size() == 3);
}

TEST_CASE("Showing a notification does not take the keyboard from the window that has it") {
    Desktop desktop;
    REQUIRE(desktop.window);
    desktop.settle(kStart);
    const HWND foreground = GetForegroundWindow();
    const HWND active = GetActiveWindow();
    const HWND focus = GetFocus();

    desktop.add(NotificationKind::Alert, kStart);
    desktop.settle(kStart);
    // And while it is up, moves and fades.
    desktop.add(NotificationKind::Warning, kStart + milliseconds(1000));
    desktop.settle(kStart + milliseconds(1000));
    desktop.settle(kStart + milliseconds(5200));
    REQUIRE(shownWindows().size() == 2);
    // And when it has gone.
    desktop.settle(kStart + milliseconds(7000));
    REQUIRE(shownWindows().empty());

    CHECK(GetForegroundWindow() == foreground);
    CHECK(GetActiveWindow() == active);
    CHECK(GetFocus() == focus);
    for (const HWND hwnd : notificationWindows()) {
        CHECK(GetForegroundWindow() != hwnd);
        CHECK(GetActiveWindow() != hwnd);
    }
}

TEST_CASE("The main window never gets a notification's styles") {
    // Regression guard: the styles go to whatever window the notification's viewport has, and
    // that would be the main window if the notification were ever merged into it. A
    // click-through main window could not be used at all.
    Desktop desktop;
    REQUIRE(desktop.window);
    const HWND main = desktop.window->nativeHandle();
    desktop.settle(kStart);
    // Over the corner, where Dear ImGui would by default draw the notification inside it.
    const RECT corner = expectedRect(0);
    REQUIRE(SetWindowPos(main, nullptr, corner.left - 50, corner.top - 50, 600, 400,
                         SWP_NOZORDER | SWP_NOACTIVATE));

    desktop.add(NotificationKind::Alert, kStart);
    desktop.settle(kStart);

    const std::vector<HWND> shown = shownWindows();
    REQUIRE(shown.size() == 1);
    CHECK(shown[0] != main);
    CHECK((exStyle(main) & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE)) == 0);
}

TEST_CASE("Notifications stack upward and move down when the oldest is gone") {
    Desktop desktop;
    REQUIRE(desktop.window);
    desktop.add(NotificationKind::Info, kStart);
    desktop.settle(kStart);
    const std::vector<HWND> one = shownWindows();
    REQUIRE(one.size() == 1);
    const HWND oldest = one[0];

    desktop.add(NotificationKind::Alert, kStart + milliseconds(1000));
    desktop.settle(kStart + milliseconds(1000));
    const std::vector<HWND> two = shownWindows();
    REQUIRE(two.size() == 2);
    REQUIRE(contains(two, oldest));
    const HWND newer = two[0] == oldest ? two[1] : two[0];
    CHECK(sameRect(windowRect(oldest), expectedRect(0)));
    CHECK(sameRect(windowRect(newer), expectedRect(1)));

    // The oldest is over at 5.3 s; the newer one takes its place, in the window it had.
    desktop.settle(kStart + milliseconds(5300));
    const std::vector<HWND> left = shownWindows();
    REQUIRE(left.size() == 1);
    CHECK(left[0] == newer);
    CHECK(sameRect(windowRect(newer), expectedRect(0)));
}

TEST_CASE("A notification's window fades out with it") {
    Desktop desktop;
    REQUIRE(desktop.window);
    desktop.add(NotificationKind::Alert, kStart);
    desktop.settle(kStart);
    const std::vector<HWND> shown = shownWindows();
    REQUIRE(shown.size() == 1);

    CHECK(windowAlpha(shown[0]) == 255);
    desktop.frame(kStart + milliseconds(5000));
    CHECK(windowAlpha(shown[0]) == 255);
    // 60 and 240 ms into the 300 ms fade: 80% and 20% of 255.
    desktop.frame(kStart + milliseconds(5060));
    CHECK(windowAlpha(shown[0]) == 204);
    desktop.frame(kStart + milliseconds(5240));
    CHECK(windowAlpha(shown[0]) == 51);
}

TEST_CASE("A window taken over by a new notification starts fully opaque") {
    // Regression guard: the fourth notification drops the oldest and gets its window, which
    // was fading; the opacity must not be carried over.
    Desktop desktop;
    REQUIRE(desktop.window);
    REQUIRE(kMaxNotifications == 3);
    desktop.add(NotificationKind::Info, kStart);
    desktop.add(NotificationKind::Info, kStart + milliseconds(100));
    desktop.add(NotificationKind::Info, kStart + milliseconds(200));
    // All three are fading by now: 250, 150 and 50 ms into it.
    const TimePoint fading = kStart + milliseconds(5250);
    desktop.settle(fading);
    REQUIRE(shownWindows().size() == 3);
    for (const HWND hwnd : shownWindows()) {
        REQUIRE(windowAlpha(hwnd) < 255);
    }

    desktop.add(NotificationKind::Alert, fading);
    desktop.settle(fading);

    // Never more windows than notifications that can be up.
    CHECK(notificationWindows().size() == kMaxNotifications);
    const std::vector<HWND> shown = shownWindows();
    REQUIRE(shown.size() == 3);
    int opaque = 0;
    for (const HWND hwnd : shown) {
        opaque += windowAlpha(hwnd) == 255 ? 1 : 0;
    }
    // The new one alone; the two that stayed are still fading.
    CHECK(opaque == 1);
}

TEST_CASE("A notification's window leaves the screen once it is gone, and frames stop") {
    Desktop desktop;
    REQUIRE(desktop.window);
    desktop.add(NotificationKind::Alert, kStart);
    desktop.settle(kStart);
    const std::vector<HWND> shown = shownWindows();
    REQUIRE(shown.size() == 1);

    const TimePoint over = kStart + milliseconds(5300);
    desktop.stack.expire(over);
    REQUIRE(desktop.stack.empty());
    // One more frame is wanted, to move the window away.
    CHECK(desktop.view.wantsFrame(desktop.stack));
    REQUIRE(desktop.frame(over));

    CHECK(shownWindows().empty());
    CHECK_FALSE(onAnyMonitor(shown[0]));
    CHECK(windowAlpha(shown[0]) == 0);
    CHECK_FALSE(desktop.view.wantsFrame(desktop.stack));
}

TEST_CASE("Notifications appear and go while the main window is minimized") {
    Desktop desktop;
    REQUIRE(desktop.window);
    const HWND main = desktop.window->nativeHandle();
    REQUIRE(desktop.frame(kStart));
    ShowWindow(main, SW_SHOWMINNOACTIVE);
    REQUIRE(IsIconic(main));
    // Nothing is drawn without a notification.
    REQUIRE_FALSE(desktop.frame(kStart));
    REQUIRE_FALSE(desktop.window->visible());

    desktop.add(NotificationKind::Alert, kStart);
    REQUIRE(desktop.frame(kStart));
    const std::vector<HWND> shown = shownWindows();
    REQUIRE(shown.size() == 1);
    CHECK(sameRect(windowRect(shown[0]), expectedRect(0)));
    CHECK(IsIconic(main));

    const TimePoint over = kStart + milliseconds(5300);
    REQUIRE(desktop.frame(over));
    CHECK(shownWindows().empty());
    // Back to drawing nothing at all.
    CHECK_FALSE(desktop.frame(over));
}
