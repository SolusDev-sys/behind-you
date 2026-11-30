#include "ui_theme.hpp"

namespace behind_you {

namespace {

const ImVec4 kText(0.90f, 0.90f, 0.90f, 1.0f);
const ImVec4 kGood(0.31f, 0.86f, 0.39f, 1.0f);
// The same as the bars on the left edge of a notification (notification_view.cpp).
const ImVec4 kPending(240 / 255.0f, 180 / 255.0f, 40 / 255.0f, 1.0f);
const ImVec4 kBad(235 / 255.0f, 77 / 255.0f, 77 / 255.0f, 1.0f);

}  // namespace

void applyTheme(ImGuiStyle& style) {
    ImGui::StyleColorsDark(&style);

    style.WindowRounding = 0.0f;
    style.ChildRounding = 0.0f;
    style.FrameRounding = 0.0f;
    style.PopupRounding = 0.0f;
    style.GrabRounding = 0.0f;
    style.TabRounding = 0.0f;
    style.ScrollbarRounding = 0.0f;
    // Larger buttons than Dear ImGui's default, as in the design.
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 6.0f);
    style.CellPadding = ImVec2(8.0f, 2.0f);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = kText;
    colors[ImGuiCol_TextDisabled] = theme::kDimText;
    colors[ImGuiCol_WindowBg] = theme::kBackground;
    colors[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.09f, 0.09f, 0.09f, 0.98f);
    colors[ImGuiCol_Border] = ImVec4(0.24f, 0.24f, 0.24f, 1.0f);

    // Buttons, checkboxes and the camera status box share one blue.
    colors[ImGuiCol_Button] = theme::kChip;
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.17f, 0.30f, 0.48f, 1.0f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.21f, 0.37f, 0.58f, 1.0f);
    colors[ImGuiCol_FrameBg] = theme::kChip;
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.17f, 0.30f, 0.48f, 1.0f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.21f, 0.37f, 0.58f, 1.0f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.36f, 0.62f, 1.0f, 1.0f);

    // The pane headers: the blue of a focused Dear ImGui title bar.
    colors[ImGuiCol_Header] = ImVec4(0.16f, 0.29f, 0.48f, 1.0f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.20f, 0.34f, 0.55f, 1.0f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.23f, 0.39f, 0.62f, 1.0f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.10f, 0.10f, 0.10f, 1.0f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.16f, 0.29f, 0.48f, 1.0f);

    colors[ImGuiCol_TableHeaderBg] = ImVec4(0.15f, 0.15f, 0.15f, 1.0f);
    colors[ImGuiCol_TableBorderStrong] = ImVec4(0.24f, 0.24f, 0.24f, 1.0f);
    colors[ImGuiCol_TableBorderLight] = ImVec4(0.20f, 0.20f, 0.20f, 1.0f);
    colors[ImGuiCol_TableRowBg] = ImVec4(0.06f, 0.06f, 0.06f, 1.0f);
    colors[ImGuiCol_TableRowBgAlt] = ImVec4(0.09f, 0.09f, 0.09f, 1.0f);
}

ImVec4 toneColor(StatusTone tone) {
    switch (tone) {
    case StatusTone::Good:
        return kGood;
    case StatusTone::Pending:
        return kPending;
    case StatusTone::Bad:
        return kBad;
    case StatusTone::Neutral:
        break;
    }
    return kText;
}

ImVec4 kindColor(NotificationKind kind) {
    switch (kind) {
    case NotificationKind::Alert:
        return kBad;
    case NotificationKind::Warning:
        return kPending;
    case NotificationKind::Info:
        break;
    }
    return kText;
}

}  // namespace behind_you
