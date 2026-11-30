#include "app_window.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <iostream>
#include <iterator>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <d3d11.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <windows.h>
#include <wrl/client.h>

#include "resource.h"
#include "ui_theme.hpp"

// imgui_impl_win32.h hides this declaration unless <windows.h> came first; declare it here.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam,
                                                             LPARAM lParam);

namespace behind_you {

namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kWindowClassName[] = L"behind-you-window";
constexpr auto kOccludedSleep = std::chrono::milliseconds(10);

// What Dear ImGui's viewport flags do not give a popup's window:
// - WS_EX_TRANSPARENT (which needs WS_EX_LAYERED) lets the mouse through to the windows of
//   other programs; ImGui's NoInputs only does so for windows of this thread.
// - WS_EX_NOACTIVATE keeps the window from being activated by anything at all, not only by
//   the click and the first show that the viewport flags cover.
// Being layered also gives the window an opacity.
constexpr LONG_PTR kPopupStyles = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;

static_assert(std::is_same_v<ImGuiID, unsigned int>, "AppWindow::setPopup takes an ImGuiID");

// The size of the system's icons of that kind, so Windows picks that image from the .ico rather
// than scaling another.
HICON loadAppIcon(HINSTANCE instance, int widthMetric, int heightMetric) {
    return static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                         GetSystemMetrics(widthMetric),
                                         GetSystemMetrics(heightMetric), LR_SHARED));
}

class WindowClass {
public:
    WindowClass(HINSTANCE instance, WNDPROC proc) : instance_(instance) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_CLASSDC;
        wc.lpfnWndProc = proc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        // Null where the executable has no icon (the tests): Windows' default icon then.
        // LR_SHARED: Windows frees them.
        wc.hIcon = loadAppIcon(instance, SM_CXICON, SM_CYICON);
        wc.hIconSm = loadAppIcon(instance, SM_CXSMICON, SM_CYSMICON);
        wc.lpszClassName = kWindowClassName;
        atom_ = RegisterClassExW(&wc);
    }
    ~WindowClass() {
        if (atom_ != 0) {
            UnregisterClassW(kWindowClassName, instance_);
        }
    }
    WindowClass(const WindowClass&) = delete;
    WindowClass& operator=(const WindowClass&) = delete;

    bool valid() const { return atom_ != 0; }

private:
    HINSTANCE instance_;
    ATOM atom_ = 0;
};

struct HwndDeleter {
    void operator()(HWND hwnd) const {
        // The Impl the window points at is being torn down; stop the window procedure using it.
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
    }
};
using UniqueHwnd = std::unique_ptr<std::remove_pointer_t<HWND>, HwndDeleter>;

// Shuts down whatever parts of Dear ImGui were brought up, in reverse order.
class ImGuiSession {
public:
    ImGuiSession() = default;
    ~ImGuiSession() {
        if (dx11_) {
            ImGui_ImplDX11_Shutdown();
        }
        if (win32_) {
            ImGui_ImplWin32_Shutdown();
        }
        if (context_) {
            ImGui::DestroyContext();
        }
    }
    ImGuiSession(const ImGuiSession&) = delete;
    ImGuiSession& operator=(const ImGuiSession&) = delete;

    bool init(HWND hwnd, ID3D11Device* device, ID3D11DeviceContext* context, float dpiScale) {
        IMGUI_CHECKVERSION();
        context_ = ImGui::CreateContext() != nullptr;
        if (!context_) {
            return false;
        }
        ImGuiIO& io = ImGui::GetIO();
        // Window layout is not worth persisting yet, and this keeps imgui.ini out of the cwd.
        io.IniFilename = nullptr;
        // An ImGui window outside the main window becomes an OS window of its own: that is
        // what puts a notification in the corner of the screen. Set before the backends are
        // initialised, which is when they set up their side of it.
        io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

        applyDpiScale(dpiScale);

        win32_ = ImGui_ImplWin32_Init(hwnd);
        dx11_ = win32_ && ImGui_ImplDX11_Init(device, context);
        return dx11_;
    }

    // Must be called outside NewFrame()/Render().
    static void applyDpiScale(float dpiScale) {
        // Rebuilt from defaults because ScaleAllSizes multiplies: rescaling the current style
        // would compound with every DPI change. The theme goes on before the scaling, as its
        // sizes are at 100%.
        ImGuiStyle style;
        applyTheme(style);
        style.ScaleAllSizes(dpiScale);
        style.FontScaleDpi = dpiScale;
        ImGui::GetStyle() = style;
    }

private:
    bool context_ = false;
    bool win32_ = false;
    bool dx11_ = false;
};

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

}  // namespace

// Members are destroyed bottom-up: ImGui first (it holds D3D objects), then D3D, then the window.
struct AppWindow::Impl {
    WindowClass windowClass;
    UniqueHwnd hwnd;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swapChain;
    ComPtr<ID3D11RenderTargetView> renderTarget;
    ImGuiSession imgui;

    // Set by WM_SIZE, applied at the start of the next frame (UI thread only).
    UINT pendingWidth = 0;
    UINT pendingHeight = 0;
    // Set by WM_DPICHANGED, applied at the start of the next frame; 0 when nothing is pending.
    float pendingDpiScale = 0.0f;
    // The least size the window can be resized to, at 100% scale; 0 for no limit.
    int minWidth = 0;
    int minHeight = 0;
    // DXGI's word on the last present: covered, or the screen is locked.
    bool occluded = false;
    // Decided by beginFrame() for the frame it starts: occluded or minimized, so nothing of
    // this window is drawn or presented.
    bool hidden = false;
    // When the last endFrame() had presented the windows outside this one.
    std::chrono::steady_clock::time_point popupsPresented{};

    // A viewport setPopup() was called for. Kept for as long as the app runs: a popup's OS
    // window may be closed and opened again, and must then be made a popup again.
    struct Popup {
        ImGuiID id = 0;
        // The opacity its OS window has, 0..255; -1 while it has none from here (no OS window
        // yet, or one this has not made a popup).
        int applied = -1;
        // The opacity it gets once what it shows in this frame has been presented.
        int target = 0;
    };
    // Grows only when a viewport is first made a popup, so not per frame (UI thread only).
    std::vector<Popup> popups;

    // Dear ImGui's backend functions that the popup hooks call through to.
    void (*backendCreateWindow)(ImGuiViewport*) = nullptr;
    void (*backendSwapBuffers)(ImGuiViewport*, void*) = nullptr;

    explicit Impl(HINSTANCE instance) : windowClass(instance, windowProc) {}

    Popup* findPopup(ImGuiID id) {
        const auto found = std::ranges::find(popups, id, &Popup::id);
        return found != popups.end() ? &*found : nullptr;
    }

    bool createRenderTarget() {
        ComPtr<ID3D11Texture2D> backBuffer;
        if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer))) ||
            FAILED(device->CreateRenderTargetView(backBuffer.Get(), nullptr, &renderTarget))) {
            std::cerr << "window: failed to create the render target view\n";
            return false;
        }
        return true;
    }
};

namespace {

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // Messages arrive during CreateWindow, before the ImGui context exists.
    if (ImGui::GetCurrentContext() != nullptr &&
        ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam)) {
        return TRUE;
    }

    if (msg == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* impl = reinterpret_cast<AppWindow::Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_SIZE:
        if (impl != nullptr && wParam != SIZE_MINIMIZED) {
            impl->pendingWidth = LOWORD(lParam);
            impl->pendingHeight = HIWORD(lParam);
        }
        return 0;
    case WM_DPICHANGED:
        if (impl != nullptr) {
            impl->pendingDpiScale =
                static_cast<float>(HIWORD(wParam)) / static_cast<float>(USER_DEFAULT_SCREEN_DPI);
            // Windows' suggested rect keeps the window under the cursor while it is dragged
            // across the monitor boundary.
            const auto* rect = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(hwnd, nullptr, rect->left, rect->top, rect->right - rect->left,
                         rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    case WM_GETMINMAXINFO:
        // Also sent before WM_NCCREATE, while impl is still null: no limit then.
        if (impl != nullptr && (impl->minWidth > 0 || impl->minHeight > 0)) {
            const float scale = ImGui_ImplWin32_GetDpiScaleForHwnd(hwnd);
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            info->ptMinTrackSize.x = std::max(
                info->ptMinTrackSize.x,
                static_cast<LONG>(std::lround(static_cast<float>(impl->minWidth) * scale)));
            info->ptMinTrackSize.y = std::max(
                info->ptMinTrackSize.y,
                static_cast<LONG>(std::lround(static_cast<float>(impl->minHeight) * scale)));
            return 0;
        }
        break;
    case WM_SYSCOMMAND:
        // Alt would otherwise open the (nonexistent) window menu and swallow the next key.
        if ((wParam & 0xfff0) == SC_KEYMENU) {
            return 0;
        }
        break;
    case WM_DESTROY:
        // impl is null when ~AppWindow destroys the window; quitting then would leave a WM_QUIT
        // queued that ends the next window's loop on this thread. Otherwise the user closed it,
        // so the handle is already dead and must not be destroyed again.
        if (impl != nullptr) {
            static_cast<void>(impl->hwnd.release());
            PostQuitMessage(0);
        }
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

AppWindow::Impl& implOfContext() {
    return *static_cast<AppWindow::Impl*>(ImGui::GetIO().UserData);
}

HWND popupHandle(const ImGuiViewport& viewport) {
    return viewport.PlatformWindowCreated ? static_cast<HWND>(viewport.PlatformHandleRaw)
                                          : nullptr;
}

void applyAlpha(HWND hwnd, AppWindow::Impl::Popup& popup, int alpha) {
    SetLayeredWindowAttributes(hwnd, 0, static_cast<BYTE>(alpha), LWA_ALPHA);
    popup.applied = alpha;
}

// Fully transparent until its content is presented: a window that just became layered has no
// opacity yet.
void makePopup(HWND hwnd, AppWindow::Impl::Popup& popup) {
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | kPopupStyles);
    applyAlpha(hwnd, popup, 0);
}

// Platform_CreateWindow: a popup's window gets its styles before Dear ImGui first shows it,
// so not even its first frame catches a click or can be activated. The backend's own
// UpdateWindow leaves them alone: it only rewrites the styles when the viewport's flags change.
void createWindowHook(ImGuiViewport* viewport) {
    AppWindow::Impl& impl = implOfContext();
    impl.backendCreateWindow(viewport);
    AppWindow::Impl::Popup* const popup = impl.findPopup(viewport->ID);
    const HWND hwnd = static_cast<HWND>(viewport->PlatformHandleRaw);
    if (popup != nullptr && hwnd != nullptr) {
        makePopup(hwnd, *popup);
    }
}

// Renderer_SwapBuffers: a popup's opacity is raised right after its window has presented what
// it shows in this frame, and not before, so it never shows the old content more opaquely.
void swapBuffersHook(ImGuiViewport* viewport, void* renderArg) {
    AppWindow::Impl& impl = implOfContext();
    impl.backendSwapBuffers(viewport, renderArg);
    AppWindow::Impl::Popup* const popup = impl.findPopup(viewport->ID);
    const HWND hwnd = popupHandle(*viewport);
    if (popup != nullptr && hwnd != nullptr && popup->applied >= 0 &&
        popup->target > popup->applied) {
        applyAlpha(hwnd, *popup, popup->target);
    }
}

// Sizes the window and centres it in the work area of its monitor, no larger than that area.
// CW_USEDEFAULT moves each new window down and right of the last, which on a 1080p screen at
// 125% put the bottom ~170 px of the 1500x1000 main window under the taskbar.
void placeInWorkArea(HWND hwnd, int width, int height) {
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor) == FALSE) {
        SetWindowPos(hwnd, nullptr, 0, 0, width, height,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    const RECT& work = monitor.rcWork;
    const int fitWidth = std::min(width, static_cast<int>(work.right - work.left));
    const int fitHeight = std::min(height, static_cast<int>(work.bottom - work.top));
    SetWindowPos(hwnd, nullptr, work.left + (work.right - work.left - fitWidth) / 2,
                 work.top + (work.bottom - work.top - fitHeight) / 2, fitWidth, fitHeight,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

void installPopupHooks(AppWindow::Impl& impl) {
    ImGui::GetIO().UserData = &impl;
    ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    impl.backendCreateWindow = platform.Platform_CreateWindow;
    impl.backendSwapBuffers = platform.Renderer_SwapBuffers;
    platform.Platform_CreateWindow = createWindowHook;
    platform.Renderer_SwapBuffers = swapBuffersHook;
}

}  // namespace

std::unique_ptr<AppWindow> AppWindow::create(const wchar_t* title, int width, int height,
                                             int minWidth, int minHeight) {
    // Per-monitor aware, so Windows sends WM_DPICHANGED instead of bitmap-stretching the window.
    ImGui_ImplWin32_EnableDpiAwareness();

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    auto impl = std::make_unique<Impl>(instance);
    impl->minWidth = minWidth;
    impl->minHeight = minHeight;
    if (!impl->windowClass.valid()) {
        std::cerr << std::format("window: RegisterClassExW failed (error {})\n", GetLastError());
        return nullptr;
    }

    impl->hwnd.reset(CreateWindowExW(0, kWindowClassName, title, WS_OVERLAPPEDWINDOW,
                                     CW_USEDEFAULT, CW_USEDEFAULT, width, height, nullptr,
                                     nullptr, instance, impl.get()));
    if (!impl->hwnd) {
        std::cerr << std::format("window: CreateWindowExW failed (error {})\n", GetLastError());
        return nullptr;
    }

    // Only now is the monitor known: CW_USEDEFAULT may have placed the window on any of them.
    const float dpiScale = ImGui_ImplWin32_GetDpiScaleForHwnd(impl->hwnd.get());
    placeInWorkArea(impl->hwnd.get(), static_cast<int>(static_cast<float>(width) * dpiScale),
                    static_cast<int>(static_cast<float>(height) * dpiScale));

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = impl->hwnd.get();
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL level{};
    // WARP keeps the app usable (slowly) when the GPU driver is broken or missing.
    HRESULT hr = E_FAIL;
    for (const D3D_DRIVER_TYPE driver : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        hr = D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, 0, levels,
                                           static_cast<UINT>(std::size(levels)),
                                           D3D11_SDK_VERSION, &sd, &impl->swapChain,
                                           &impl->device, &level, &impl->context);
        if (SUCCEEDED(hr)) {
            break;
        }
    }
    if (FAILED(hr)) {
        std::cerr << std::format("window: D3D11CreateDeviceAndSwapChain failed (0x{:08x})\n",
                                 static_cast<unsigned long>(hr));
        return nullptr;
    }
    if (!impl->createRenderTarget()) {
        return nullptr;
    }

    if (!impl->imgui.init(impl->hwnd.get(), impl->device.Get(), impl->context.Get(),
                          dpiScale)) {
        std::cerr << "window: Dear ImGui backend initialisation failed\n";
        return nullptr;
    }
    // Into the backends just set up, before any window outside this one can be opened.
    installPopupHooks(*impl);

    ShowWindow(impl->hwnd.get(), SW_SHOWDEFAULT);
    UpdateWindow(impl->hwnd.get());
    return std::make_unique<AppWindow>(PrivateKey{}, std::move(impl));
}

AppWindow::AppWindow(PrivateKey, std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

AppWindow::~AppWindow() = default;

bool AppWindow::pumpMessages() {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (msg.message == WM_QUIT) {
            return false;
        }
    }
    return true;
}

bool AppWindow::beginFrame(bool popupsPending) {
    Impl& impl = *impl_;
    if (impl.occluded &&
        impl.swapChain->Present(0, DXGI_PRESENT_TEST) != DXGI_STATUS_OCCLUDED) {
        impl.occluded = false;
    }
    // Minimized is asked of the window itself. DXGI did not report a minimized window as
    // occluded in 3 s of presenting to it (180 frames, measured on the target laptop), so
    // going by DXGI alone every frame was still drawn in full while minimized.
    impl.hidden = impl.occluded || (impl.hwnd && IsIconic(impl.hwnd.get()) != FALSE);
    if (impl.hidden && !popupsPending) {
        std::this_thread::sleep_for(kOccludedSleep);
        return false;
    }
    // If hidden, there is something to draw outside this window: the frame goes ahead and
    // endFrame() leaves this window out of it.

    if (impl.pendingWidth != 0 && impl.pendingHeight != 0) {
        impl.renderTarget.Reset();
        if (FAILED(impl.swapChain->ResizeBuffers(0, impl.pendingWidth, impl.pendingHeight,
                                                 DXGI_FORMAT_UNKNOWN, 0))) {
            std::cerr << "window: ResizeBuffers failed\n";
        }
        impl.pendingWidth = 0;
        impl.pendingHeight = 0;
        impl.createRenderTarget();
    }

    if (impl.pendingDpiScale > 0.0f) {
        ImGuiSession::applyDpiScale(impl.pendingDpiScale);
        impl.pendingDpiScale = 0.0f;
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    return true;
}

void AppWindow::endFrame() {
    Impl& impl = *impl_;
    ImGui::Render();

    if (!impl.hidden) {
        ID3D11RenderTargetView* const target = impl.renderTarget.Get();
        impl.context->OMSetRenderTargets(1, &target, nullptr);
        if (target != nullptr) {
            const ImVec4& background = theme::kBackground;
            const float clear[4] = {background.x, background.y, background.z, background.w};
            impl.context->ClearRenderTargetView(target, clear);
        }
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }

    // The OS windows of ImGui windows outside this one (notifications): created, moved,
    // drawn and destroyed here. They are presented without vsync.
    ImGui::UpdatePlatformWindows();
    ImGui::RenderPlatformWindowsDefault();
    // Taken here, before this function's own wait (the pause or the vsync below), which is
    // not part of how long a popup took to appear.
    impl.popupsPresented = std::chrono::steady_clock::now();

    if (impl.hidden) {
        // Nothing of this window to present, so no vsync to wait for: the same pause as a
        // skipped frame keeps the loop from spinning while only popups are drawn.
        std::this_thread::sleep_for(kOccludedSleep);
        return;
    }
    // Vsync caps the UI at the display rate, which keeps idle CPU low.
    impl.occluded = impl.swapChain->Present(1, 0) == DXGI_STATUS_OCCLUDED;
}

void AppWindow::setPopup(unsigned int viewportId, float opacity, bool newContent) {
    // A click-through main window could not be used at all, which is what a notification
    // would do to it if it were ever merged into this window.
    if (viewportId == ImGui::GetMainViewport()->ID) {
        return;
    }
    Impl& impl = *impl_;
    Impl::Popup* popup = impl.findPopup(viewportId);
    if (popup == nullptr) {
        popup = &impl.popups.emplace_back(Impl::Popup{viewportId});
    }
    popup->target = static_cast<int>(std::lround(std::clamp(opacity, 0.0f, 1.0f) * 255.0f));

    // Without an OS window yet, the hook that opens it does the rest.
    const ImGuiViewport* const viewport = ImGui::FindViewportByID(viewportId);
    const HWND hwnd = viewport != nullptr ? popupHandle(*viewport) : nullptr;
    if (hwnd == nullptr) {
        return;
    }
    if (popup->applied < 0) {
        // Opened before the first call for it.
        makePopup(hwnd, *popup);
    }
    const int now = newContent ? 0 : popup->target;
    if (now < popup->applied) {
        applyAlpha(hwnd, *popup, now);
    }
}

bool AppWindow::visible() const {
    return !impl_->hidden;
}

std::chrono::steady_clock::time_point AppWindow::popupsPresented() const {
    return impl_->popupsPresented;
}

ID3D11Device* AppWindow::device() const {
    return impl_->device.Get();
}

ID3D11DeviceContext* AppWindow::context() const {
    return impl_->context.Get();
}

HWND AppWindow::nativeHandle() const {
    return impl_->hwnd.get();
}

}  // namespace behind_you
