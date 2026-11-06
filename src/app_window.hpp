#pragma once

#include <memory>

struct HWND__;
struct ID3D11Device;
struct ID3D11DeviceContext;

namespace behind_you {

// A Win32 window with a DX11 swap chain and a Dear ImGui context bound to it. Only one may
// exist at a time, because Dear ImGui's backends keep global state.
class AppWindow {
    struct PrivateKey {
        explicit PrivateKey() = default;
    };

public:
    // Defined in the .cpp; public only so the window procedure there can reach it.
    struct Impl;

    // width/height are at 100% scale and get scaled to the DPI of the monitor the window opens
    // on. Returns nullptr (and logs the reason) if the window, device or ImGui setup fails.
    static std::unique_ptr<AppWindow> create(const wchar_t* title, int width, int height);

    // Use create(); the key keeps construction private while allowing std::make_unique.
    AppWindow(PrivateKey, std::unique_ptr<Impl> impl);
    ~AppWindow();
    AppWindow(const AppWindow&) = delete;
    AppWindow& operator=(const AppWindow&) = delete;

    // Dispatches pending window messages. Returns false once the window has been closed.
    bool pumpMessages();

    // Starts an ImGui frame. Returns false (after a short sleep) while the window is hidden or
    // minimised; skip drawing and endFrame() for that iteration.
    bool beginFrame();
    void endFrame();

    ID3D11Device* device() const;
    ID3D11DeviceContext* context() const;

    // The Win32 window, or nullptr once the user has closed it.
    HWND__* nativeHandle() const;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace behind_you
