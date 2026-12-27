#include "editor/canvas_overlay.h"

#include <algorithm>
#include <cstdio>

#include "editor/widgets.h"
#include "project/group.h"

Box minimapBox(const Theme& theme, ImVec2 canvasMin, ImVec2 size, float scale)
{
    const float margin = 14.0f * scale;
    const ImVec2 max(canvasMin.x + size.x - margin, canvasMin.y + size.y - margin);
    return {offset(max, -theme.minimapWidth * scale, -theme.minimapHeight * scale), max};
}

Box zoomBarBox(const Theme& theme, ImVec2 canvasMin, ImVec2 size, float scale)
{
    const Box map = minimapBox(theme, canvasMin, size, scale);
    const ImVec2 max(map.max.x, map.min.y - 8.0f * scale);
    return {offset(max, -112.0f * scale, -26.0f * scale), max};
}

int zoomBarPart(const Box& box, ImVec2 mouse)
{
    const float x = (mouse.x - box.min.x) / (box.max.x - box.min.x);
    return x < 0.25f ? 0 : x < 0.75f ? 1 : 2;
}

void drawZoomBar(ImDrawList* draw, const Theme& theme, const Box& box, float zoom, float scale)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    const int hovered = ImGui::IsWindowHovered() && box.contains(mouse) ? zoomBarPart(box, mouse) : -1;
    draw->AddRectFilled(box.min, box.max, withAlpha(theme.panelBg, 235), 6.0f * scale);
    draw->AddRect(box.min, box.max, theme.border, 6.0f * scale, scale);

    char percent[16];
    std::snprintf(percent, sizeof percent, "%.0f%%", zoom * 100.0f);
    const char* labels[] = {"-", percent, "+"};
    const float centers[] = {0.125f, 0.5f, 0.875f};
    for (int i = 0; i < 3; ++i) {
        const ImVec2 extent = ImGui::CalcTextSize(labels[i]);
        draw->AddText(ImVec2(box.min.x + (box.max.x - box.min.x) * centers[i] - extent.x * 0.5f,
                             (box.min.y + box.max.y - extent.y) * 0.5f),
                      hovered == i ? theme.borderSelected : theme.labelText, labels[i]);
    }
}

Box panelButtonBox(ImVec2 canvasMin, ImVec2 size, bool leftSide, float scale)
{
    const ImVec2 min(leftSide ? canvasMin.x : canvasMin.x + size.x - 20.0f * scale, canvasMin.y + 14.0f * scale);
    return {min, offset(min, 20.0f * scale, 44.0f * scale)};
}

void drawPanelButton(ImDrawList* draw, const Theme& theme, const Box& box, bool leftSide, bool open,
                     float scale)
{
    const bool hovered = ImGui::IsWindowHovered() && box.contains(ImGui::GetMousePos());
    const float rounding = theme.rounding * scale;
    const ImDrawFlags corners = leftSide ? ImDrawFlags_RoundCornersRight : ImDrawFlags_RoundCornersLeft;
    draw->AddRectFilled(box.min, box.max, hovered ? theme.headerBg : theme.panelBg, rounding, corners);
    draw->AddRect(box.min, box.max, hovered ? theme.borderSelected : theme.border, rounding, scale, corners);
    // Mũi tên chỉ hướng panel sẽ di chuyển khi bấm.
    const ImVec2 c((box.min.x + box.max.x) * 0.5f, (box.min.y + box.max.y) * 0.5f);
    const float dx = (open != leftSide ? 3.0f : -3.0f) * scale;
    const float dy = 5.0f * scale;
    const ImVec2 points[] = {offset(c, -dx, -dy), offset(c, dx, 0), offset(c, -dx, dy)};
    draw->AddPolyline(points, 3, theme.titleText, 2.0f * scale);
}

void Editor::drawNotice(ImVec2 canvasMin, ImVec2 size)
{
    if (ImGui::GetTime() >= noticeUntil_)
        return;
    const float pad = 10.0f * scale_;
    const float wrap = std::min(size.x * 0.6f, 520.0f * scale_);
    const ImVec2 extent = ImGui::CalcTextSize(notice_.c_str(), nullptr, false, wrap);
    const ImVec2 min(canvasMin.x + (size.x - extent.x) * 0.5f - pad, canvasMin.y + 14.0f * scale_);
    const ImVec2 max = offset(min, extent.x + pad * 2, extent.y + pad * 2);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, theme_.nodeBg, theme_.rounding * scale_);
    draw->AddRect(min, max, noticeFailed_ ? theme_.error : theme_.borderSelected, theme_.rounding * scale_, scale_);
    draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), offset(min, pad, pad),
                  noticeFailed_ ? theme_.errorText : theme_.titleText, notice_.c_str(), nullptr, wrap);
}

// sizes: kích thước world của các node đang hiện.
void Editor::drawMinimap(ImVec2 canvasMin, ImVec2 size, const std::map<NodeId, ImVec2>& sizes)
{
    const Box box = minimapBox(theme_, canvasMin, size, scale_);
    const ImVec2 view(size.x / worldScale(), size.y / worldScale());

    // Vùng world cần thể hiện: mọi node và phần canvas đang nhìn thấy.
    ImVec4 world(-pan_.x, -pan_.y, view.x - pan_.x, view.y - pan_.y);
    for (const Placed& p : placed_) {
        if (!shown(p))
            continue;
        const ImVec2 extent = sizes.at(p.id);
        world = ImVec4(std::min(world.x, p.pos.x), std::min(world.y, p.pos.y),
                       std::max(world.z, p.pos.x + extent.x), std::max(world.w, p.pos.y + extent.y));
    }

    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    const ImVec2 mouse = ImGui::GetMousePos();
    if (hovered && box.contains(mouse) && !panning_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        minimapDrag_ = world;
    if (minimapDrag_)
        world = *minimapDrag_;

    const float pad = 6.0f * scale_;
    const float ratio = std::min((box.max.x - box.min.x - pad * 2) / (world.z - world.x),
                                 (box.max.y - box.min.y - pad * 2) / (world.w - world.y));
    const ImVec2 base((box.min.x + box.max.x - (world.x + world.z) * ratio) * 0.5f,
                      (box.min.y + box.max.y - (world.y + world.w) * ratio) * 0.5f);
    const auto toMap = [&](float x, float y) { return offset(base, x * ratio, y * ratio); };

    if (minimapDrag_) {
        // Đưa điểm dưới chuột vào giữa canvas.
        pan_ = ImVec2(view.x * 0.5f - (mouse.x - base.x) / ratio, view.y * 0.5f - (mouse.y - base.y) / ratio);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            minimapDrag_.reset();
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float rounding = theme_.rounding * scale_;
    draw->AddRectFilled(box.min, box.max, withAlpha(theme_.panelBg, 235), rounding);
    draw->PushClipRect(box.min, box.max, true);
    for (const Placed& p : placed_) {
        if (!shown(p))
            continue;
        const ImVec2 extent = sizes.at(p.id);
        draw->AddRectFilled(toMap(p.pos.x, p.pos.y), toMap(p.pos.x + extent.x, p.pos.y + extent.y),
                            isNote(p.id) ? withAlpha(noteColor(theme_, *graph_.find(p.id)), 60)
                                         : withAlpha(theme_.accent(p.type), selection_.contains(p.id) ? 255 : 150),
                            2.0f * scale_);
    }
    const ImVec2 viewMin = toMap(-pan_.x, -pan_.y);
    const ImVec2 viewMax = toMap(view.x - pan_.x, view.y - pan_.y);
    draw->AddRectFilled(viewMin, viewMax, withAlpha(theme_.titleText, 14));
    draw->AddRect(viewMin, viewMax, theme_.labelText, 2.0f * scale_, scale_);
    draw->PopClipRect();
    draw->AddRect(box.min, box.max, theme_.border, rounding, scale_);
}

bool Editor::overGroupPath(ImVec2 canvasMin, ImVec2 mouse) const
{
    const ImVec2 min = offset(canvasMin, 14.0f * scale_, 12.0f * scale_);
    return view_ != 0 && Box{min, offset(min, groupPathSize_.x, groupPathSize_.y)}.contains(mouse);
}

// Đường dẫn "Project > nhóm > nhóm" ở góc trên bên trái khi đang mở một nhóm. Click để quay ra.
void Editor::drawGroupPath(ImVec2 canvasMin)
{
    if (view_ == 0)
        return;
    const ImVec2 min = offset(canvasMin, 14.0f * scale_, 12.0f * scale_);
    const ImVec2 pad(12.0f * scale_, 6.0f * scale_);
    const float height = ImGui::GetTextLineHeight() + pad.y * 2;
    const float arrow = 14.0f * scale_;
    std::vector<NodeId> path = groupPath();
    path.insert(path.begin(), 0);
    std::vector<std::string> names;
    float width = 0;
    for (const NodeId id : path) {
        names.push_back(ellipsizeEnd(id == 0 ? projectName() : graph_.find(id)->label(), ImGui::GetFontSize(), 180.0f * scale_));
        width += ImGui::CalcTextSize(names.back().c_str()).x + pad.x * 2 + (id == 0 ? 0.0f : arrow);
    }
    const float pathWidth = width;
    auto& out = static_cast<GroupEndNode&>(*graph_.find(endOf(graph_, placed_, view_, GroupRole::Outputs)));
    const std::int64_t rounds = out.viewable();
    // "loading" khi còn đang chạy tới vòng cần xem.
    const std::string count = out.viewWanted() != out.viewed().round ? "loading" : "of " + std::to_string(rounds);
    const float number = 80.0f * scale_;
    const float countWidth = std::max(ImGui::CalcTextSize("of 1000000").x, ImGui::CalcTextSize("loading").x);
    const float gap = 6.0f * scale_;
    const float label = ImGui::CalcTextSize("Round").x;
    if (rounds > 1)
        width += pad.x * 2 + label + number + countWidth + height * 2 + gap * 4;
    groupPathSize_ = ImVec2(width, height);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float rounding = theme_.rounding * scale_;
    draw->AddRectFilled(min, offset(min, width, height), theme_.panelBg, rounding);
    draw->AddRect(min, offset(min, width, height), theme_.border, rounding, scale_);
    const bool usable = ImGui::IsWindowHovered() && dragNode_ == 0 && !wireDrag_ && !marquee_;
    float x = min.x;
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (i > 0) {
            const ImVec2 c(x + arrow * 0.5f, min.y + height * 0.5f);
            const float h = 4.0f * scale_;
            const ImVec2 points[] = {offset(c, -h * 0.5f, -h), offset(c, h * 0.5f, 0), offset(c, -h * 0.5f, h)};
            draw->AddPolyline(points, 3, theme_.previewText, 1.5f * scale_);
            x += arrow;
        }
        const float part = ImGui::CalcTextSize(names[i].c_str()).x + pad.x * 2;
        const Box box{ImVec2(x, min.y), ImVec2(x + part, min.y + height)};
        const bool last = i + 1 == path.size();
        const bool hovered = !last && usable && box.contains(ImGui::GetMousePos());
        if (hovered)
            draw->AddRectFilled(box.min, box.max, theme_.headerBg, rounding);
        draw->AddText(ImVec2(x + pad.x, min.y + pad.y), last || hovered ? theme_.titleText : theme_.labelText, names[i].c_str());
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            openGroup_ = path[i];
        x += part;
    }
    if (rounds < 2)
        return;

    // Chọn vòng để xem dữ liệu bên trong nhóm.
    x = min.x + pathWidth;
    draw->AddLine(ImVec2(x, min.y), ImVec2(x, min.y + height), theme_.border, scale_);
    x += pad.x;
    draw->AddText(ImVec2(x, min.y + pad.y), theme_.labelText, "Round");
    x += label + gap;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(gap, pad.y));
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);  // giữ nút để đi nhanh
    ImGui::SetCursorScreenPos(ImVec2(x, min.y));
    if (ImGui::ArrowButton("##previous round", ImGuiDir_Left))
        out.view(out.viewWanted() - 1);
    x += height + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, min.y));
    ImGui::SetNextItemWidth(number);
    ImS64 shown = out.viewWanted() + 1;
    if (ImGui::InputScalar("##round", ImGuiDataType_S64, &shown))
        out.view(shown - 1);
    x += number + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, min.y));
    if (ImGui::ArrowButton("##next round", ImGuiDir_Right))
        out.view(out.viewWanted() + 1);
    x += height + gap;
    ImGui::PopItemFlag();
    ImGui::PopStyleVar();
    draw->AddText(ImVec2(x, min.y + pad.y), theme_.labelText, count.c_str());
}
