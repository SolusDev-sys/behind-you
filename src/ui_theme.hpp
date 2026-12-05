#pragma once

#include <imgui.h>

#include "notification_stack.hpp"
#include "status_text.hpp"

namespace behind_you {

// The app's look, from the design: Dear ImGui's dark style made darker, with blue buttons and
// pane headers and square corners. It starts from the dark style, so `style` may hold anything.
// Sizes are at 100% scale: apply this before ScaleAllSizes().
void applyTheme(ImGuiStyle& style);

// The colours the theme's style has no slot for. At 100% opacity unless said otherwise.
namespace theme {

inline const ImVec4 kBackground(0.06f, 0.06f, 0.06f, 1.0f);  // behind the panes
inline const ImVec4 kToolbar(0.13f, 0.13f, 0.13f, 1.0f);
inline const ImVec4 kToolbarLine(0.24f, 0.24f, 0.24f, 1.0f);  // under the toolbar
inline const ImVec4 kChip(0.12f, 0.22f, 0.37f, 1.0f);         // the camera status box
inline const ImVec4 kReadout(0.07f, 0.07f, 0.07f, 1.0f);      // the stats text box
inline const ImVec4 kPane(0.04f, 0.04f, 0.04f, 1.0f);
inline const ImVec4 kDimText(0.58f, 0.58f, 0.60f, 1.0f);      // the log's time column
inline const ImVec4 kOverlay(0.0f, 0.0f, 0.0f, 0.80f);        // boxes over the preview
inline const ImVec4 kPerson(0.31f, 0.86f, 0.39f, 1.0f);       // detection boxes
inline const ImVec4 kOnPerson(0.04f, 0.04f, 0.04f, 1.0f);     // text on a box's label
inline const ImVec4 kAlertBanner(0.78f, 0.16f, 0.16f, 0.92f);
inline const ImVec4 kSplitterHover(0.26f, 0.42f, 0.66f, 1.0f);
inline const ImVec4 kSplitterGrip(0.40f, 0.40f, 0.42f, 1.0f);  // its dots, while not hovered

}  // namespace theme

// The colour of a status: green for good, amber for pending, red for bad.
ImVec4 toneColor(StatusTone tone);

// The colour of a log row's text: alerts red and warnings amber, as the bar on their
// notification; information in the normal text colour.
ImVec4 kindColor(NotificationKind kind);

}  // namespace behind_you
