#include "editor/canvas_overlay.h"

#include <algorithm>
#include <cstdio>

#include "core/inspect.h"
#include "editor/widgets.h"
#include "project/group.h"

Box minimapBox(const Theme& theme, ImVec2 canvasMin, ImVec2 size, float scale)
{
    const float margin = 14.0f * scale;
    const ImVec2 max(canvasMin.x + size.x - margin, canvasMin.y + size.y - margin);
    return {offset(max, -theme.minimapWidth * scale, -theme.minimapHeight * scale), max};
}

Box zoomBarBox(const Theme& theme, ImVec2 canvasMin, ImVec2 size, float scale, bool minimap)
{
    const Box map = minimapBox(theme, canvasMin, size, scale);
    const ImVec2 max(map.max.x, minimap ? map.min.y - 8.0f * scale : map.max.y);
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

bool Editor::watchable(const NodeView& view, int port) const
{
    return port < portCount(view, false) && view.out.outputs()[static_cast<std::size_t>(port)].visible;
}

void Editor::toggleWatch(const PortRef& port)
{
    if (std::erase_if(watched_, [&](const PortRef& p) { return p.node == port.node && p.port == port.port; }) == 0)
        watched_.push_back(port);
}

// Mục ghim output trong menu của node; nhiều output thì là menu con.
void Editor::drawWatchMenu(NodeId id)
{
    const NodeView view = viewOf(placedOf(id));
    std::vector<int> ports;
    for (int i = 0; i < portCount(view, false); ++i)
        if (watchable(view, i))
            ports.push_back(i);
    if (ports.empty() || (ports.size() > 1 && !ImGui::BeginMenu("Watch")))
        return;
    for (const int port : ports) {
        const bool on = std::any_of(watched_.begin(), watched_.end(), [&](const PortRef& p) { return p.node == id && p.port == port; });
        const std::string& name = view.out.outputs()[static_cast<std::size_t>(port)].shownName();
        ImGui::PushID(port);
        if (ImGui::MenuItem(ports.size() == 1 ? "Watch" : name.c_str(), nullptr, on))
            toggleWatch({id, port});
        ImGui::PopID();
    }
    if (ports.size() > 1)
        ImGui::EndMenu();
}

std::vector<Editor::PortRef> Editor::watchedNow() const
{
    std::vector<PortRef> now;
    for (const PortRef& p : watched_)
        if (graph_.nodes().contains(p.node) && watchable(viewOf(placedOf(p.node)), p.port))
            now.push_back(p);
    return now;
}

// Khung ở góc dưới bên trái: giá trị hiện tại của các output được ghim, kể cả ở nhóm khác.
void Editor::drawWatched(ImVec2 canvasMin, ImVec2 size)
{
    const std::vector<PortRef> now = watchedNow();
    watchedSize_ = ImVec2(0, 0);
    if (now.empty())
        return;
    const float margin = 14.0f * scale_;
    const float pad = 10.0f * scale_;
    const float row = ImGui::GetTextLineHeight() + 8.0f * scale_;
    const float width = std::min(360.0f * scale_, size.x - margin * 2);
    watchedSize_ = ImVec2(width, row * static_cast<float>(now.size()) + pad);
    const ImVec2 min(canvasMin.x + margin, canvasMin.y + size.y - margin - watchedSize_.y);
    const ImVec2 mouse = ImGui::GetMousePos();
    const bool hovered = ImGui::IsWindowHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, offset(min, watchedSize_.x, watchedSize_.y), withAlpha(theme_.panelBg, 235), 6.0f * scale_);
    draw->AddRect(min, offset(min, watchedSize_.x, watchedSize_.y), theme_.border, 6.0f * scale_, scale_);

    const float font = ImGui::GetFontSize();
    const float cross = 22.0f * scale_;
    const float nameWidth = (width - pad * 2 - cross) * 0.5f;
    std::optional<PortRef> clicked;
    bool remove = false;
    for (std::size_t i = 0; i < now.size(); ++i) {
        const NodeView view = viewOf(placedOf(now[i].node));
        const OutputPort& output = view.out.outputs()[static_cast<std::size_t>(now[i].port)];
        const Bytes& data = view.out.outputValue(now[i].port);
        const OutputState state = view.out.outputState(now[i].port);
        const Box line{offset(min, 0, pad * 0.5f + row * static_cast<float>(i)), offset(min, width, pad * 0.5f + row * static_cast<float>(i + 1))};
        const bool over = hovered && line.contains(mouse);
        const bool overCross = over && mouse.x >= line.max.x - cross;
        if (over)
            draw->AddRectFilled(line.min, line.max, theme_.headerBg);

        std::string value;
        ImU32 color = theme_.titleText;
        if (state != OutputState::Ready) {
            value = state == OutputState::Inactive ? "not used" : "no data yet";
            color = theme_.previewText;
        } else if (isShort(output.type)) {
            value = shortText(output.type, data);
            color = shortColor(theme_, output.type, data);
        } else {
            const Bytes start(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(data.size(), 48)));
            value = output.type == ValueType::Text ? toUtf8(start) : hexText(start, " ");
            std::replace_if(value.begin(), value.end(), [](char c) { return c == '\n' || c == '\r' || c == '\t'; }, ' ');
            if (data.empty())
                value = "0 bytes";
        }
        const float y = line.min.y + (row - font) * 0.5f;
        const std::string name = titleOf(now[i].node) + ", " + output.shownName();
        draw->AddText(ImVec2(line.min.x + pad, y), theme_.labelText, ellipsizeEnd(name, font, nameWidth - pad).c_str());
        draw->AddText(ImVec2(line.min.x + pad + nameWidth, y), color, ellipsizeEnd(value, font, nameWidth).c_str());
        const ImVec2 c(line.max.x - cross * 0.5f, (line.min.y + line.max.y) * 0.5f);
        const float arm = 3.5f * scale_;
        const ImU32 mark = overCross ? theme_.titleText : theme_.previewText;
        draw->AddLine(offset(c, -arm, -arm), offset(c, arm, arm), mark, 1.5f * scale_);
        draw->AddLine(offset(c, -arm, arm), offset(c, arm, -arm), mark, 1.5f * scale_);

        if (!over || ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                clicked = now[i];
                remove = overCross;
            }
        } else if (ImGui::BeginTooltip()) {
            ImGui::TextUnformatted(overCross ? "Stop watching" : (name + "\nClick to go to this node").c_str());
            if (!overCross)
                drawValue(output.type, data, state);
            ImGui::EndTooltip();
        }
    }
    if (clicked && remove)
        std::erase_if(watched_, [&](const PortRef& p) { return p.node == clicked->node && p.port == clicked->port; });
    else if (clicked)
        goTo(clicked->node);
}
