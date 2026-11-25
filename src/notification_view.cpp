#include "notification_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>

#include <imgui.h>

#include "app_window.hpp"
#include "image_layout.hpp"

namespace behind_you {

namespace {

// At 100% scale, in pixels.
constexpr float kAccentWidth = 5.0f;
constexpr float kPaddingX = 12.0f;
constexpr float kPaddingY = 11.0f;
constexpr float kLineGap = 4.0f;

const ImVec4 kBackground(0.11f, 0.12f, 0.14f, 1.0f);
const ImVec4 kBorder(0.30f, 0.32f, 0.36f, 1.0f);
const ImVec4 kTitleColor(1.0f, 1.0f, 1.0f, 1.0f);
const ImVec4 kTextColor(0.74f, 0.76f, 0.80f, 1.0f);

// No icons: the kind is the colour of the bar on the left edge.
ImU32 accentColor(NotificationKind kind) {
    switch (kind) {
    case NotificationKind::Alert:
        return IM_COL32(235, 77, 77, 255);
    case NotificationKind::Warning:
        return IM_COL32(240, 180, 40, 255);
    case NotificationKind::Info:
        return IM_COL32(80, 160, 240, 255);
    }
    return IM_COL32(128, 128, 128, 255);
}

// Where a window waits while it has nothing to show: off every monitor, where Windows itself
// keeps minimized windows. It is fully transparent there as well, in case Windows ever moves
// it back into view (it does that to windows left on a monitor that is unplugged).
constexpr float kParkedPosition = -32000.0f;

}  // namespace

NotificationView::Slot& NotificationView::slotFor(const Notification& notification) {
    const auto mine = std::ranges::find(slots_, notification.id, &Slot::id);
    if (mine != slots_.end()) {
        return *mine;
    }
    // draw() has freed the slots of the notifications that are gone, and the stack never holds
    // more notifications than there are slots, so one is free.
    const auto free = std::ranges::find(slots_, std::uint64_t{0}, &Slot::id);
    Slot& slot = free != slots_.end() ? *free : slots_.front();
    slot.id = notification.id;
    return slot;
}

void NotificationView::draw(const NotificationStack& stack,
                            std::chrono::steady_clock::time_point now, AppWindow& window) {
    onScreen_ = !stack.empty();
    const ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    if (platform.Monitors.empty()) {
        return;
    }
    // The Win32 backend lists the primary monitor first: the one with the taskbar, where
    // Windows' own notifications appear.
    const ImGuiPlatformMonitor& monitor = platform.Monitors[0];
    const ImageRect workArea{monitor.WorkPos.x, monitor.WorkPos.y, monitor.WorkSize.x,
                             monitor.WorkSize.y};
    const float scale = monitor.DpiScale;
    const ImGuiStyle& style = ImGui::GetStyle();

    ImGuiWindowClass windowClass;
    // NoAutoMerge: an OS window of its own even where it overlaps the main window. No parent:
    // an owned window would be hidden along with the main window when that is minimized.
    windowClass.ParentViewportId = 0;
    windowClass.ViewportFlagsOverrideSet =
        ImGuiViewportFlags_NoAutoMerge | ImGuiViewportFlags_TopMost |
        ImGuiViewportFlags_NoTaskBarIcon | ImGuiViewportFlags_NoDecoration |
        ImGuiViewportFlags_NoFocusOnAppearing | ImGuiViewportFlags_NoFocusOnClick |
        ImGuiViewportFlags_NoInputs;
    constexpr ImGuiWindowFlags kWindowFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(kLineGap * scale)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, kBackground);
    ImGui::PushStyleColor(ImGuiCol_Border, kBorder);
    // The text follows the DPI of the monitor the notification is on, which need not be the
    // main window's (style.FontScaleDpi).
    ImGui::PushFont(nullptr, style.FontScaleDpi > 0.0f
                                 ? style.FontSizeBase * scale / style.FontScaleDpi
                                 : 0.0f);

    // Which notification each window shows this frame, and how far up the stack.
    const auto shown = stack.items();
    std::array<std::uint64_t, kMaxNotifications> shownBefore{};
    std::ranges::transform(slots_, shownBefore.begin(), &Slot::id);
    for (Slot& slot : slots_) {
        if (std::ranges::find(shown, slot.id, &Notification::id) == shown.end()) {
            slot.id = 0;
        }
    }
    std::array<const Notification*, kMaxNotifications> content{};
    std::array<std::size_t, kMaxNotifications> place{};
    for (std::size_t index = 0; index < shown.size(); ++index) {
        const auto slotIndex = static_cast<std::size_t>(&slotFor(shown[index]) - slots_.data());
        content[slotIndex] = &shown[index];
        place[slotIndex] = index;
    }

    for (std::size_t slotIndex = 0; slotIndex < slots_.size(); ++slotIndex) {
        const Notification* const notification = content[slotIndex];
        ImageRect rect = notificationRect(place[slotIndex], workArea, scale);
        if (notification == nullptr) {
            rect.x = kParkedPosition;
            rect.y = kParkedPosition;
        }

        // Named by slot, not by notification: Dear ImGui keeps a record of every window name
        // it has seen, and notifications keep coming for as long as the app runs. Into a
        // stack buffer, as this is per-frame UI code.
        char name[40];
        *std::format_to_n(name, sizeof(name) - 1, "behind-you notification##{}", slotIndex)
             .out = '\0';

        ImGui::SetNextWindowClass(&windowClass);
        ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y));
        ImGui::SetNextWindowSize(ImVec2(rect.width, rect.height));
        if (ImGui::Begin(name, nullptr, kWindowFlags) && notification != nullptr) {
            const ImVec2 origin = ImGui::GetWindowPos();
            ImGui::GetWindowDrawList()->AddRectFilled(
                origin, ImVec2(origin.x + std::round(kAccentWidth * scale), origin.y + rect.height),
                accentColor(notification->kind));

            const float left = std::round((kAccentWidth + kPaddingX) * scale);
            ImGui::SetCursorPos(ImVec2(left, std::round(kPaddingY * scale)));
            ImGui::PushStyleColor(ImGuiCol_Text, kTitleColor);
            ImGui::TextUnformatted(notification->title.data());
            ImGui::PopStyleColor();

            ImGui::SetCursorPosX(left);
            ImGui::PushStyleColor(ImGuiCol_Text, kTextColor);
            ImGui::PushTextWrapPos(rect.width - std::round(kPaddingX * scale));
            ImGui::TextUnformatted(notification->text.data());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }

        // The viewport exists from Begin() on, before endFrame() opens its OS window, so the
        // window is a popup from the start. A window taken over by another notification is
        // hidden until that one is presented: it would otherwise show the old text, already
        // moved to the new place.
        const float opacity = notification != nullptr ? stack.opacity(*notification, now) : 0.0f;
        const bool newContent =
            notification != nullptr && slots_[slotIndex].id != shownBefore[slotIndex];
        window.setPopup(ImGui::GetWindowViewport()->ID, opacity, newContent);
        ImGui::End();
    }

    ImGui::PopFont();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(4);
}

}  // namespace behind_you
