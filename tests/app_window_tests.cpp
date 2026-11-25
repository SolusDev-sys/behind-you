#include "app_window.hpp"

#include <memory>

#include <catch2/catch_test_macros.hpp>
#include <imgui.h>
#include <windows.h>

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

    RECT actual{};
    REQUIRE(GetWindowRect(hwnd, &actual));
    CHECK(actual.left == suggested.left);
    CHECK(actual.top == suggested.top);
    CHECK(actual.right == suggested.right);
    CHECK(actual.bottom == suggested.bottom);
}
