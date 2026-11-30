#pragma once

#include <chrono>
#include <memory>

struct HWND__;
struct ID3D11Device;
struct ID3D11DeviceContext;

namespace behind_you {

// A Win32 window with a DX11 swap chain and a Dear ImGui context bound to it. Only one may
// exist at a time, because Dear ImGui's backends keep global state.
//
// Dear ImGui's multi-viewports are on: an ImGui window placed outside this window gets an OS
// window of its own, which is how notifications reach the corner of the screen.
class AppWindow {
    struct PrivateKey {
        explicit PrivateKey() = default;
    };

public:
    // Defined in the .cpp; public only so the window procedure there can reach it.
    struct Impl;

    // width/height are at 100% scale and get scaled to the DPI of the monitor the window opens
    // on; so do minWidth/minHeight, the least the user can resize it to (0: no limit). Returns
    // nullptr (and logs the reason) if the window, device or ImGui setup fails.
    //
    // The window's icon is the executable's icon resource 1 (IDI_APP in resource.h), if it has
    // one; otherwise Windows' default.
    static std::unique_ptr<AppWindow> create(const wchar_t* title, int width, int height,
                                             int minWidth = 0, int minHeight = 0);

    // Use create(); the key keeps construction private while allowing std::make_unique.
    AppWindow(PrivateKey, std::unique_ptr<Impl> impl);
    ~AppWindow();
    AppWindow(const AppWindow&) = delete;
    AppWindow& operator=(const AppWindow&) = delete;

    // Dispatches pending window messages. Returns false once the window has been closed.
    bool pumpMessages();

    // Starts an ImGui frame. While the window is hidden or minimised a frame is only worth
    // starting for something drawn outside it: pass `popupsPending` for that. Without it this
    // returns false (after a short sleep); skip drawing and endFrame() for that iteration.
    bool beginFrame(bool popupsPending = false);
    void endFrame();

    // False if the last beginFrame() found the window hidden or minimised. A frame started
    // then only reaches the windows outside this one, so drawing into this one can be skipped.
    bool visible() const;

    // Makes the OS window of the Dear ImGui viewport `viewportId`, one outside this window, a
    // popup: it lets the mouse through to the windows of other programs, can never be activated,
    // and has an opacity, `opacity` (0..1). Call in every frame that draws the viewport, between
    // beginFrame() and endFrame(). Ignored for this window's own viewport.
    //
    // The window has all this from the moment it is opened, fully transparent until endFrame()
    // has presented what it shows. A lower opacity takes effect at once, so a window that is
    // going fades or hides before it moves; a higher one only once endFrame() has presented the
    // frame's content, so a window never shows old content more opaquely than before. Pass
    // `newContent` when the window shows something else than in the last frame: it is hidden
    // at once, and shown again with the new content.
    void setPopup(unsigned int viewportId, float opacity, bool newContent);

    // When the last endFrame() had presented the windows outside this one, and given the popups
    // their opacity: the moment a popup first drawn in that frame was handed to Windows. The
    // desktop compositor shows it at its next refresh, up to ~17 ms later at 60 Hz, which
    // nothing here can measure.
    std::chrono::steady_clock::time_point popupsPresented() const;

    ID3D11Device* device() const;
    ID3D11DeviceContext* context() const;

    // The Win32 window, or nullptr once the user has closed it.
    HWND__* nativeHandle() const;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace behind_you
