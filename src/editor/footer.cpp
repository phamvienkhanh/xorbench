#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>

#include "editor/editor.h"
#include "editor/node_view.h"
#include "editor/widgets.h"
#include "project/samples.h"

// Footbar, menu project, cửa sổ settings và hộp thoại hỏi trước khi rời project.

namespace {

constexpr const char* wireNames[] = {"Curved", "Straight", "Angled", "Stepped"};
constexpr const char* flowNames[] = {"Off", "When data changes", "Always"};

void drawGear(ImDrawList* draw, ImVec2 c, ImU32 color, float scale)
{
    for (int i = 0; i < 8; ++i) {
        const float angle = static_cast<float>(i) * 0.785398f;
        const float x = std::cos(angle) * scale;
        const float y = std::sin(angle) * scale;
        draw->AddLine(ImVec2(c.x + x * 5.0f, c.y + y * 5.0f), ImVec2(c.x + x * 8.0f, c.y + y * 8.0f), color,
                      2.5f * scale);
    }
    draw->AddCircle(c, 4.5f * scale, color, 0, 2.2f * scale);
}

// Khung chung của các ô chọn có hình minh họa. Trả về true khi được click.
bool card(const Theme& theme, const char* name, bool selected, ImVec2 size, ImU32 fill, ImU32 text, float scale)
{
    const bool clicked = ImGui::InvisibleButton(name, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, fill, 6.0f * scale);
    draw->AddRect(min, max, selected || ImGui::IsItemHovered() ? theme.borderSelected : theme.border, 6.0f * scale,
                  (selected ? 2.0f : 1.0f) * scale);
    const float width = ImGui::CalcTextSize(name).x;
    draw->AddText(ImVec2((min.x + max.x - width) * 0.5f, max.y - ImGui::GetTextLineHeight() - 10.0f * scale), text, name);
    return clicked;
}

bool wireCard(const Theme& theme, WireStyle style, bool selected, ImVec2 size, float scale)
{
    const bool clicked = card(theme, wireNames[static_cast<int>(style)], selected, size,
                              selected ? theme.headerBg : theme.previewBg, theme.titleText, scale);
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float labelHeight = ImGui::GetTextLineHeight() + 10.0f * scale;
    const WirePoint from{min.x + 24.0f * scale, min.y + 18.0f * scale};
    const WirePoint to{max.x - 24.0f * scale, max.y - labelHeight - 8.0f * scale};
    std::vector<ImVec2> points;
    for (const WirePoint p : wirePath(style, {from, to, from.y, from.y, to.y, to.y}, scale))
        points.emplace_back(p.x, p.y);
    draw->AddPolyline(points.data(), static_cast<int>(points.size()), theme.portBytes, theme.wireThickness * scale);
    for (const WirePoint p : {from, to})
        draw->AddCircleFilled(ImVec2(p.x, p.y), 5.0f * scale, theme.portBytes);
    return clicked;
}

// Hai node nhỏ nối nhau, vẽ bằng màu của chính theme đó.
bool themeCard(const Theme& theme, const ThemeEntry& entry, bool selected, ImVec2 size, float scale)
{
    const Theme shown = entry.make();
    const bool clicked = card(theme, entry.name, selected, size, shown.canvasBg, shown.titleText, scale);
    const ImVec2 min = ImGui::GetItemRectMin();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 node(size.x * 0.3f, 38.0f * scale);
    const float top = min.y + 14.0f * scale;
    const float left[] = {min.x + size.x * 0.12f, min.x + size.x * 0.58f};
    for (int i = 0; i < 2; ++i) {
        const ImVec2 a(left[i], top);
        const ImVec2 b(a.x + node.x, a.y + node.y);
        const ImU32 accent = shown.accent(i * 2);
        draw->AddRectFilled(a, b, shown.nodeBg, 4.0f * scale);
        draw->AddRectFilled(a, ImVec2(b.x, a.y + 12.0f * scale), accent, 4.0f * scale, ImDrawFlags_RoundCornersTop);
        draw->AddRect(a, b, i == 0 ? shown.border : shown.borderSelected, 4.0f * scale, scale);
        draw->AddLine(ImVec2(a.x + 8.0f * scale, a.y + 20.0f * scale), ImVec2(b.x - 12.0f * scale, a.y + 20.0f * scale),
                      shown.labelText, 2.0f * scale);
    }
    const ImVec2 from(left[0] + node.x, top + 28.0f * scale);
    const ImVec2 to(left[1], from.y);
    draw->AddLine(from, to, shown.portBytes, 2.0f * scale);
    for (const ImVec2 p : {from, to})
        draw->AddCircleFilled(p, 3.5f * scale, shown.portBytes);
    return clicked;
}

// Một mục trong danh sách bên trái của settings.
bool pageButton(const Theme& theme, const char* name, bool selected, float scale)
{
    const ImVec2 size(ImGui::GetContentRegionAvail().x, 34.0f * scale);
    const bool clicked = ImGui::InvisibleButton(name, size);
    const ImVec2 min = ImGui::GetItemRectMin();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (selected || ImGui::IsItemHovered())
        draw->AddRectFilled(min, ImGui::GetItemRectMax(), selected ? theme.headerBg : theme.nodeBg, 6.0f * scale);
    draw->AddText(ImVec2(min.x + 12.0f * scale, min.y + (size.y - ImGui::GetTextLineHeight()) * 0.5f),
                  selected ? theme.titleText : theme.labelText, name);
    return clicked;
}

constexpr int shortcutsPage = 3;

struct Shortcut {
    const char* keys;  // nullptr = tiêu đề của một nhóm phím
    const char* action;
};

constexpr Shortcut shortcuts[] = {
    {nullptr, "PROJECT"},
    {"Ctrl+N", "New project"},
    {"Ctrl+O", "Open a project"},
    {"Ctrl+S", "Save"},
    {"Ctrl+Shift+S", "Save as"},
    {"Ctrl+Z", "Undo"},
    {"Ctrl+Shift+Z, Ctrl+Y", "Redo"},
    {"Ctrl+H", "History of changes"},
    {nullptr, "NODES"},
    {"Ctrl+A", "Select all"},
    {"Ctrl+C, X, V", "Copy, cut, paste"},
    {"Ctrl+D", "Duplicate"},
    {"Ctrl+B", "Bypass, or stop bypassing"},
    {"Ctrl+R", "Flip ports: inputs right, outputs left"},
    {"Delete", "Delete"},
    {"Shift+Delete", "Delete and reconnect"},
    {"Arrow keys", "Move by 10"},
    {"Shift+arrow keys", "Move by 1"},
    {"F2", "Rename"},
    {"Ctrl+G", "Group"},
    {"Ctrl+Shift+G", "Ungroup"},
    {"Ctrl+L", "Arrange"},
    {nullptr, "VIEW"},
    {"Ctrl+P, Ctrl+F", "Find a node or a command"},
    {"Ctrl+Shift+F", "Find in the data of every node"},
    {"F", "Show all nodes"},
    {"Ctrl+left, right", "Follow a wire to the next node"},
    {"Ctrl+up, down", "Nearest node above or below"},
    {"Mouse wheel", "Zoom"},
    {"Space+drag", "Move the canvas"},
    {"F1", "This list"},
    {nullptr, "HEX CELLS"},
    {"Shift+arrow keys", "Select more bytes"},
    {"Ctrl+C, X, V", "Copy, cut, paste bytes"},
    {"Escape", "Leave the cells"},
};

void drawShortcuts(float scale)
{
    for (const Shortcut& shortcut : shortcuts) {
        if (shortcut.keys == nullptr) {
            if (&shortcut != shortcuts)
                ImGui::Spacing();
            ImGui::TextDisabled("%s", shortcut.action);
            continue;
        }
        ImGui::TextUnformatted(shortcut.keys);
        ImGui::SameLine(190.0f * scale);
        ImGui::TextUnformatted(shortcut.action);
    }
}

}  // namespace

std::string Editor::projectName() const
{
    return projectFile_.empty() ? "Untitled" : toUtf8(toBytes(projectFile_.stem().string()));
}

std::string Editor::windowTitle() const
{
    return (modified_ ? "\xE2\x97\x8F " : "") + projectName() + " - XorBench";
}

void Editor::drawFooter()
{
    modified_ = isModified();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 min = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const float pad = 12.0f * scale_;
    const float textY = min.y + (size.y - ImGui::GetTextLineHeight()) * 0.5f;
    const auto separator = [&](float x) {
        draw->AddLine(ImVec2(x, min.y + 6.0f * scale_), ImVec2(x, min.y + size.y - 6.0f * scale_), theme_.border, scale_);
    };
    const auto button = [&](const char* id, float x, float width) {
        ImGui::SetCursorScreenPos(ImVec2(x, min.y));
        const bool clicked = ImGui::InvisibleButton(id, ImVec2(width, size.y));
        if (ImGui::IsItemHovered())
            draw->AddRectFilled(ImVec2(x, min.y), ImVec2(x + width, min.y + size.y), theme_.headerBg);
        return clicked;
    };
    draw->AddLine(min, ImVec2(min.x + size.x, min.y), theme_.border, scale_);

    float x = min.x;
    const float gearWidth = 40.0f * scale_;
    if (button("##gear", x, gearWidth) || std::exchange(openSettings_, false))
        ImGui::OpenPopup("Settings");
    drawGear(draw, ImVec2(x + gearWidth * 0.5f, min.y + size.y * 0.5f), theme_.titleText, scale_);
    x += gearWidth;
    separator(x);

    // Tên project, kèm chấm tròn khi có thay đổi chưa lưu.
    const std::string name = ellipsizeStart(projectName(), ImGui::GetFontSize(), 320.0f * scale_);
    const float nameWidth = ImGui::CalcTextSize(name.c_str()).x;
    const float buttonWidth = nameWidth + pad * 2 + (modified_ ? 16.0f * scale_ : 0.0f);
    if (button("##project", x, buttonWidth))
        ImGui::OpenPopup("project_menu");
    if (ImGui::IsItemHovered() && !projectFile_.empty())
        ImGui::SetTooltip("%s", toUtf8(toBytes(projectFile_.string())).c_str());
    draw->AddText(ImVec2(x + pad, textY), theme_.titleText, name.c_str());
    if (modified_)
        draw->AddCircleFilled(ImVec2(x + pad + nameWidth + 11.0f * scale_, min.y + size.y * 0.5f), 4.0f * scale_,
                              theme_.portText);
    const float menuX = x;
    x += buttonWidth;
    separator(x);

    // Số node đang lỗi, click để tới từng node.
    if (const std::vector<NodeId> failing = failingNodes(); !failing.empty()) {
        const std::string errors = std::to_string(failing.size()) + (failing.size() == 1 ? " error" : " errors");
        const float width = ImGui::CalcTextSize(errors.c_str()).x + pad * 2;
        if (button("##errors", x, width))
            goToNextError();
        if (ImGui::IsItemHovered()) {
            std::string list;
            for (std::size_t i = 0; i < std::min<std::size_t>(failing.size(), 8); ++i)
                list += titleOf(failing[i]) + ": " + graph_.find(failing[i])->error() + "\n";
            if (failing.size() > 8)
                list += "...\n";
            ImGui::SetTooltip("%sClick to go to the next one", list.c_str());
        }
        draw->AddText(ImVec2(x + pad, textY), theme_.errorText, errors.c_str());
        x += width;
        separator(x);
    }

    // Dữ liệu sang bên khác mà không được gửi, xem protocol.h.
    if (const std::vector<ProtocolWarning>& warnings = protocol_.warnings; !warnings.empty()) {
        const std::string count = std::to_string(warnings.size()) + (warnings.size() == 1 ? " warning" : " warnings");
        const float width = ImGui::CalcTextSize(count.c_str()).x + pad * 2;
        const bool go = button("##warnings", x, width);
        if (ImGui::IsItemHovered()) {
            std::string list;
            for (std::size_t i = 0; i < std::min<std::size_t>(warnings.size(), 8); ++i)
                list += titleOf(warnings[i].node) + ": " + warnings[i].text + "\n";
            if (warnings.size() > 8)
                list += "...\n";
            ImGui::SetTooltip("%sClick to go to the next one", list.c_str());
        }
        draw->AddText(ImVec2(x + pad, textY), theme_.portText, count.c_str());
        x += width;
        separator(x);
        if (go)
            goToNextWarning();
    }

    // Từ mép phải sang: FPS, số node.
    float right = min.x + size.x;
    const auto label = [&](const char* text) {
        right -= ImGui::CalcTextSize(text).x + pad;
        draw->AddText(ImVec2(right, textY), theme_.labelText, text);
        right -= pad;
        separator(right);
    };
    char text[64];
    const auto count = static_cast<std::size_t>(
        std::count_if(placed_.begin(), placed_.end(), [this](const Placed& p) { return shown(p); }));
    if (settings_.showFps) {
        const float last = ImGui::GetIO().DeltaTime;
        if (last < 0.1f)  // lâu hơn là lúc app nghỉ vì không có gì để vẽ lại, xem waitTime()
            frameTime_ = frameTime_ == 0 ? last : frameTime_ * 0.95f + last * 0.05f;
        const float fps = frameTime_ > 0 ? 1.0f / frameTime_ : 0.0f;
        std::snprintf(text, sizeof text, "%.0f FPS  %.1f ms", fps, frameTime_ * 1000.0f);
        const float width = ImGui::CalcTextSize(text).x + pad * 2;
        if (button("##fps", right - width, width))
            openSlowNodes_ = true;
        ImGui::SetItemTooltip("Click to see the slowest nodes");
        label(text);
    }
    if (selection_.empty())
        std::snprintf(text, sizeof text, "%zu nodes", count);
    else
        std::snprintf(text, sizeof text, "%zu nodes, %zu selected", count, selection_.size());
    label(text);

    drawProjectMenu(ImVec2(menuX, min.y));
    drawSlowNodes(ImVec2(min.x + size.x, min.y));
    drawHistory(ImVec2(min.x + size.x, min.y));
    drawSettings();
    drawViewer();
    drawPalette();
    drawFindData();
    drawProjectPrompt();
    drawQuestion();
    drawRestorePrompt();
}

// Project gần đây và project mẫu, hiện giữa canvas khi project còn trống.
void Editor::drawWelcome(ImVec2 canvasMin, ImVec2 size)
{
    constexpr std::size_t mostRecent = 7;
    const ImVec2 pad(20.0f * scale_, 16.0f * scale_);
    const float column = 350.0f * scale_;
    const float line = ImGui::GetTextLineHeight();
    const float row = line * 2 + 12.0f * scale_;
    const float spacing = ImGui::GetStyle().ItemSpacing.y;
    const std::size_t recent = std::min(settings_.recent.size(), mostRecent);
    const std::size_t rows = std::max(recent, samples().size());
    const ImVec2 box(column * (recent > 0 ? 2.0f : 1.0f) + pad.x * (recent > 0 ? 3.0f : 2.0f),
                     line + spacing + (row + spacing) * static_cast<float>(rows) + pad.y * 2);
    if (box.x > size.x || box.y > size.y - 120.0f * scale_)
        return;

    // Trả về true nếu được click.
    const auto entry = [&](int id, const std::string& name, const std::string& detail) {
        ImGui::PushID(id);
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::Selectable("##entry", false, 0, ImVec2(column, row));
        ImGui::PopID();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float inset = 6.0f * scale_;
        draw->AddText(offset(min, inset, inset), theme_.titleText, ellipsizeEnd(name, ImGui::GetFontSize(), column - inset * 2).c_str());
        draw->AddText(offset(min, inset, inset + line), theme_.previewText, detail.c_str());
        return clicked;
    };
    const float room = column - 12.0f * scale_;
    ImGui::SetCursorScreenPos(ImVec2(std::floor(canvasMin.x + (size.x - box.x) * 0.5f), std::floor(canvasMin.y + (size.y - box.y) * 0.5f)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, pad);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f * scale_);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.nodeBg);
    ImGui::BeginChild("welcome", box, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    if (recent > 0) {
        ImGui::BeginGroup();
        ImGui::TextDisabled("RECENT PROJECTS");
        for (std::size_t i = 0; i < recent; ++i) {
            const std::filesystem::path file(settings_.recent[i]);
            if (entry(static_cast<int>(i), file.stem().string(), ellipsizeStart(file.parent_path().string(), ImGui::GetFontSize(), room))) {
                recentPath_ = file;
                command_ = ProjectCommand::OpenRecent;
            }
        }
        ImGui::EndGroup();
        ImGui::SameLine(0, pad.x);
    }
    ImGui::BeginGroup();
    ImGui::TextDisabled("SAMPLES");
    for (int i = 0; i < static_cast<int>(samples().size()); ++i) {
        const Sample& sample = samples()[static_cast<std::size_t>(i)];
        if (entry(1000 + i, sample.name, ellipsizeEnd(sample.description, ImGui::GetFontSize(), room)))
            openSample(i);
        if (ImGui::CalcTextSize(sample.description.c_str()).x > room)
            ImGui::SetItemTooltip("%s", sample.description.c_str());
    }
    ImGui::EndGroup();
    // Click phải ở đây cũng mở menu thêm node như phần còn lại của canvas.
    contextClick_ = contextClick_ || (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right));
    ImGui::EndChild();
}

// corner: góc dưới bên trái của menu.
void Editor::drawProjectMenu(ImVec2 corner)
{
    ImGui::SetNextWindowPos(corner, ImGuiCond_Always, ImVec2(0, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    if (ImGui::BeginPopup("project_menu")) {
        if (ImGui::MenuItem("New", "Ctrl+N"))
            command_ = ProjectCommand::New;
        if (ImGui::MenuItem("Open...", "Ctrl+O"))
            command_ = ProjectCommand::Open;
        if (ImGui::BeginMenu("Open recent", !settings_.recent.empty())) {
            for (const std::string& path : settings_.recent) {
                const std::filesystem::path file(path);
                const std::string folder = ellipsizeStart(file.parent_path().string(), ImGui::GetFontSize(), 320.0f * scale_);
                ImGui::PushID(path.c_str());
                if (ImGui::MenuItem(file.stem().string().c_str(), folder.c_str())) {
                    recentPath_ = file;
                    command_ = ProjectCommand::OpenRecent;
                }
                ImGui::PopID();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Open sample")) {
            for (int i = 0; i < static_cast<int>(samples().size()); ++i) {
                const Sample& sample = samples()[static_cast<std::size_t>(i)];
                if (ImGui::MenuItem(sample.name.c_str()))
                    openSample(i);
                ImGui::SetItemTooltip("%s", sample.description.c_str());
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Save", "Ctrl+S"))
            command_ = ProjectCommand::Save;
        if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S"))
            command_ = ProjectCommand::SaveAs;
        if (ImGui::MenuItem("Export image..."))
            askPicture(false);
        if (ImGui::MenuItem("Sequence diagram", nullptr, false, sequenceNode() != 0))
            openSequence();
        ImGui::SetItemTooltip("The messages between the parties, in order");
        const char* const reported = selection_.empty() ? "every node" : "the selected nodes";
        if (ImGui::MenuItem("Copy report"))
            copyReport();
        ImGui::SetItemTooltip("Markdown text with the settings and values of %s", reported);
        if (ImGui::MenuItem("Save report..."))
            askPicture(true);
        ImGui::SetItemTooltip("A Markdown file about %s, with an image of the diagram next to it", reported);
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

// Những node tốn nhiều thời gian nhất trong lần tính gần nhất của chúng, kể cả node trong nhóm.
// Mọi bước hoàn tác được, cũ ở trên. Click một bước để về đó; cửa sổ vẫn mở để thử bước khác.
void Editor::drawHistory(ImVec2 corner)
{
    const bool opened = std::exchange(openHistory_, false);
    if (opened)
        ImGui::OpenPopup("history");
    ImGui::SetNextWindowPos(corner, ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * scale_, 10.0f * scale_));
    if (ImGui::BeginPopup("history")) {
        if (opened || historyVersion_ != history_.version() || historyTexts_.size() != history_.size()) {
            historyTexts_.clear();
            for (std::size_t i = 0; i < history_.size(); ++i)
                historyTexts_.push_back(history_.describe(i, types_));
            historyVersion_ = history_.version();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::TextDisabled("HISTORY");
        const float row = ImGui::GetTextLineHeightWithSpacing();
        const float width = 320.0f * scale_;
        const float height = std::min(row * static_cast<float>(historyTexts_.size()) + 4.0f * scale_, 16.0f * row);
        ImGui::BeginChild("steps", ImVec2(width, height));
        std::optional<std::size_t> chosen;
        for (std::size_t i = 0; i < historyTexts_.size(); ++i) {
            const bool current = i == history_.current();
            ImGui::PushID(static_cast<int>(i));
            ImGui::PushStyleColor(ImGuiCol_Text, i > history_.current() ? theme_.previewText : theme_.titleText);
            const std::string text = ellipsizeEnd(historyTexts_[i], ImGui::GetFontSize(), width - 24.0f * scale_);
            if (ImGui::Selectable(text.c_str(), current, ImGuiSelectableFlags_NoAutoClosePopups))
                chosen = i;
            ImGui::PopStyleColor();
            ImGui::PopID();
            if (opened && current)
                ImGui::SetScrollHereY();
        }
        ImGui::EndChild();
        if (chosen)
            goToStep(*chosen);
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void Editor::drawSlowNodes(ImVec2 corner)
{
    if (std::exchange(openSlowNodes_, false))
        ImGui::OpenPopup("slow_nodes");
    ImGui::SetNextWindowPos(corner, ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * scale_, 10.0f * scale_));
    if (ImGui::BeginPopup("slow_nodes")) {
        std::vector<std::pair<double, NodeId>> slow;
        for (const auto& [id, node] : graph_.nodes())
            if (node->took() >= 0.1)
                slow.emplace_back(node->took(), id);
        std::sort(slow.rbegin(), slow.rend());
        ImGui::TextDisabled("SLOWEST NODES");
        if (slow.empty())
            ImGui::TextUnformatted("Every node took less than 0.1 ms");
        const float width = 300.0f * scale_;
        for (std::size_t i = 0; i < std::min<std::size_t>(slow.size(), 10); ++i) {
            const auto [took, id] = slow[i];
            const std::string time = timeText(took);
            const float timeWidth = ImGui::CalcTextSize(time.c_str()).x;
            ImGui::PushID(id);
            if (ImGui::Selectable(ellipsizeEnd(titleOf(id), ImGui::GetFontSize(), width - timeWidth - 16.0f * scale_).c_str(), false, 0,
                                  ImVec2(width, 0)))
                goTo(id);
            ImGui::SameLine(ImGui::GetStyle().WindowPadding.x + width - timeWidth);
            ImGui::TextDisabled("%s", time.c_str());
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void Editor::showShortcuts()
{
    settingsPage_ = shortcutsPage;
    openSettings_ = true;
}

void Editor::drawSettings()
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 size(std::min(640.0f * scale_, viewport->WorkSize.x * 0.95f),
                      std::min(440.0f * scale_, viewport->WorkSize.y * 0.95f));
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 14.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale_);
    bool open = true;
    if (ImGui::BeginPopupModal("Settings", &open,
                               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
        const bool outside = ImGui::IsMouseClicked(ImGuiMouseButton_Left)
                             && !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows
                                                      | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        if (outside || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();

        // Danh mục bên trái, nội dung bên phải.
        constexpr const char* pages[] = {"Theme", "Wires", "Display", "Python", "Shortcuts"};
        ImGui::BeginChild("pages", ImVec2(140.0f * scale_, 0));
        for (int i = 0; i < static_cast<int>(std::size(pages)); ++i)
            if (pageButton(theme_, pages[i], settingsPage_ == i, scale_))
                settingsPage_ = i;
        ImGui::EndChild();
        ImGui::SameLine();

        ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
        bool changed = false;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const ImVec2 cardSize((ImGui::GetContentRegionAvail().x - spacing) * 0.5f, 92.0f * scale_);
        if (settingsPage_ == 0) {
            ImGui::TextDisabled("THEME");
            for (int i = 0; i < static_cast<int>(std::size(themes)); ++i) {
                if (i % 2 == 1)
                    ImGui::SameLine();
                const auto id = static_cast<ThemeId>(i);
                if (themeCard(theme_, themes[i], settings_.theme == id, cardSize, scale_)) {
                    settings_.theme = id;
                    applyTheme();
                    changed = true;
                }
            }
        } else if (settingsPage_ == 1) {
            ImGui::TextDisabled("WIRE STYLE");
            for (int i = 0; i < 4; ++i) {
                if (i % 2 == 1)
                    ImGui::SameLine();
                const auto style = static_cast<WireStyle>(i);
                if (wireCard(theme_, style, settings_.wire == style, cardSize, scale_)) {
                    settings_.wire = style;
                    changed = true;
                }
            }
            ImGui::Spacing();
            ImGui::TextDisabled("DATA FLOW ON WIRES");
            int flow = static_cast<int>(settings_.flow);
            for (int i = 0; i < 3; ++i)
                changed |= ImGui::RadioButton(flowNames[i], &flow, i);
            settings_.flow = static_cast<FlowMode>(flow);
            changed |= toggleSwitch("Show values on wires", &settings_.wireValues);
            ImGui::Spacing();
            ImGui::TextDisabled("DRAGGING NODES");
            changed |= toggleSwitch("Insert a node dropped on a wire", &settings_.insertOnWire);
            changed |= toggleSwitch("Snap to line up with other nodes", &settings_.snapNodes);
        } else if (settingsPage_ == 2) {
            ImGui::TextDisabled("INTERFACE SIZE");
            ImGui::SetNextItemWidth(120.0f * scale_);
            if (ImGui::BeginCombo("##size", (std::to_string(settings_.size) + "%").c_str())) {
                for (const int size : interfaceSizes)
                    if (ImGui::Selectable((std::to_string(size) + "%").c_str(), size == settings_.size)) {
                        settings_.size = size;
                        changed = true;
                    }
                ImGui::EndCombo();
            }
            ImGui::Spacing();
            ImGui::TextDisabled("FOOTER");
            changed |= toggleSwitch("Show FPS", &settings_.showFps);
            ImGui::Spacing();
            ImGui::TextDisabled("CANVAS");
            changed |= toggleSwitch("Show minimap", &settings_.showMinimap);
        } else if (settingsPage_ == 3) {
            drawPythonSettings();
        } else {
            drawShortcuts(scale_);
        }
        if (changed)
            storeSettings();
        ImGui::EndChild();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}

// Hỏi trước khi New, Open hoặc đóng app: thay đổi chưa lưu, và cách hiện dây của project sắp mở.
void Editor::drawProjectPrompt()
{
    if (!pending_ || savingPending_)
        return;
    if (!needsPrompt()) {
        finishPending();
        return;
    }
    constexpr const char* title = "Project";
    if (!ImGui::IsPopupOpen(title))
        ImGui::OpenPopup(title);

    enum { Wait, Save, Continue, Cancel } answer = Wait;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 14.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale_);
    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const bool unsaved = isModified();
        if (unsaved)
            ImGui::Text("Save changes to \"%s\"?", projectName().c_str());
        if (pendingProject_ && otherWires(*pendingProject_)) {
            if (unsaved)
                ImGui::Spacing();
            ImGui::TextUnformatted("The project to open was saved with other wire settings:");
            ImGui::TextDisabled("Wire style: %s.  Data flow: %s.", wireNames[static_cast<int>(pendingProject_->wires->style)],
                                flowNames[static_cast<int>(pendingProject_->wires->flow)]);
            ImGui::Checkbox("Use these settings", &importWires_);
        }
        ImGui::Spacing();
        const ImVec2 size(140.0f * scale_, 0);
        if (unsaved) {
            if (ImGui::Button("Save", size))
                answer = Save;
            ImGui::SameLine();
        }
        if (ImGui::Button(unsaved ? "Don't save" : "Open", size))
            answer = Continue;
        ImGui::SameLine();
        if (ImGui::Button("Cancel", size) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            answer = Cancel;
        if (answer != Wait)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);

    if (answer == Continue)
        finishPending();
    else if (answer == Cancel)
        cancelPending();
    else if (answer == Save)
        savePending();
}

// Hỏi trước khi thay hoặc xóa một nhóm trong thư viện, hoặc trước khi chạy code lạ.
void Editor::drawQuestion()
{
    if (!question_)
        return;
    const char* const title = question_->title;
    if (!ImGui::IsPopupOpen(title))
        ImGui::OpenPopup(title);
    std::function<void()> action;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 14.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale_);
    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(toUtf8(toBytes(question_->text)).c_str());
        ImGui::Spacing();
        const ImVec2 size(140.0f * scale_, 0);
        const bool yes = ImGui::Button(question_->button, size);
        ImGui::SameLine();
        if (yes || ImGui::Button(question_->no, size) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            if (yes)
                action = question_->action;
            question_.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
    if (action)
        action();
}

// Lần chạy trước bị tắt đột ngột khi còn thay đổi chưa lưu.
void Editor::drawRestorePrompt()
{
    if (leftDrafts_.empty() || pending_)
        return;
    constexpr const char* title = "Unsaved work";
    if (!ImGui::IsPopupOpen(title))
        ImGui::OpenPopup(title);

    enum { Wait, Restore, Later, Discard } answer = Wait;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 14.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale_);
    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const LeftDraft& draft = leftDrafts_.front();
        ImGui::TextUnformatted("XorBench did not close properly last time.");
        ImGui::Text("Restore unsaved changes to \"%s\" from %s?",
                    draft.name.empty() ? "Untitled" : toUtf8(toBytes(draft.name)).c_str(), draft.time.c_str());
        if (leftDrafts_.size() > 1)
            ImGui::TextDisabled("%zu more will be offered next time", leftDrafts_.size() - 1);
        ImGui::Spacing();
        const ImVec2 size(140.0f * scale_, 0);
        if (ImGui::Button("Restore", size))
            answer = Restore;
        ImGui::SameLine();
        if (ImGui::Button("Not now", size) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            answer = Later;
        ImGui::SameLine();
        if (ImGui::Button("Discard", size))
            answer = Discard;
        if (answer != Wait)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);

    if (answer == Restore) {
        restoreDraft();
    } else if (answer == Later) {
        leftDrafts_.clear();
    } else if (answer == Discard) {
        std::error_code ec;
        std::filesystem::remove(leftDrafts_.front().file, ec);
        leftDrafts_.erase(leftDrafts_.begin());
    }
}
