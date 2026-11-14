#include "app_window.hpp"

#include <chrono>
#include <format>
#include <iostream>
#include <iterator>
#include <thread>
#include <type_traits>
#include <utility>

#include <d3d11.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <windows.h>
#include <wrl/client.h>

// imgui_impl_win32.h hides this declaration unless <windows.h> came first; declare it here.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam,
                                                             LPARAM lParam);

namespace behind_you {

namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kWindowClassName[] = L"behind-you-window";
constexpr float kClearColor[4] = {0.08f, 0.08f, 0.10f, 1.0f};
constexpr auto kOccludedSleep = std::chrono::milliseconds(10);

class WindowClass {
public:
    WindowClass(HINSTANCE instance, WNDPROC proc) : instance_(instance) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_CLASSDC;
        wc.lpfnWndProc = proc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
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

        applyDpiScale(dpiScale);

        win32_ = ImGui_ImplWin32_Init(hwnd);
        dx11_ = win32_ && ImGui_ImplDX11_Init(device, context);
        return dx11_;
    }

    // Must be called outside NewFrame()/Render().
    static void applyDpiScale(float dpiScale) {
        // Rebuilt from defaults because ScaleAllSizes multiplies: rescaling the current style
        // would compound with every DPI change.
        ImGuiStyle style;
        ImGui::StyleColorsDark(&style);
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
    bool occluded = false;

    explicit Impl(HINSTANCE instance) : windowClass(instance, windowProc) {}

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

}  // namespace

std::unique_ptr<AppWindow> AppWindow::create(const wchar_t* title, int width, int height) {
    // Per-monitor aware, so Windows sends WM_DPICHANGED instead of bitmap-stretching the window.
    ImGui_ImplWin32_EnableDpiAwareness();

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    auto impl = std::make_unique<Impl>(instance);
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
    SetWindowPos(impl->hwnd.get(), nullptr, 0, 0,
                 static_cast<int>(static_cast<float>(width) * dpiScale),
                 static_cast<int>(static_cast<float>(height) * dpiScale),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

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

bool AppWindow::beginFrame() {
    Impl& impl = *impl_;
    if (impl.occluded) {
        if (impl.swapChain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED) {
            std::this_thread::sleep_for(kOccludedSleep);
            return false;
        }
        impl.occluded = false;
    }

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

    ID3D11RenderTargetView* const target = impl.renderTarget.Get();
    impl.context->OMSetRenderTargets(1, &target, nullptr);
    if (target != nullptr) {
        impl.context->ClearRenderTargetView(target, kClearColor);
    }
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    // Vsync caps the UI at the display rate, which keeps idle CPU low.
    impl.occluded = impl.swapChain->Present(1, 0) == DXGI_STATUS_OCCLUDED;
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
