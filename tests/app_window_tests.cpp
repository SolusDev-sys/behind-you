#include "app_window.hpp"

#include <cmath>
#include <memory>

#include <catch2/catch_test_macros.hpp>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <windows.h>

#include "ui_theme.hpp"

using behind_you::AppWindow;

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 240;

std::unique_ptr<AppWindow> createTestWindow() {
    return AppWindow::create(L"behind-you test", kWidth, kHeight);
}

}  // namespace

TEST_CASE("AppWindow owns a D3D11 device and an ImGui context for its lifetime") {
    auto window = createTestWindow();
    REQUIRE(window);
    CHECK(window->device() != nullptr);
    CHECK(window->context() != nullptr);
    CHECK(IsWindow(window->nativeHandle()));
    CHECK(ImGui::GetCurrentContext() != nullptr);

    window.reset();
    CHECK(ImGui::GetCurrentContext() == nullptr);
}

TEST_CASE("AppWindow renders a frame") {
    const auto window = createTestWindow();
    REQUIRE(window);
    REQUIRE(window->pumpMessages());
    REQUIRE(window->beginFrame());
    window->endFrame();
}

TEST_CASE("AppWindow keeps rendering after the window is resized") {
    const auto window = createTestWindow();
    REQUIRE(window);
    REQUIRE(SetWindowPos(window->nativeHandle(), nullptr, 0, 0, 2 * kWidth, 2 * kHeight,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE));

    REQUIRE(window->pumpMessages());
    REQUIRE(window->beginFrame());
    RECT client{};
    REQUIRE(GetClientRect(window->nativeHandle(), &client));
    CHECK(ImGui::GetIO().DisplaySize.x == static_cast<float>(client.right));
    CHECK(ImGui::GetIO().DisplaySize.y == static_cast<float>(client.bottom));
    window->endFrame();

    REQUIRE(window->pumpMessages());
    REQUIRE(window->beginFrame());
    window->endFrame();
}

TEST_CASE("AppWindow draws nothing while minimized, unless popups are pending") {
    const auto window = createTestWindow();
    REQUIRE(window);
    REQUIRE(window->pumpMessages());
    REQUIRE(window->beginFrame());
    CHECK(window->visible());
    window->endFrame();

    // Regression: only DXGI was asked, and it kept accepting frames for a minimized window
    // (180 of them in 3 s when measured), so the preview was drawn in full while minimized.
    ShowWindow(window->nativeHandle(), SW_SHOWMINNOACTIVE);
    REQUIRE(window->pumpMessages());
    CHECK_FALSE(window->beginFrame());
    CHECK_FALSE(window->visible());

    // This is the case notifications exist for: with popups pending the frame goes ahead,
    // without the window itself counting as visible.
    REQUIRE(window->beginFrame(true));
    CHECK_FALSE(window->visible());
    window->endFrame();
    CHECK_FALSE(window->beginFrame());

    ShowWindow(window->nativeHandle(), SW_SHOWNOACTIVATE);
    REQUIRE(window->pumpMessages());
    REQUIRE(window->beginFrame());
    CHECK(window->visible());
    window->endFrame();
}

TEST_CASE("AppWindow cannot be resized below its minimum size, scaled to its DPI") {
    constexpr int kMinWidth = 300;
    constexpr int kMinHeight = 200;
    const auto window =
        AppWindow::create(L"behind-you test", 2 * kWidth, 2 * kHeight, kMinWidth, kMinHeight);
    REQUIRE(window);
    const HWND hwnd = window->nativeHandle();
    const float scale = ImGui_ImplWin32_GetDpiScaleForHwnd(hwnd);

    REQUIRE(SetWindowPos(hwnd, nullptr, 0, 0, 50, 50, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE));
    RECT rect{};
    REQUIRE(GetWindowRect(hwnd, &rect));
    CHECK(rect.right - rect.left == std::lround(kMinWidth * scale));
    CHECK(rect.bottom - rect.top == std::lround(kMinHeight * scale));
}

TEST_CASE("AppWindow opens centred in its monitor's work area, and no larger") {
    // Regression: CW_USEDEFAULT cascaded the window, and the main window's bottom ended up
    // below the screen.
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    RECT rect{};
    {
        const auto huge = AppWindow::create(L"behind-you test", 100000, 100000);
        REQUIRE(huge);
        const HWND hwnd = huge->nativeHandle();
        REQUIRE(GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor));
        REQUIRE(GetWindowRect(hwnd, &rect));
        CHECK(rect.left >= monitor.rcWork.left);
        CHECK(rect.top >= monitor.rcWork.top);
        CHECK(rect.right <= monitor.rcWork.right);
        CHECK(rect.bottom <= monitor.rcWork.bottom);
    }

    // Only one AppWindow may exist at a time.
    const auto small = createTestWindow();
    REQUIRE(small);
    REQUIRE(GetWindowRect(small->nativeHandle(), &rect));
    const LONG workCentreX = (monitor.rcWork.left + monitor.rcWork.right) / 2;
    const LONG workCentreY = (monitor.rcWork.top + monitor.rcWork.bottom) / 2;
    CHECK(std::abs((rect.left + rect.right) / 2 - workCentreX) <= 1);
    CHECK(std::abs((rect.top + rect.bottom) / 2 - workCentreY) <= 1);
}

TEST_CASE("AppWindow without a minimum size can be made small") {
    const auto window = createTestWindow();
    REQUIRE(window);
    const HWND hwnd = window->nativeHandle();
    REQUIRE(
        SetWindowPos(hwnd, nullptr, 0, 0, 200, 150, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE));
    RECT rect{};
    REQUIRE(GetWindowRect(hwnd, &rect));
    CHECK(rect.right - rect.left == 200);
    CHECK(rect.bottom - rect.top == 150);
}

TEST_CASE("AppWindow does not make its own window a popup") {
    // A click-through main window could not be used at all.
    const auto window = createTestWindow();
    REQUIRE(window);
    const HWND main = window->nativeHandle();
    const LONG_PTR before = GetWindowLongPtrW(main, GWL_EXSTYLE);

    REQUIRE(window->pumpMessages());
    REQUIRE(window->beginFrame());
    window->setPopup(ImGui::GetMainViewport()->ID, 1.0f, true);
    window->endFrame();

    CHECK(GetWindowLongPtrW(main, GWL_EXSTYLE) == before);
}

TEST_CASE("Closing the window ends the message loop and releases the handle") {
    const auto window = createTestWindow();
    REQUIRE(window);
    const HWND hwnd = window->nativeHandle();

    // DefWindowProc answers WM_CLOSE with DestroyWindow, as when the user clicks the X.
    REQUIRE(PostMessageW(hwnd, WM_CLOSE, 0, 0));

    CHECK_FALSE(window->pumpMessages());
    CHECK(window->nativeHandle() == nullptr);
    CHECK_FALSE(IsWindow(hwnd));
}

TEST_CASE("Destroying an AppWindow does not end the next window's message loop") {
    // Regression: the destructor's DestroyWindow ran WM_DESTROY, which posted WM_QUIT to the
    // thread, so the next window on the same thread quit on its first pumpMessages().
    REQUIRE(createTestWindow());

    const auto second = createTestWindow();
    REQUIRE(second);
    CHECK(second->pumpMessages());
    CHECK(IsWindow(second->nativeHandle()));
}

TEST_CASE("AppWindow rescales the UI when the window moves to a monitor with another DPI") {
    // Regression: the scale was read once from the primary monitor and WM_DPICHANGED was not
    // handled, so on a mixed-DPI setup the UI kept the wrong size.
    const auto window = createTestWindow();
    REQUIRE(window);
    const HWND hwnd = window->nativeHandle();

    constexpr UINT kDpi = 192;  // 200%
    constexpr float kScale = 2.0f;
    ImGuiStyle expected;
    behind_you::applyTheme(expected);
    expected.ScaleAllSizes(kScale);

    RECT suggested{100, 100, 100 + 2 * kWidth, 100 + 2 * kHeight};
    // Sent twice: the second must not compound the first (ScaleAllSizes multiplies).
    for (int i = 0; i < 2; ++i) {
        SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(kDpi, kDpi),
                     reinterpret_cast<LPARAM>(&suggested));
        REQUIRE(window->pumpMessages());
        REQUIRE(window->beginFrame());
        window->endFrame();
    }

    const ImGuiStyle& style = ImGui::GetStyle();
    CHECK(style.FontScaleDpi == kScale);
    CHECK(style.WindowPadding.x == expected.WindowPadding.x);
    CHECK(style.ItemSpacing.y == expected.ItemSpacing.y);
    // The theme survives the rebuilt style: its sizes (scaled once) and its colours.
    CHECK(style.FramePadding.x == expected.FramePadding.x);
    const ImVec4& header = style.Colors[ImGuiCol_Header];
    const ImVec4& themed = expected.Colors[ImGuiCol_Header];
    CHECK(header.x == themed.x);
    CHECK(header.y == themed.y);
    CHECK(header.z == themed.z);

    RECT actual{};
    REQUIRE(GetWindowRect(hwnd, &actual));
    CHECK(actual.left == suggested.left);
    CHECK(actual.top == suggested.top);
    CHECK(actual.right == suggested.right);
    CHECK(actual.bottom == suggested.bottom);
}
