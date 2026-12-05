#include "main_view.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <string_view>

#include "clock_text.hpp"
#include "status_text.hpp"
#include "ui_theme.hpp"

namespace behind_you {

namespace {

using Clock = std::chrono::steady_clock;

// At 100% scale, in pixels.
constexpr float kToolbarPadding = 10.0f;    // around the toolbar's contents
constexpr float kPanePadding = 12.0f;       // around a pane's content, below its header
constexpr float kOverlayMargin = 8.0f;      // between the preview's edges and its overlays
constexpr float kLabelPaddingX = 6.0f;      // inside an overlay's box
constexpr float kLabelPaddingY = 3.0f;
constexpr float kDotRadius = 5.0f;          // the camera status dot
constexpr float kStatisticsButtonWidth = 150.0f;
constexpr float kBoxThickness = 2.0f;       // detection boxes
constexpr float kAlertFrameThickness = 3.0f;

ImU32 toU32(const ImVec4& color) {
    return ImGui::ColorConvertFloat4ToU32(color);
}

ImVec2 textSize(std::string_view text) {
    return ImGui::CalcTextSize(text.data(), text.data() + text.size());
}

// An overlay: text on a filled box, its top-left corner at `at`.
struct Label {
    std::string_view text;
    ImVec2 padding;
    ImVec2 size() const {
        const ImVec2 inner = textSize(text);
        return {inner.x + 2.0f * padding.x, inner.y + 2.0f * padding.y};
    }
    void draw(ImDrawList* list, ImVec2 at, ImU32 background, ImU32 foreground) const {
        const ImVec2 box = size();
        list->AddRectFilled(at, ImVec2(at.x + box.x, at.y + box.y), background);
        list->AddText(ImVec2(at.x + padding.x, at.y + padding.y), foreground, text.data(),
                      text.data() + text.size());
    }
};

ImVec2 labelPadding(float scale) {
    return {std::round(kLabelPaddingX * scale), std::round(kLabelPaddingY * scale)};
}

void drawDetectionBoxes(ImDrawList* list, const DetectionResult& result, ImVec2 imageMin,
                        ImageSize imageSize, float scale) {
    if (result.frameSize.empty()) {
        return;
    }
    const ImageSize frame{static_cast<float>(result.frameSize.width),
                          static_cast<float>(result.frameSize.height)};
    const float thickness = std::round(kBoxThickness * scale);
    const ImU32 boxColor = toU32(theme::kPerson);
    const ImU32 textColor = toU32(theme::kOnPerson);
    for (const Detection& person : result.people) {
        const ImageRect rect =
            mapToDisplay({person.box.x, person.box.y, person.box.width, person.box.height},
                         frame, imageMin.x, imageMin.y, imageSize);
        list->AddRect(ImVec2(rect.x, rect.y), ImVec2(rect.x + rect.width, rect.y + rect.height),
                      boxColor, 0.0f, 0, thickness);
        // A stack buffer, not std::format: no heap allocation per box per frame.
        char text[24];
        const auto formatted =
            std::format_to_n(text, sizeof(text), "Person {:.2f}", person.score);
        const Label label{std::string_view(text, formatted.out), labelPadding(scale)};
        // On top of the box, as in the design; inside it where the frame's edge is too close.
        float top = rect.y - label.size().y;
        if (top < imageMin.y) {
            top = rect.y;
        }
        label.draw(list, ImVec2(rect.x, top), boxColor, textColor);
    }
}

// Draws the frame, letterboxed and centred in the space left in the current window, and what
// goes over it.
void drawPreview(const MainViewInputs& in, DetectionStatus detection, float scale) {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const FrameTexture* texture = in.texture;
    if (texture == nullptr || !texture->valid()) {
        char text[48];
        const auto formatted = std::format_to_n(text, sizeof(text), "No picture: camera {}",
                                                toString(in.cameraState));
        const std::string_view message(text, formatted.out);
        const ImVec2 size = textSize(message);
        const ImVec2 cursor = ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2(cursor.x + std::max(0.0f, (avail.x - size.x) * 0.5f),
                                   cursor.y + std::max(0.0f, (avail.y - size.y) * 0.5f)));
        ImGui::PushStyleColor(ImGuiCol_Text, theme::kDimText);
        ImGui::TextUnformatted(message.data(), message.data() + message.size());
        ImGui::PopStyleColor();
        return;
    }

    const ImageSize fitted =
        fitPreservingAspect(static_cast<float>(texture->width()),
                            static_cast<float>(texture->height()), avail.x, avail.y);
    if (fitted.width <= 0.0f) {
        return;
    }
    const ImVec2 cursor = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(cursor.x + std::round((avail.x - fitted.width) * 0.5f),
                               cursor.y + std::round((avail.y - fitted.height) * 0.5f)));
    ImGui::Image(texture->imTextureId(), ImVec2(fitted.width, fitted.height));
    const ImVec2 imageMin = ImGui::GetItemRectMin();
    const ImVec2 imageMax = ImGui::GetItemRectMax();
    ImDrawList* list = ImGui::GetWindowDrawList();

    // Boxes only while they describe what the camera shows now.
    if (detection == DetectionStatus::Running && in.detection != nullptr) {
        drawDetectionBoxes(list, in.detection->result, imageMin, fitted, scale);
    }

    const float margin = std::round(kOverlayMargin * scale);
    const ImVec2 padding = labelPadding(scale);
    const ImU32 overlay = toU32(theme::kOverlay);
    const ImU32 white = IM_COL32(255, 255, 255, 255);

    std::array<char, 32> camera{};
    const Label cameraLabel{
        formatCameraLabel(camera, in.cameraIndex, texture->width(), texture->height()), padding};
    cameraLabel.draw(list, ImVec2(imageMin.x + margin, imageMin.y + margin), overlay, white);

    std::array<char, 32> clock{};
    const Label clockLabel{formatDateTime(in.wallNow, clock), padding};
    clockLabel.draw(list, ImVec2(imageMax.x - margin - clockLabel.size().x, imageMin.y + margin),
                    overlay, white);

    std::array<char, 96> noticeText{};
    const StatusText notice = detectionNotice(noticeText, detection, in.cameraState);
    if (!notice.text.empty()) {
        const Label noticeLabel{notice.text, padding};
        noticeLabel.draw(
            list, ImVec2(imageMin.x + margin, imageMax.y - margin - noticeLabel.size().y),
            overlay, toU32(toneColor(notice.tone)));
    }

    if (in.detection != nullptr && in.now < in.detection->alertUntil) {
        const ImU32 alertColor = toU32(theme::kAlertBanner);
        list->AddRect(imageMin, imageMax, alertColor, 0.0f, 0,
                      std::round(kAlertFrameThickness * scale));
        const Label banner{"Someone is behind you", ImVec2(padding.x * 2.0f, padding.y * 2.0f)};
        const ImVec2 size = banner.size();
        // Below the top row of overlays, so that it never covers them on a narrow preview.
        banner.draw(list,
                    ImVec2(std::round((imageMin.x + imageMax.x - size.x) * 0.5f),
                           imageMin.y + 2.0f * margin + cameraLabel.size().y),
                    alertColor, white);
    }
}

// A pane: a bordered box at `pane` with a collapsible header. Returns whether the header is
// open; if so the caller draws the content and calls endPane() either way.
bool beginPane(const char* id, const char* title, const ImageRect& pane, float scale) {
    ImGui::SetCursorScreenPos(ImVec2(pane.x, pane.y));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::kPane);
    // No padding, so that the header spans the pane from edge to edge.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    constexpr ImGuiWindowFlags kFlags =
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    const bool visible =
        ImGui::BeginChild(id, ImVec2(pane.width, pane.height), ImGuiChildFlags_Borders, kFlags);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if (!visible || !ImGui::CollapsingHeader(title, ImGuiTreeNodeFlags_DefaultOpen)) {
        return false;
    }
    const float padding = std::round(kPanePadding * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padding, padding));
    ImGui::BeginChild("##content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding,
                      kFlags);
    ImGui::PopStyleVar();
    return true;
}

void endPane(bool open) {
    if (open) {
        ImGui::EndChild();
    }
    ImGui::EndChild();
}

// Keeps the current window inside `work`: one dragged past the main window's edge would be
// cut off there (it is kept in the main window's viewport).
void keepInside(const ImageRect& work) {
    const ImVec2 pos = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const float x = std::clamp(pos.x, work.x, std::max(work.x, work.x + work.width - size.x));
    const float y = std::clamp(pos.y, work.y, std::max(work.y, work.y + work.height - size.y));
    if (x != pos.x || y != pos.y) {
        ImGui::SetWindowPos(ImVec2(x, y));
    }
}

// Starts a row of the Statistics table: its name, then the cursor in the value's cell.
void statisticsRow(const char* name) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::PushStyleColor(ImGuiCol_Text, theme::kDimText);
    ImGui::TextUnformatted(name);
    ImGui::PopStyleColor();
    ImGui::TableSetColumnIndex(1);
}

}  // namespace

void MainView::draw(const MainViewInputs& in, EventLog& log) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float scale = ImGui::GetStyle().FontScaleDpi > 0.0f ? ImGui::GetStyle().FontScaleDpi
                                                              : 1.0f;
    const float padding = std::round(kToolbarPadding * scale);
    const ImageRect work{viewport->WorkPos.x, viewport->WorkPos.y, viewport->WorkSize.x,
                         viewport->WorkSize.y};
    const MainLayout layout =
        computeMainLayout(work, ImGui::GetFrameHeight() + 2.0f * padding, split_, scale);
    const DetectionStatus detection = detectionStatus(
        in.detection != nullptr ? in.detection->worker : nullptr, in.cameraState);

    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    // Multi-viewports are on for the notifications only: without this, a window dragged over
    // the edge of the app window would become an OS window of its own.
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    // Never in front of the Statistics window, also when clicked.
    constexpr ImGuiWindowFlags kHostFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoScrollWithMouse;
    const bool open = ImGui::Begin("behind-you##main", nullptr, kHostFlags);
    ImGui::PopStyleVar(2);
    if (open) {
        drawToolbar(in, detection, layout.toolbar, padding);
        drawSplitter(layout.splitter, work, scale);
        drawCameraPane(in, detection, layout.cameraPane, scale);
        drawLogPane(log, layout.logPane, scale);
    }
    ImGui::End();

    if (statisticsOpen_) {
        drawStatistics(in, detection, work);
    }
}

void MainView::drawToolbar(const MainViewInputs& in, DetectionStatus detection,
                           const ImageRect& bar, float padding) {
    const ImGuiStyle& style = ImGui::GetStyle();
    const float scale = style.FontScaleDpi > 0.0f ? style.FontScaleDpi : 1.0f;
    const float frameHeight = ImGui::GetFrameHeight();
    const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
    ImDrawList* list = ImGui::GetWindowDrawList();

    const float bottom = bar.y + bar.height;
    list->AddRectFilled(ImVec2(bar.x, bar.y), ImVec2(bar.x + bar.width, bottom),
                        toU32(theme::kToolbar));
    list->AddRectFilled(ImVec2(bar.x, bottom - 1.0f), ImVec2(bar.x + bar.width, bottom),
                        toU32(theme::kToolbarLine));

    // The camera's status (10): a dot and "Camera: Connected" in a box, both in the status'
    // colour but for the word "Camera:".
    const StatusText status = cameraStatus(in.cameraState);
    const ImU32 statusColor = toU32(toneColor(status.tone));
    constexpr std::string_view kPrefix = "Camera: ";
    const float radius = std::round(kDotRadius * scale);
    const float prefixWidth = textSize(kPrefix).x;
    const float chipWidth = 2.0f * style.FramePadding.x + 2.0f * radius +
                            style.ItemInnerSpacing.x + prefixWidth + textSize(status.text).x;
    const ImVec2 chip(bar.x + padding, bar.y + padding);
    ImGui::SetCursorScreenPos(chip);
    ImGui::Dummy(ImVec2(chipWidth, frameHeight));
    if (ImGui::IsItemHovered() &&
        (in.cameraState == CameraState::Retrying || in.cameraState == CameraState::Failed)) {
        ImGui::SetTooltip("See the console for the reason.");
    }
    list->AddRectFilled(chip, ImVec2(chip.x + chipWidth, chip.y + frameHeight),
                        toU32(theme::kChip));
    float x = chip.x + style.FramePadding.x;
    const float textY = chip.y + style.FramePadding.y;
    list->AddCircleFilled(ImVec2(x + radius, chip.y + frameHeight * 0.5f), radius, statusColor);
    x += 2.0f * radius + style.ItemInnerSpacing.x;
    list->AddText(ImVec2(x, textY), textColor, kPrefix.data(), kPrefix.data() + kPrefix.size());
    list->AddText(ImVec2(x + prefixWidth, textY), statusColor, status.text.data(),
                  status.text.data() + status.text.size());

    // The Statistics button (11), lit while its window is open.
    ImGui::SameLine();
    statisticsAnchor_ = ImVec2(ImGui::GetCursorScreenPos().x, bottom);
    const bool lit = statisticsOpen_;
    if (lit) {
        ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[ImGuiCol_ButtonActive]);
    }
    if (ImGui::Button("Statistics", ImVec2(std::round(kStatisticsButtonWidth * scale), 0.0f))) {
        statisticsOpen_ = !statisticsOpen_;
    }
    if (lit) {
        ImGui::PopStyleColor();
    }
    const float afterButton = ImGui::GetItemRectMax().x + style.ItemSpacing.x;

    // The rates (12), right-aligned; never over the button in a narrow window.
    float detectionFps = 0.0f;
    float inferenceMs = 0.0f;
    if (in.detection != nullptr && in.detection->worker != nullptr) {
        detectionFps = in.detection->worker->detectionFps();
        inferenceMs = in.detection->result.inferenceMs;
    }
    std::array<char, 96> statsText{};
    const std::string_view stats = formatStatsText(statsText, in.cameraState, in.cameraFps,
                                                   detection, detectionFps, inferenceMs);
    const float boxWidth = textSize(stats).x + 2.0f * style.FramePadding.x;
    const ImVec2 box(std::max(bar.x + bar.width - padding - boxWidth, afterButton),
                     bar.y + padding);
    ImGui::SetCursorScreenPos(box);
    ImGui::Dummy(ImVec2(boxWidth, frameHeight));
    list->AddRectFilled(box, ImVec2(box.x + boxWidth, box.y + frameHeight),
                        toU32(theme::kReadout));
    list->AddText(ImVec2(box.x + style.FramePadding.x, textY), textColor, stats.data(),
                  stats.data() + stats.size());
}

void MainView::drawSplitter(const ImageRect& splitter, const ImageRect& work, float scale) {
    if (splitter.width < 1.0f || splitter.height < 1.0f) {
        return;
    }
    ImGui::SetCursorScreenPos(ImVec2(splitter.x, splitter.y));
    ImGui::InvisibleButton("##splitter", ImVec2(splitter.width, splitter.height));
    const bool active = ImGui::IsItemActive();
    const bool lit = active || ImGui::IsItemHovered();
    ImDrawList* list = ImGui::GetWindowDrawList();
    if (lit) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        list->AddRectFilled(ImVec2(splitter.x, splitter.y),
                            ImVec2(splitter.x + splitter.width, splitter.y + splitter.height),
                            toU32(theme::kSplitterHover));
    }
    // Always drawn, so that the splitter can be found before it is hovered; in the text colour
    // while lit, as the grey has too little contrast on the hover colour.
    if (const auto grip = splitterGrip(splitter, scale)) {
        const ImU32 color = lit ? ImGui::GetColorU32(ImGuiCol_Text) : toU32(theme::kSplitterGrip);
        for (const ImageRect& dot : *grip) {
            list->AddRectFilled(ImVec2(dot.x, dot.y),
                                ImVec2(dot.x + dot.width, dot.y + dot.height), color,
                                dot.width * 0.5f);
        }
    }
    const float dx = ImGui::GetIO().MouseDelta.x;
    if (active && dx != 0.0f) {
        split_ = dragSplit(split_, dx, work, scale);
    }
}

void MainView::drawCameraPane(const MainViewInputs& in, DetectionStatus detection,
                              const ImageRect& pane, float scale) {
    if (pane.width < 1.0f || pane.height < 1.0f) {
        previewShown_ = false;
        return;
    }
    const bool open = beginPane("##camera", "Camera View", pane, scale);
    previewShown_ = open;
    if (open) {
        drawPreview(in, detection, scale);
    }
    endPane(open);
}

void MainView::drawLogPane(EventLog& log, const ImageRect& pane, float scale) {
    if (pane.width < 1.0f || pane.height < 1.0f) {
        return;
    }
    const bool open = beginPane("##log", "Log", pane, scale);
    if (open) {
        drawLogTable(log);
    }
    endPane(open);
}

void MainView::drawLogTable(EventLog& log) {
    const ImGuiStyle& style = ImGui::GetStyle();
    const float rowHeight = ImGui::GetFrameHeight();
    // Room for the buttons below; at least the header and one row above them.
    const float footer = rowHeight + style.ItemSpacing.y;
    const float tableHeight =
        std::max(ImGui::GetContentRegionAvail().y - footer, 2.0f * rowHeight);

    constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter |
                                       ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY;
    if (ImGui::BeginTable("##rows", 2, kFlags, ImVec2(0.0f, tableHeight))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed,
                                ImGui::CalcTextSize("00:00:00").x);
        ImGui::TableSetupColumn("Message", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        // Only the rows in view are drawn, however long the log.
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(log.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const EventEntry& entry = log.at(static_cast<std::size_t>(row));
                ImGui::TableNextRow(ImGuiTableRowFlags_None, rowHeight);
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::PushStyleColor(ImGuiCol_Text, theme::kDimText);
                ImGui::TextUnformatted(entry.time.data());
                ImGui::PopStyleColor();
                ImGui::TableSetColumnIndex(1);
                ImGui::AlignTextToFramePadding();
                ImGui::PushStyleColor(ImGuiCol_Text, kindColor(entry.kind));
                ImGui::TextUnformatted(entry.text.data());
                ImGui::PopStyleColor();
            }
        }
        // After the last row the cursor is at the end of the table's content.
        if (scrollToEnd_ || (autoScroll_ && log.added() != logSeen_)) {
            ImGui::SetScrollHereY(1.0f);
        }
        scrollToEnd_ = false;
        logSeen_ = log.added();
        ImGui::EndTable();
    }

    if (ImGui::Button("Clear")) {
        log.clear();
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Auto-scroll", &autoScroll_) && autoScroll_) {
        scrollToEnd_ = true;
    }
}

void MainView::drawStatistics(const MainViewInputs& in, DetectionStatus detection,
                              const ImageRect& work) {
    ImGui::SetNextWindowPos(statisticsAnchor_, ImGuiCond_Appearing);
    // In the main window, as everything but the notifications (see draw()).
    ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
    constexpr ImGuiWindowFlags kFlags =
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse;
    if (ImGui::Begin("Statistics", &statisticsOpen_, kFlags)) {
        keepInside(work);
        constexpr ImGuiTableFlags kTableFlags =
            ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV;
        if (ImGui::BeginTable("##statistics", 2, kTableFlags)) {
            const bool cameraRunning = in.cameraState == CameraState::Running;
            const bool detecting = detection == DetectionStatus::Running;
            const DetectionView* view = in.detection;
            const DetectionWorker* worker = view != nullptr ? view->worker : nullptr;

            statisticsRow("Camera");
            if (in.texture != nullptr && in.texture->valid()) {
                ImGui::Text("%s, %dx%d", toString(in.cameraState), in.texture->width(),
                            in.texture->height());
            } else {
                ImGui::TextUnformatted(toString(in.cameraState));
            }
            statisticsRow("Camera rate");
            if (cameraRunning) {
                ImGui::Text("%.1f FPS", static_cast<double>(in.cameraFps));
            } else {
                ImGui::TextUnformatted("--");
            }

            statisticsRow("Detection");
            ImGui::TextUnformatted(toString(detection));
            statisticsRow("Detection rate");
            if (detecting) {
                ImGui::Text("%.1f results/s", static_cast<double>(worker->detectionFps()));
            } else {
                ImGui::TextUnformatted("--");
            }
            statisticsRow("Inference, last");
            if (detecting) {
                ImGui::Text("%.1f ms", static_cast<double>(view->result.inferenceMs));
            } else {
                ImGui::TextUnformatted("--");
            }
            statisticsRow("Inference, mean");
            const DetectionStats stats = worker != nullptr ? worker->stats() : DetectionStats{};
            if (stats.results > 0) {
                ImGui::Text("%.1f ms over %llu results",
                            stats.inferenceMsTotal / static_cast<double>(stats.results),
                            static_cast<unsigned long long>(stats.results));
            } else {
                ImGui::TextUnformatted("--");
            }

            statisticsRow("Alerts");
            ImGui::Text("%llu",
                        static_cast<unsigned long long>(view != nullptr ? view->alertCount : 0));
            statisticsRow("Last popup");
            if (view != nullptr && view->lastPopupMs) {
                ImGui::Text("%.0f ms after first seen",
                            static_cast<double>(*view->lastPopupMs));
            } else {
                ImGui::TextUnformatted("none yet");
            }

            statisticsRow("Running for");
            const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                                     std::max(in.now - in.startedAt, Clock::duration::zero()))
                                     .count();
            ImGui::Text("%lld:%02lld:%02lld", static_cast<long long>(seconds / 3600),
                        static_cast<long long>(seconds / 60 % 60),
                        static_cast<long long>(seconds % 60));
            ImGui::EndTable();
        }
    }
    ImGui::End();
}

}  // namespace behind_you
