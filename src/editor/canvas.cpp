#include <algorithm>
#include <cfloat>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

#include "core/port_help.h"
#include "editor/canvas_overlay.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/group.h"

namespace {

void drawGrid(ImDrawList* draw, const Theme& theme, ImVec2 min, ImVec2 max, ImVec2 origin, float scale)
{
    draw->AddRectFilled(min, max, theme.canvasBg);
    float step = theme.gridSpacing * scale;
    while (step < 14.0f)  // thu nhỏ thì thưa lưới ra, tránh thành một mảng đặc
        step *= 2;
    // Đường lưới đầu tiên trong vùng nhìn thấy, tính theo gốc world.
    const float startX = origin.x + std::ceil((min.x - origin.x) / step) * step;
    const float startY = origin.y + std::ceil((min.y - origin.y) / step) * step;
    for (float x = startX; x < max.x; x += step)
        draw->AddLine(ImVec2(x, min.y), ImVec2(x, max.y), theme.gridLine);
    for (float y = startY; y < max.y; y += step)
        draw->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), theme.gridLine);
}

void drawWire(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, ImU32 color, float scale,
              bool glow = false)
{
    std::vector<ImVec2> points;
    for (const WirePoint p : path)
        points.emplace_back(p.x, p.y);
    const float thickness = theme.wireThickness * scale;
    if (glow)
        draw->AddPolyline(points.data(), static_cast<int>(points.size()), withAlpha(color, 60), thickness * 3.5f);
    draw->AddPolyline(points.data(), static_cast<int>(points.size()), color, glow ? thickness * 1.3f : thickness);
}

// Một chấm sáng tại vị trí t (0 = output, 1 = input) trên dây.
void drawFlowDot(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, float t, ImU32 color,
                 float scale, bool faded)
{
    const WirePoint at = wirePointAt(path, t);
    draw->AddCircleFilled(ImVec2(at.x, at.y), 7.0f * scale, withAlpha(color, faded ? 15 : 70));
    draw->AddCircleFilled(ImVec2(at.x, at.y), 3.0f * scale, withAlpha(theme.titleText, faded ? 60 : 255));
}

}  // namespace

void Editor::drawCanvas()
{
    // Lấy theo cửa sổ chứ không theo cursor: vị trí cuộn của ImGui không được ảnh hưởng tới canvas.
    const ImVec2 canvasMin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    canvasSize_ = size;
    // Ghi chú luôn nằm dưới các node khác.
    std::stable_partition(placed_.begin(), placed_.end(), [this](const Placed& p) { return isNote(p.id); });
    const bool empty = std::none_of(placed_.begin(), placed_.end(), [this](const Placed& p) { return shown(p); });
    const bool wasPanning = panning_;
    if (panning_) {
        const ImVec2 moved = ImGui::GetIO().MouseDelta;
        pan_ = offset(pan_, moved.x / worldScale(), moved.y / worldScale());
        panning_ = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    }
    const ImVec2 mousePos = ImGui::GetMousePos();
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    const Box minimap = minimapBox(theme_, canvasMin, size, scale_);
    const bool overMinimap = settings_.showMinimap && !empty && minimap.contains(mousePos);
    const float wheel = ImGui::GetIO().MouseWheel;
    if (wheel != 0 && hovered && !overMinimap)
        setZoom(zoom_ * std::pow(1.1f, wheel), offset(mousePos, -canvasMin.x, -canvasMin.y));
    const ImVec2 origin = offset(canvasMin, pan_.x * worldScale(), pan_.y * worldScale());
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const auto toScreen = [&](ImVec2 world) { return offset(origin, world.x * worldScale(), world.y * worldScale()); };

    // Nhận node kéo thả từ thư viện.
    ImGui::SetCursorScreenPos(canvasMin);
    ImGui::Dummy(size);
    if (ImGui::BeginDragDropTarget()) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const ImVec2 pos((mouse.x - origin.x) / worldScale() - theme_.nodeWidth * 0.5f,
                         (mouse.y - origin.y) / worldScale() - theme_.headerHeight * 0.5f);
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("XB_NODE_TYPE"))
        {
            addNode(*static_cast<const int*>(payload->Data), pos, search_);
            dropped_ = placed_.back().id;
        }
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("XB_GROUP"))
            insertGroup(savedGroups_[static_cast<std::size_t>(*static_cast<const int*>(payload->Data))].file, pos);
        ImGui::EndDragDropTarget();
    }

    const ImVec2 pointer = hovered ? mousePos : offset(canvasMin, size.x * 0.5f, size.y * 0.5f);
    pointer_ = ImVec2((pointer.x - origin.x) / worldScale(), (pointer.y - origin.y) / worldScale());

    if (!droppedFiles_.empty())
        addFiles(std::exchange(droppedFiles_, {}));

    const Box panelButton = panelButtonBox(canvasMin, size, false, scale_);
    const Box libraryButton = panelButtonBox(canvasMin, size, true, scale_);
    const Box zoomBar = zoomBarBox(theme_, canvasMin, size, scale_, settings_.showMinimap);
    const bool clicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool overPanelButton = !selection_.empty() && panelButton.contains(mousePos);
    const bool overZoomBar = zoomBar.contains(mousePos);
    const bool overLibraryButton = libraryButton.contains(mousePos);
    // Khung ghim cũng tự xử lý click của nó như đường dẫn nhóm.
    const ImVec2 watchedCorner(canvasMin.x + 14.0f * scale_, canvasMin.y + size.y - 14.0f * scale_);
    const bool overPath = overGroupPath(canvasMin, mousePos)
                          || Box{offset(watchedCorner, 0, -watchedSize_.y), offset(watchedCorner, watchedSize_.x, 0)}.contains(mousePos);
    const bool panReady = hovered && !ImGui::GetIO().WantTextInput && ImGui::IsKeyDown(ImGuiKey_Space);

    if (panReady || wasPanning)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (clicked) {
        if (panReady)
            panning_ = true;
        else if (overPanelButton)
            propertiesCollapsed_ = !propertiesCollapsed_;
        else if (overLibraryButton)
            toggleLibrary();
        else if (overZoomBar) {
            const int part = zoomBarPart(zoomBar, mousePos);
            setZoom(part == 0 ? zoom_ / 1.2f : part == 2 ? zoom_ * 1.2f : 1.0f, ImVec2(size.x * 0.5f, size.y * 0.5f));
        }
        else if (!overMinimap && !overPath)  // minimap và đường dẫn nhóm tự xử lý click của chúng
            handleCanvasClick(origin);
    }

    // Click phải được xử lý ở frame sau: bỏ focus trước để ô đang nhập trong panel kịp ghi giá trị.
    if (contextClick_) {
        contextClick_ = false;
        handleContextClick(origin);
    } else if (hovered && !overPanelButton && !overLibraryButton && !overMinimap && !overZoomBar && !overPath
               && ImGui::IsMouseClicked(ImGuiMouseButton_Right)
               && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        ImGui::SetWindowFocus();
        contextClick_ = true;
    }

    guides_.clear();
    if (dragNode_ != 0) {
        moveSelected(origin);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            // Click mà không kéo vào một node trong nhóm: chỉ còn chọn node đó.
            const ImVec2 moved = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
            if (moved.x == 0 && moved.y == 0)
                selection_ = {dragNode_};
            else if (selection_.size() == 1)
                dropped_ = dragNode_;
            dragNode_ = 0;
        }
    }
    if (resizeNote_ != 0)
        resizeNote(origin);
    if (resizeNode_ != 0)
        resizeNode(origin);
    if (wireDrag_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        finishWireDrag(origin);

    drawGrid(draw, theme_, canvasMin, offset(canvasMin, size.x, size.y), origin, worldScale());
    if (empty)
        draw->AddText(offset(canvasMin, 36.0f * scale_, 28.0f * scale_), theme_.previewText,
                      "Drag a node from the left panel, or right-click here");

    std::map<NodeId, NodeView> views;
    std::map<NodeId, NodeLayout> layouts;
    for (const Placed& p : placed_) {
        if (!shown(p))
            continue;
        views.emplace(p.id, viewOf(p, false));
        layouts.emplace(p.id, layoutNode(views.at(p.id), theme_, toScreen(p.pos), worldScale()));
    }

    // Vùng khoanh chọn: mọi node chạm vào vùng đều được chọn.
    Box marquee{};
    if (marquee_) {
        const ImVec2 start = toScreen(*marquee_);
        const ImVec2 mouse = ImGui::GetMousePos();
        marquee = {ImVec2(std::min(start.x, mouse.x), std::min(start.y, mouse.y)),
                   ImVec2(std::max(start.x, mouse.x), std::max(start.y, mouse.y))};
        selection_.clear();
        for (const auto& [id, layout] : layouts) {
            // Khoanh các node bên trong một ghi chú lớn thì không chọn cả ghi chú.
            const bool whole = marquee.contains(layout.frame.min) && marquee.contains(layout.frame.max);
            if (isNote(id) && !whole)
                continue;
            if (layout.frame.min.x < marquee.max.x && layout.frame.max.x > marquee.min.x
                && layout.frame.min.y < marquee.max.y && layout.frame.max.y > marquee.min.y)
                selection_.insert(id);
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            marquee_.reset();
    }

    LinkEnds ends;
    for (const Link& link : graph_.links()) {
        const auto box = layouts.find(boxOf(graph_, placed_, link.from, false));
        if (box == layouts.end())  // ở nhóm khác
            continue;
        const NodeLayout& source = box->second;
        const NodeLayout& dest = layouts.at(boxOf(graph_, placed_, link.to, true));
        const ImVec2 from = portPos(source, false, link.fromPort);
        const ImVec2 to = portPos(dest, true, link.toPort);
        const float lane = static_cast<float>(link.toPort) + static_cast<float>(link.fromPort) * 0.5f;
        ends[{link.to, link.toPort}] = {{from.x, from.y},       {to.x, to.y},         source.frame.min.y,
                                        source.frame.max.y,     dest.frame.min.y,     dest.frame.max.y,
                                        lane};
    }
    for (const Placed& p : placed_) {
        if (!shown(p) || !isNote(p.id))
            continue;
        const NodeLayout& layout = layouts.at(p.id);
        drawNote(draw, theme_, views.at(p.id).node, layout, selection_.contains(p.id), worldScale());
        if (resizeNote_ == p.id || (hovered && dragNode_ == 0 && layout.action.contains(mousePos)))
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
    }

    // Port nằm dưới chuột, của node trên cùng.
    const bool pointing = hovered && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !panReady && !overMinimap && !overPath && !overZoomBar
                          && !overPanelButton && !overLibraryButton;
    std::optional<PortHover> under;
    for (auto p = placed_.rbegin(); pointing && !under && p != placed_.rend(); ++p) {
        if (!shown(*p) || isNote(p->id))
            continue;
        for (const bool input : {true, false})
            if (const int port = portAt(views.at(p->id), layouts.at(p->id), theme_, worldScale(), input, mousePos); port >= 0)
                under = PortHover{p->id, input, port, ImGui::GetTime()};
        if (layouts.at(p->id).frame.contains(mousePos))
            break;
    }
    if (under && portHover_ && under->node == portHover_->node && under->input == portHover_->input && under->port == portHover_->port)
        under->since = portHover_->since;
    portHover_ = under;
    if (portHover_ && ImGui::GetTime() - portHover_->since > 0.3)
        drawPortTooltip(*portHover_);

    // Dây sẽ nhận node đang kéo, hoặc dây nằm dưới chuột.
    std::optional<Link> lit;
    wireUnder_.reset();
    const ImVec2 dragged = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
    const bool moving = settings_.insertOnWire && dragNode_ != 0 && selection_.size() == 1 && (dragged.x != 0 || dragged.y != 0);
    if (!settings_.insertOnWire || !layouts.contains(dropped_) || isNote(dropped_))
        dropped_ = 0;
    if (const NodeId id = moving ? dragNode_ : dropped_; layouts.contains(id) && !isNote(id)) {
        const Box& frame = layouts.at(id).frame;
        const ImVec2 center((frame.min.x + frame.max.x) * 0.5f, (frame.min.y + frame.max.y) * 0.5f);
        lit = linkNear(ends, center, std::min(frame.max.x - frame.min.x, frame.max.y - frame.min.y) * 0.5f);
        if (lit && !insertPorts(id, *lit))
            lit.reset();
    } else if (pointing && !portHover_
               && std::none_of(layouts.begin(), layouts.end(),
                               [&](const auto& item) { return !isNote(item.first) && item.second.frame.contains(mousePos); })) {
        lit = linkNear(ends, mousePos, 6.0f * scale_);
        if (lit)
            drawLinkTooltip(*lit);
        wireUnder_ = lit;
    } else {
        lit = menuWire_ ? menuWire_ : addInto_;
    }
    drawLinks(ends, lit);
    if (const NodeId id = std::exchange(dropped_, 0); id != 0 && lit) {
        insertInto(id, *lit);
    }

    // Phần ngoài màn hình không cần vẽ; lề chừa cho bóng và port.
    const Box screen{canvasMin, offset(canvasMin, size.x, size.y)};
    const std::optional<PortRef> target = wireDrag_ ? wireTarget(origin) : std::nullopt;
    for (const Placed& p : placed_) {
        if (!shown(p) || isNote(p.id))
            continue;
        NodeView& view = views.at(p.id);
        const Node& node = view.node;
        const NodeLayout& layout = layouts.at(p.id);
        if (!screen.touches(layout.frame, 16.0f * worldScale()) && textEdit_ != p.id && rename_ != p.id)
            continue;
        if (view.kind.empty())  // node đã đặt tên thì không cần
            view.purpose = purposeOf(graph_, p.id);
        const NodeState state{
            theme_.accent(p.type),
            types_[p.type].icon,
            selection_.contains(p.id),
            textEdit_ == p.id,
            hovered && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && layout.frame.contains(mousePos),
            hex_.node == p.id && graph_.linkTo(p.id, hex_.input) == nullptr ? &hex_.cursor : nullptr,
        };
        drawNode(draw, theme_, graph_, view, layout, state, worldScale());

        if (resizeNode_ == p.id
            || (state.hovered && layout.edge.contains(mousePos) && portAt(view, layout, theme_, worldScale(), false, mousePos) < 0))
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);

        // Port nhận được dây đang kéo sáng dần khi chuột lại gần, sáng nhất khi dây đã hút vào.
        if (wireDrag_ && !view.shape.collapsed) {
            const bool isInput = !wireDrag_->fromInput;
            const NodeId owner = isInput ? view.inputId : view.outputId;
            for (int i = 0; i < portCount(view, isInput); ++i) {
                const ImVec2 c = portPos(layout, isInput, i);
                const float near = 1.0f - distance(c, mousePos) / (theme_.glowRadius * std::max(scale_, worldScale()));
                if (near <= 0.0f || !acceptsWire(owner, i))
                    continue;
                const bool snapped = target && target->node == owner && target->port == i;
                drawPortGlow(draw, theme_, c, portType(view, isInput, i),
                             snapped ? 1.0f : near * 0.7f, worldScale());
            }
        }

        if (rename_ == p.id)
            drawRename(view, layout);
        if (textEdit_ != p.id)
            continue;
        if (graph_.linkTo(p.id, 0) != nullptr || view.shape.collapsed) {
            textEdit_ = 0;
            continue;
        }
        std::string text = toString(node.inputs()[0].local);
        ImGui::SetCursorScreenPos(layout.body.min);
        ImGui::PushID(p.id);
        ImGui::PushFont(nullptr, theme_.textSize * zoom_);
        const ImVec2 framePadding = ImGui::GetStyle().FramePadding;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(framePadding.x * zoom_, framePadding.y * zoom_));
        if (textFocus_) {
            ImGui::SetKeyboardFocusHere();
            textFocus_ = false;
        }
        const ImVec2 box(layout.body.max.x - layout.body.min.x, layout.body.max.y - layout.body.min.y);
        if (textBox("##inline", &text, box))
            graph_.find(p.id)->setLocal(0, toBytes(text));
        if (ImGui::IsItemDeactivated())
            textEdit_ = 0;
        ImGui::PopStyleVar();
        ImGui::PopFont();
        ImGui::PopID();
    }

    for (const auto& [a, b] : guides_)
        draw->AddLine(toScreen(a), toScreen(b), withAlpha(theme_.borderSelected, 160), scale_);

    if (marquee_) {
        draw->AddRectFilled(marquee.min, marquee.max, withAlpha(theme_.borderSelected, 30));
        draw->AddRect(marquee.min, marquee.max, theme_.borderSelected, 0.0f, scale_);
    }

    // Dây đang kéo hoặc đang chờ chọn node, vẽ trên cùng.
    if (addWire_ && (graph_.find(addWire_->node) == nullptr || !layouts.contains(boxOf(graph_, placed_, addWire_->node, addWire_->fromInput))))
        addWire_.reset();  // node đã bị xóa khi menu còn mở
    if (const std::optional<WireDrag>& wire = wireDrag_ ? wireDrag_ : addWire_) {
        const Node& node = *graph_.find(wire->node);
        const bool fromInput = wire->fromInput;
        const NodeLayout& holder = layouts.at(boxOf(graph_, placed_, wire->node, fromInput));
        const NodeLayout* taker = target ? &layouts.at(boxOf(graph_, placed_, target->node, !fromInput)) : nullptr;
        const ImVec2 anchor = portPos(holder, fromInput, wire->port);
        const ImVec2 end =
            taker != nullptr ? portPos(*taker, !fromInput, target->port) : wireDrag_ ? mousePos : toScreen(addPos_);
        const ValueType type =
            fromInput ? node.inputs()[wire->port].type : node.outputs()[wire->port].type;
        // Đầu chưa gắn vào node nào thì coi như một node cao bằng 0.
        const Box held = holder.frame;
        const Box other = taker != nullptr ? taker->frame : Box{end, end};
        const Box& source = fromInput ? other : held;
        const Box& dest = fromInput ? held : other;
        const ImVec2 from = fromInput ? end : anchor;
        const ImVec2 to = fromInput ? anchor : end;
        const WireEnds ends{{from.x, from.y}, {to.x, to.y}, source.min.y, source.max.y, dest.min.y, dest.max.y};
        drawWire(draw, theme_, wirePath(settings_.wire, ends, worldScale()), theme_.portColor(type), worldScale());
    }

    if (settings_.showMinimap && !empty)
    {
        std::map<NodeId, ImVec2> sizes;
        for (const auto& [id, layout] : layouts)
            sizes[id] = ImVec2((layout.frame.max.x - layout.frame.min.x) / worldScale(),
                               (layout.frame.max.y - layout.frame.min.y) / worldScale());
        drawMinimap(canvasMin, size, sizes);
    }
    if (!selection_.empty())
        drawPanelButton(draw, theme_, panelButton, false, !propertiesCollapsed_, scale_);
    drawPanelButton(draw, theme_, libraryButton, true, !libraryCollapsed_, scale_);
    drawZoomBar(draw, theme_, zoomBar, zoom_, scale_);

    drawGroupPath(canvasMin);
    drawNotice(canvasMin, size);
    drawWatched(canvasMin, size);

    // Các menu ở sau cùng, vì có thể thêm, xóa hoặc thay toàn bộ node.
    drawContextMenu();
    drawWireMenu();
    drawPortMenu();
    drawAddMenu();
}

// Ô nhập tên nằm ngay trên tiêu đề. Để trống thì node trở lại tiêu đề mặc định.
void Editor::drawRename(const NodeView& view, const NodeLayout& layout)
{
    const float scale = worldScale();
    const float header = theme_.headerHeight * scale;
    std::string name = view.node.name();
    ImGui::PushID(view.id);
    ImGui::PushFont(nullptr, theme_.titleSize * zoom_);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * scale, 2.0f * scale));
    ImGui::SetCursorScreenPos(ImVec2(layout.frame.min.x + 30.0f * scale, layout.frame.min.y + (header - ImGui::GetFrameHeight()) * 0.5f));
    ImGui::SetNextItemWidth(layout.frame.max.x - layout.frame.min.x - 36.0f * scale);
    if (std::exchange(renameFocus_, false))
        ImGui::SetKeyboardFocusHere();
    if (ImGui::InputTextWithHint("##rename", view.node.label().c_str(), &name, ImGuiInputTextFlags_AutoSelectAll))
        graph_.find(view.id)->setName(name);
    if (ImGui::IsItemDeactivated())
        rename_ = 0;
    ImGui::PopStyleVar();
    ImGui::PopFont();
    ImGui::PopID();
}

// Dữ liệu đang đi trên dây.
void Editor::drawLinkTooltip(const Link& link)
{
    const Node& source = *graph_.find(link.from);
    const Node& target = *graph_.find(link.to);
    const OutputPort& output = source.outputs()[link.fromPort];
    const auto label = [this](NodeId id, bool input) {
        const Node& box = *graph_.find(boxOf(graph_, placed_, id, input));
        return box.name().empty() ? box.label() : box.name();
    };
    if (!ImGui::BeginTooltip())
        return;
    ImGui::Text("%s, %s", label(link.from, false).c_str(), output.shownName().c_str());
    ImGui::Text("to %s, %s", label(link.to, true).c_str(), target.inputs()[link.toPort].shownName().c_str());
    drawValue(output.type, source.outputValue(link.fromPort), source.outputState(link.fromPort));
    ImGui::EndTooltip();
}

// Tên, kiểu, công dụng và giá trị hiện tại của một port.
void Editor::drawPortTooltip(const PortHover& hover)
{
    const NodeView view = viewOf(placedOf(hover.node));
    const Node& node = hover.input ? view.in : view.out;
    const NodeId id = hover.input ? view.inputId : view.outputId;
    const std::string& name = hover.input ? node.inputs()[hover.port].name : node.outputs()[hover.port].name;
    const std::string& shown = hover.input ? node.inputs()[hover.port].shownName() : node.outputs()[hover.port].shownName();
    const ValueType type = portType(view, hover.input, hover.port);
    if (!ImGui::BeginTooltip())
        return;
    const char* kind = type == ValueType::Bytes  ? "bytes"
                       : type == ValueType::Text ? "text"
                       : type == ValueType::Bool ? "true or false"
                       : type == ValueType::Number ? "number"
                                                   : "any type";
    ImGui::Text("%s, %s", shown.c_str(), kind);
    if (const char* help = node.groupRole() == GroupRole::None ? portHelp(name, hover.input) : nullptr) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24);
        ImGui::TextUnformatted(help);
        ImGui::PopTextWrapPos();
    }
    if (!hover.input) {
        drawValue(type, node.outputValue(hover.port), node.outputState(hover.port));
    } else if (const Link* link = graph_.linkTo(id, hover.port)) {
        drawValue(type, node.inputValue(hover.port), graph_.find(link->from)->outputState(link->fromPort));
    } else if (node.inputValue(hover.port).empty()) {
        ImGui::TextDisabled("Not connected");
    } else {
        drawValue(type, node.inputValue(hover.port), OutputState::Ready);
    }
    ImGui::EndTooltip();
}

// Một ít dữ liệu đầu tiên, cho các chú thích.
void Editor::drawValue(ValueType type, const Bytes& data, OutputState state)
{
    ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
    if (state != OutputState::Ready) {
        ImGui::TextUnformatted(state == OutputState::Inactive ? "Not used by this branch" : "No data yet");
    } else if (isShort(type)) {
        ImGui::TextUnformatted(shortText(type, data).c_str());
    } else {
        ImGui::Text("%zu bytes", data.size());
        const std::size_t most = type == ValueType::Text ? 400 : 64;
        const Bytes first(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(std::min(data.size(), most)));
        std::string shown;
        if (type == ValueType::Text) {
            for (const std::string& line : wrapLines(toUtf8(first), ImGui::GetFontSize(), 380.0f * scale_, 6))
                shown += line + "\n";
        } else {
            for (std::size_t at = 0; at < first.size(); at += 16)
                shown += hexText(Bytes(first.begin() + static_cast<std::ptrdiff_t>(at),
                                       first.begin() + static_cast<std::ptrdiff_t>(std::min(at + 16, first.size()))), " ") + "\n";
            if (data.size() > most)
                shown += "...\n";
        }
        ImGui::PopStyleColor();
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.titleText);
        ImGui::TextUnformatted(shown.c_str());
    }
    ImGui::PopStyleColor();
}

// lit: dây cần làm nổi, ngoài dây của các node đang chọn.
void Editor::drawLinks(const LinkEnds& ends, const std::optional<Link>& lit)
{
    constexpr double pulseTime = 0.9;  // giây để một chấm đi hết dây khi dữ liệu đổi
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const double now = ImGui::GetTime();
    std::map<std::pair<NodeId, int>, Flow> flows;
    const Box screen{ImGui::GetWindowPos(), offset(ImGui::GetWindowPos(), canvasSize_.x, canvasSize_.y)};
    animating_ = false;
    // Giá trị vẽ sau mọi dây, để không dây nào cắt ngang chữ.
    struct Label {
        ImVec2 middle;
        std::string text;
        ImU32 color;
        int alpha;
    };
    std::vector<Label> labels;
    const float font = 11.0f * worldScale();

    // Đang chọn node thì dây của node sáng lên và nằm trên, các dây khác mờ đi.
    const auto focused = [&](const Link& l) { return l == lit || (!selection_.empty() && touches(l, selection_)); };
    std::vector<Link> links = graph_.links();
    std::erase_if(links, [&](const Link& l) { return !ends.contains({l.to, l.toPort}); });
    std::stable_partition(links.begin(), links.end(), [&](const Link& l) { return !focused(l); });

    // Chỉ chọn ghi chú thì không làm mờ dây.
    const bool focusing = std::any_of(selection_.begin(), selection_.end(), [this](NodeId id) { return !isNote(id); });

    for (const Link& link : links) {
        const bool glow = focused(link);
        const bool faded = focusing && !glow;
        const std::pair key(link.to, link.toPort);
        const Node& source = *graph_.find(link.from);
        const ImU32 color = theme_.portColor(source.outputs()[link.fromPort].type);
        const bool blocked = source.outputState(link.fromPort) != OutputState::Ready;
        const int alpha = blocked ? (glow ? 130 : faded ? 30 : 70) : faded ? 60 : 255;
        Flow flow{link.from, link.fromPort, source.revision(), now};
        const auto old = flows_.find(key);
        if (old != flows_.end() && old->second.from == flow.from && old->second.fromPort == flow.fromPort
            && old->second.revision == flow.revision)
            flow.start = old->second.start;
        flows.emplace(key, flow);

        const auto [corner, opposite] = wireBounds(ends.at(key), worldScale());
        if (!screen.touches({ImVec2(corner.x, corner.y), ImVec2(opposite.x, opposite.y)}, 10.0f * worldScale()))
            continue;
        const std::vector<WirePoint> path = wirePath(settings_.wire, ends.at(key), worldScale());
        Box around{ImVec2(path[0].x, path[0].y), ImVec2(path[0].x, path[0].y)};
        for (const WirePoint point : path)
            around = {ImVec2(std::min(around.min.x, point.x), std::min(around.min.y, point.y)),
                      ImVec2(std::max(around.max.x, point.x), std::max(around.max.y, point.y))};
        if (!screen.touches(around, 10.0f * worldScale()))
            continue;
        drawWire(draw, theme_, path, withAlpha(color, alpha), worldScale(), glow && !blocked);

        if (blocked || source.outputValue(link.fromPort).empty())
            continue;
        if (settings_.wireValues && font >= 6.0f) {
            // Dây ngắn thì chữ ngắn theo, ngắn quá thì thôi.
            const float room = std::min(wireLength(path) * 0.7f, 110.0f * worldScale());
            const ValueType type = source.outputs()[link.fromPort].type;
            const Bytes& data = source.outputValue(link.fromPort);
            const WirePoint middle = wirePointAt(path, 0.5f);
            if (room >= 24.0f * worldScale())
                labels.push_back({ImVec2(middle.x, middle.y), ellipsizeEnd(lineText(data, type), font, room),
                                  isShort(type) ? shortColor(theme_, type, data) : theme_.titleText, faded ? 90 : 255});
        }
        animating_ = animating_ || settings_.flow == FlowMode::Always
                     || (settings_.flow == FlowMode::OnChange && now - flow.start < pulseTime * 1.3);
        if (settings_.flow == FlowMode::OnChange) {
            for (int i = 0; i < 3; ++i) {
                const auto t = static_cast<float>((now - flow.start) / pulseTime - i * 0.12);
                if (t > 0.0f && t < 1.0f)
                    drawFlowDot(draw, theme_, path, t, color, worldScale(), faded);
            }
        } else if (settings_.flow == FlowMode::Always) {
            const int count = std::max(static_cast<int>(wireLength(path) / (90.0f * worldScale())), 1);
            const auto phase = static_cast<float>(std::fmod(now, 1.0));
            for (int i = 0; i < count; ++i)
                drawFlowDot(draw, theme_, path, (static_cast<float>(i) + phase) / static_cast<float>(count), color,
                            worldScale(), faded);
        }
    }
    for (const Label& label : labels) {
        const ImVec2 size = ImGui::GetFont()->CalcTextSizeA(font, FLT_MAX, 0.0f, label.text.c_str());
        const ImVec2 min = offset(label.middle, -size.x * 0.5f, -size.y * 0.5f);
        const ImVec2 pad(5.0f * worldScale(), 2.0f * worldScale());
        const ImVec2 corner = offset(min, -pad.x, -pad.y);
        const ImVec2 opposite = offset(min, size.x + pad.x, size.y + pad.y);
        draw->AddRectFilled(corner, opposite, withAlpha(theme_.panelBg, label.alpha), 4.0f * worldScale());
        draw->AddRect(corner, opposite, withAlpha(theme_.border, label.alpha), 4.0f * worldScale());
        draw->AddText(ImGui::GetFont(), font, min, withAlpha(label.color, label.alpha), label.text.c_str());
    }
    flows_ = std::move(flows);
}

// Đưa mọi node của nhóm đang mở vào tầm nhìn.
void Editor::fitView()
{
    ImVec4 world(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (const Placed& p : placed_) {
        if (!shown(p))
            continue;
        const ImVec2 extent = layoutNode(viewOf(p), theme_, ImVec2(0, 0), 1.0f).frame.max;
        world = ImVec4(std::min(world.x, p.pos.x), std::min(world.y, p.pos.y), std::max(world.z, p.pos.x + extent.x),
                       std::max(world.w, p.pos.y + extent.y));
    }
    if (world.x > world.z)
        return;
    constexpr float margin = 60.0f;
    const ImVec2 room(canvasSize_.x / scale_, canvasSize_.y / scale_);
    zoom_ = std::clamp(std::min(room.x / (world.z - world.x + margin * 2), room.y / (world.w - world.y + margin * 2)),
                       minZoom, 1.0f);
    pan_ = ImVec2((room.x / zoom_ - world.x - world.z) * 0.5f, (room.y / zoom_ - world.y - world.w) * 0.5f);
}
