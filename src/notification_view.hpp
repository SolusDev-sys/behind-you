#pragma once

#include <array>
#include <chrono>
#include <cstdint>

#include "notification_stack.hpp"

namespace behind_you {

class AppWindow;

// Draws a NotificationStack in the bottom-right corner of the primary monitor, each
// notification in an OS window of its own (Dear ImGui multi-viewports, see AppWindow). The
// windows are always on top, are never activated and let the mouse through (AppWindow::setPopup),
// so a notification cannot take the keyboard from whatever the user is typing into.
//
// The windows are opened once and kept: one with nothing to show waits off screen, fully
// transparent. Opening a window only when its notification came took 51-69 ms (median 59)
// from the alert to the window's first present while the main window was drawing too: a new
// window's first present took ~45 ms there, against ~1 ms with the main window minimized.
// Moving a window that exists takes 16-33 ms (median 24). Minimized, both take 16-42 ms
// (median 17-22). Measured with the [popup] benchmark on the target laptop, 3 runs of 30
// alerts for each, in one session.
//
// Only touched by the UI thread.
class NotificationView {
public:
    // True while a frame is needed for the notifications even if the main window is hidden:
    // there is one to draw, or the last one has just gone and its window is still on screen
    // (the next frame moves it away).
    bool wantsFrame(const NotificationStack& stack) const {
        return !stack.empty() || onScreen_;
    }

    // Call between AppWindow::beginFrame() and endFrame() in every frame, also with nothing
    // to show: Dear ImGui closes a window in the first frame that does not draw it. `now` is
    // the time used for NotificationStack::expire. `window` is the one whose frame this is.
    void draw(const NotificationStack& stack, std::chrono::steady_clock::time_point now,
              AppWindow& window);

private:
    // One per OS window. A notification keeps its window for as long as it is shown, also
    // while it moves down the stack: handing its content to the window below instead would
    // hide and show it again.
    struct Slot {
        std::uint64_t id = 0;  // the notification shown; 0 while the window is parked
    };

    Slot& slotFor(const Notification& notification);

    std::array<Slot, kMaxNotifications> slots_{};
    // A window was left on screen by the last draw().
    bool onScreen_ = false;
};

}  // namespace behind_you
