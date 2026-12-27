#include <algorithm>
#include <cmath>
#include <utility>

#include "editor/node_view.h"
#include "editor/widgets.h"

// Click và kéo chuột trên canvas.

// Di chuyển cả nhóm đang chọn, giữ nguyên khoảng cách giữa các node.
void Editor::moveSelected(ImVec2 origin)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    ImVec2 delta;
    for (const Placed& p : placed_)
        if (p.id == dragNode_)
            delta = ImVec2((mouse.x - origin.x) / worldScale() - grab_.x - p.pos.x,
                           (mouse.y - origin.y) / worldScale() - grab_.y - p.pos.y);
    for (Placed& p : placed_)
        if (selection_.contains(p.id) || carried_.contains(p.id))
            p.pos = offset(p.pos, delta.x, delta.y);
}

// Kéo các node đang chọn, cầm ở id. Ghi chú kéo theo những gì nằm gọn trong nó.
void Editor::startDrag(NodeId id)
{
    dragNode_ = id;
    carried_.clear();
    const auto frameOf = [this](const Placed& p) { return layoutNode(viewOf(p), theme_, p.pos, 1.0f).frame; };
    for (const Placed& note : placed_) {
        if (!selection_.contains(note.id) || !isNote(note.id))
            continue;
        const Box area = frameOf(note);
        for (const Placed& p : placed_)
            if (shown(p) && area.contains(p.pos) && area.contains(frameOf(p).max))
                carried_.insert(p.id);
    }
}

void Editor::resizeNote(ImVec2 origin)
{
    Node* note = graph_.find(resizeNote_);
    if (note != nullptr) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const ImVec2 pos = placedOf(resizeNote_).pos;
        const float size[] = {(mouse.x - origin.x) / worldScale() + grab_.x - pos.x,
                              (mouse.y - origin.y) / worldScale() + grab_.y - pos.y};
        for (int i = 0; i < 2; ++i)
            note->setNumber(i, std::clamp<std::int64_t>(std::lround(size[i]), i == 0 ? 100 : 40, 20000));
    }
    if (note == nullptr || !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        resizeNote_ = 0;
}

// Click được xét từ node trên cùng xuống: port, rồi phần thân, rồi khung.
void Editor::handleCanvasClick(ImVec2 origin)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    for (int i = static_cast<int>(placed_.size()) - 1; i >= 0; --i) {
        const Placed placed = placed_[i];
        if (!shown(placed))
            continue;
        const NodeId id = placed.id;
        const NodeView view = viewOf(placed);
        const Node& node = view.node;
        const ImVec2 min = offset(origin, placed.pos.x * worldScale(), placed.pos.y * worldScale());
        const NodeLayout layout = layoutNode(view, theme_, min, worldScale());
        const int input = portAt(view, layout, theme_, worldScale(), true, mouse);
        const int output = portAt(view, layout, theme_, worldScale(), false, mouse);
        if (input < 0 && output < 0 && !grabbable(node, layout, mouse))
            continue;

        const bool inGroup = selection_.contains(id);
        const std::set<NodeId> group = std::exchange(selection_, {id});
        textEdit_ = 0;
        dialogMessage_.clear();
        std::rotate(placed_.begin() + i, placed_.begin() + i + 1, placed_.end());  // đưa lên trên cùng

        if (input >= 0) {
            // Kéo từ input đã nối = rút dây ra, đầu còn lại vẫn dính ở output.
            if (const Link* link = graph_.linkTo(view.inputId, input)) {
                wireDrag_ = WireDrag{link->from, link->fromPort, false, true};
                graph_.disconnect(view.inputId, input);
            } else {
                wireDrag_ = WireDrag{view.inputId, input, true};
            }
        } else if (output >= 0) {
            wireDrag_ = WireDrag{view.outputId, output, false};
        } else if (!view.action.empty() && layout.action.contains(mouse)) {
            if (view.canAct)
                runAction(id);
        } else if (node.body() == BodyKind::Group
                   && (layout.body.contains(mouse) || ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))) {
            openGroup_ = id;
        } else if (node.body() == BodyKind::Note && layout.action.contains(mouse)) {
            resizeNote_ = id;
            grab_ = ImVec2((layout.frame.max.x - mouse.x) / worldScale(), (layout.frame.max.y - mouse.y) / worldScale());
        } else if (node.body() == BodyKind::Path && layout.body.contains(mouse)
                   && graph_.linkTo(id, pathInput(node)) == nullptr) {
            openDialog(id, pathInput(node));
        } else if (node.body() == BodyKind::Text && layout.body.contains(mouse) && graph_.linkTo(id, 0) == nullptr) {
            textEdit_ = id;
            textFocus_ = true;
        } else if (const auto cell = node.body() == BodyKind::Hex && graph_.linkTo(id, 0) == nullptr
                                         ? hexCellAt(theme_, mouse, layout.body.min,
                                                     theme_.hexCellWidth * worldScale(), worldScale(), 0, nodeHexRows)
                                         : std::nullopt) {
            hex_ = {id, 0, {std::min(*cell, node.inputs()[0].local.size()), -1}, true};
        } else {
            if (inGroup)
                selection_ = group;  // kéo một node trong nhóm là kéo cả nhóm
            startDrag(id);
            grab_ = ImVec2((mouse.x - min.x) / worldScale(), (mouse.y - min.y) / worldScale());
        }
        return;
    }
    selection_.clear();
    textEdit_ = 0;
    marquee_ = ImVec2((mouse.x - origin.x) / worldScale(), (mouse.y - origin.y) / worldScale());
}

// Port này có nhận được đầu còn lại của dây đang kéo không.
bool Editor::acceptsWire(NodeId node, int port) const
{
    // Mặt ngoài của nhóm: port chưa nối vào đâu ở bên trong thì chưa có kiểu, chưa nhận dây.
    const Node& taker = *graph_.nodes().at(node);
    if (wireDrag_->fromInput ? taker.groupRole() == GroupRole::Outputs && taker.outputs()[port].type == ValueType::None
                             : taker.groupRole() == GroupRole::Inputs && taker.inputs()[port].type == ValueType::None)
        return false;
    return wireDrag_->fromInput ? graph_.canConnect(node, port, wireDrag_->node, wireDrag_->port)
                                : graph_.canConnect(wireDrag_->node, wireDrag_->port, node, port);
}

// Port hợp lệ gần chuột nhất trong khoảng hút, không tính port bị node khác che.
std::optional<Editor::PortRef> Editor::wireTarget(ImVec2 origin) const
{
    const ImVec2 mouse = ImGui::GetMousePos();
    const bool isInput = !wireDrag_->fromInput;
    // Khi thu nhỏ vẫn giữ khoảng hút như cũ trên màn hình để dễ nối.
    float best = theme_.snapRadius * std::max(scale_, worldScale());
    std::optional<PortRef> target;
    for (auto it = placed_.rbegin(); it != placed_.rend(); ++it) {
        if (!shown(*it))
            continue;
        const NodeView view = viewOf(*it);
        const NodeId owner = isInput ? view.inputId : view.outputId;
        const NodeLayout layout =
            layoutNode(view, theme_, offset(origin, it->pos.x * worldScale(), it->pos.y * worldScale()), worldScale());
        for (int i = 0; i < portCount(view, isInput); ++i) {
            const float d = distance(portPos(layout, isInput, i), mouse);
            if (d < best && acceptsWire(owner, i)) {
                best = d;
                target = PortRef{owner, i};
            }
        }
        if (layout.frame.contains(mouse))
            break;
    }
    return target;
}

// Thả dây ra chỗ trống: mở menu những node nối được với dây.
void Editor::offerNodes(ImVec2 origin)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    if (!ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)
        || distance(mouse, ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left]) < 30.0f * scale_)
        return;
    for (const Placed& p : placed_) {
        const ImVec2 min = offset(origin, p.pos.x * worldScale(), p.pos.y * worldScale());
        if (shown(p) && grabbable(*graph_.find(p.id), layoutNode(viewOf(p), theme_, min, worldScale()), mouse))
            return;
    }
    addWire_ = wireDrag_;
    addPorts_.clear();
    for (const NodeType& type : types_)
        addPorts_.push_back(type.group.empty() ? -1 : graph_.fittingPort(addWire_->node, addWire_->port, addWire_->fromInput, type.make()));
    addPos_ = ImVec2((mouse.x - origin.x) / worldScale(), (mouse.y - origin.y) / worldScale());
    ImGui::OpenPopup("add_menu");
}

// Dây gần một điểm nhất, trong khoảng radius pixel.
std::optional<Link> Editor::linkNear(const LinkEnds& ends, ImVec2 point, float radius) const
{
    std::optional<Link> nearest;
    for (const auto& [key, wire] : ends) {
        const float gap = wireGap(wirePath(settings_.wire, wire, worldScale()), {point.x, point.y});
        if (gap >= radius)
            continue;
        radius = gap;
        nearest = *graph_.linkTo(key.first, key.second);
    }
    return nearest;
}

// Input và output của node để chèn nó vào giữa dây; không có nếu node đã có dây hoặc không hợp kiểu.
std::optional<std::pair<int, int>> Editor::insertPorts(NodeId id, const Link& link) const
{
    const Placed& placed = placedOf(id);
    const NodeView view = viewOf(placed);
    if (view.node.groupRole() != GroupRole::None && view.node.groupRole() != GroupRole::Shell)
        return std::nullopt;
    if (std::any_of(graph_.links().begin(), graph_.links().end(), [&](const Link& l) { return touches(l, {id}); }))
        return std::nullopt;
    const std::pair ports(graph_.fittingPort(link.from, link.fromPort, false, view.inputId),
                          graph_.fittingPort(link.to, link.toPort, true, view.outputId));
    return ports.first < 0 || ports.second < 0 ? std::nullopt : std::optional(ports);
}

void Editor::finishWireDrag(ImVec2 origin)
{
    if (const auto target = wireTarget(origin)) {
        if (wireDrag_->fromInput)
            graph_.connect(target->node, target->port, wireDrag_->node, wireDrag_->port);
        else
            graph_.connect(wireDrag_->node, wireDrag_->port, target->node, target->port);
    } else if (!wireDrag_->pulled) {
        offerNodes(origin);
    }
    wireDrag_.reset();
}
