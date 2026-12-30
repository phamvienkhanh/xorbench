#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "editor/node_view.h"
#include "editor/widgets.h"
#include "project/arrange.h"
#include "project/group.h"

// Click và kéo chuột trên canvas.

// Di chuyển cả nhóm đang chọn, giữ nguyên khoảng cách giữa các node.
// Vị trí cho node đang kéo: gần thẳng hàng với một node khác thì hút vào. Ưu tiên làm thẳng dây đang nối.
ImVec2 Editor::snapped(const Placed& node, ImVec2 pos)
{
    const ImGuiIO& io = ImGui::GetIO();
    const bool dragging = io.MouseDragMaxDistanceSqr[0] >= io.MouseDragThreshold * io.MouseDragThreshold;
    if (!settings_.snapNodes || !dragging || isNote(node.id))
        return pos;
    const float reach = 6.0f * scale_ / worldScale();
    const auto width = [this](const Placed& p) { return std::max(theme_.nodeWidth, p.shape.width); };
    const auto still = [this](const Placed& p) { return shown(p) && !isNote(p.id) && !selection_.contains(p.id) && !carried_.contains(p.id); };
    float dx = reach;
    float dy = reach;
    const Placed* besideX = nullptr;
    const Placed* besideY = nullptr;
    bool rightEdge = false;
    float lineY = 0;

    const NodeLayout own = layoutNode(viewOf(node), theme_, pos, 1.0f);
    for (const Link& link : graph_.links()) {
        const NodeId from = boxOf(graph_, placed_, link.from, false);
        const NodeId to = boxOf(graph_, placed_, link.to, true);
        if ((from == node.id) == (to == node.id))
            continue;
        const Placed& other = placedOf(from == node.id ? to : from);
        if (!still(other))
            continue;
        const NodeLayout layout = layoutNode(viewOf(other), theme_, other.pos, 1.0f);
        const bool out = from == node.id;
        const float line = portPos(layout, out, out ? link.toPort : link.fromPort).y;
        const float d = line - portPos(own, !out, out ? link.fromPort : link.toPort).y;
        if (std::abs(d) < std::abs(dy)) {
            dy = d;
            besideY = &other;
            lineY = line;
        }
    }
    const bool straight = besideY != nullptr;
    // Chỉ xét những node đang nhìn thấy.
    const ImVec2 room(canvasSize_.x / worldScale(), canvasSize_.y / worldScale());
    const Box seen{ImVec2(-pan_.x, -pan_.y), ImVec2(room.x - pan_.x, room.y - pan_.y)};
    for (const Placed& p : placed_) {
        if (p.id == node.id || !seen.contains(p.pos) || !still(p))
            continue;
        if (const float d = p.pos.y - pos.y; !straight && std::abs(d) < std::abs(dy)) {
            dy = d;
            besideY = &p;
            lineY = p.pos.y;
        }
        for (const bool right : {false, true}) {
            const float d = p.pos.x - pos.x + (right ? width(p) - width(node) : 0.0f);
            if (std::abs(d) < std::abs(dx)) {
                dx = d;
                besideX = &p;
                rightEdge = right;
            }
        }
    }
    if (besideX != nullptr)
        pos.x += dx;
    if (besideY != nullptr)
        pos.y += dy;
    if (besideX != nullptr) {
        const float x = pos.x + (rightEdge ? width(node) : 0.0f);
        guides_.push_back({ImVec2(x, std::min(pos.y, besideX->pos.y)), ImVec2(x, std::max(pos.y, besideX->pos.y) + theme_.headerHeight)});
    }
    if (besideY != nullptr)
        guides_.push_back({ImVec2(std::min(pos.x, besideY->pos.x), lineY),
                           ImVec2(std::max(pos.x + width(node), besideY->pos.x + width(*besideY)), lineY)});
    return pos;
}

void Editor::moveSelected(ImVec2 origin)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    ImVec2 delta;
    for (const Placed& p : placed_)
        if (p.id == dragNode_) {
            const ImVec2 pos = snapped(p, ImVec2((mouse.x - origin.x) / worldScale() - grab_.x, (mouse.y - origin.y) / worldScale() - grab_.y));
            delta = ImVec2(pos.x - p.pos.x, pos.y - p.pos.y);
        }
    for (Placed& p : placed_)
        if (selection_.contains(p.id) || carried_.contains(p.id))
            p.pos = offset(p.pos, delta.x, delta.y);
}

// Kéo các node đang chọn, cầm ở id. Ghi chú kéo theo những gì nằm gọn trong nó, khung Party kéo theo các node của nó.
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
            if (shown(p) && area.contains(p.pos) && area.contains(frameOf(p).max) && (!isParty(note.id) || isNote(p.id)))
                carried_.insert(p.id);
        // Khung của một bên mang theo đúng những node của nó, và của các khung nằm gọn trong nó.
        for (const auto& [node, frame] : protocol_.frames)
            if (isParty(note.id) && (frame == note.id || carried_.contains(frame)))
                carried_.insert(node);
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

// Kéo mép phải để đổi độ rộng node; kéo hết về bên trái thì trở lại độ rộng mặc định.
void Editor::resizeNode(ImVec2 origin)
{
    const auto it = std::find_if(placed_.begin(), placed_.end(), [this](const Placed& p) { return p.id == resizeNode_; });
    if (it != placed_.end()) {
        const float width = (ImGui::GetMousePos().x - origin.x) / worldScale() + grab_.x - it->pos.x;
        it->shape.width = width < theme_.nodeWidth + 4.0f ? 0.0f : std::min(std::round(width), maxNodeWidth);
    }
    if (it == placed_.end() || !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        resizeNode_ = 0;
}

bool Editor::allCollapsed() const
{
    return std::all_of(placed_.begin(), placed_.end(),
                       [this](const Placed& p) { return !selection_.contains(p.id) || isNote(p.id) || p.shape.collapsed; });
}

// Thu gọn các node đang chọn, hoặc mở ra nếu mọi node đều đã thu gọn.
std::vector<Node*> Editor::bypassable()
{
    std::vector<Node*> nodes;
    for (const NodeId id : selection_)
        if (Node* node = graph_.find(id); node->bypassInput() >= 0)
            nodes.push_back(node);
    return nodes;
}

void Editor::bypassSelected()
{
    const std::vector<Node*> nodes = bypassable();
    const bool all = std::all_of(nodes.begin(), nodes.end(), [](const Node* node) { return node->bypassed(); });
    for (Node* node : nodes)
        node->setBypassed(!all);
}

void Editor::collapseSelected()
{
    const bool collapse = !allCollapsed();
    for (Placed& p : placed_)
        if (selection_.contains(p.id) && !isNote(p.id))
            p.shape.collapsed = collapse;
}

bool Editor::allFlipped() const
{
    return std::all_of(placed_.begin(), placed_.end(),
                       [this](const Placed& p) { return !selection_.contains(p.id) || isNote(p.id) || p.shape.flipped; });
}

// Đổi phía input và output của các node đang chọn, hoặc trả về như cũ nếu mọi node đều đã lật.
void Editor::flipSelected()
{
    const bool flip = !allFlipped();
    for (Placed& p : placed_)
        if (selection_.contains(p.id) && !isNote(p.id))
            p.shape.flipped = flip;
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
        } else if (node.body() != BodyKind::Note && layout.toggle.contains(mouse)) {
            placed_.back().shape.collapsed = !placed.shape.collapsed;
        } else if (layout.edge.contains(mouse)) {
            resizeNode_ = id;
            grab_ = ImVec2((layout.frame.max.x - mouse.x) / worldScale(), 0);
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
            clickHex(id, 0, *cell, true, hexColumns);
        } else if (node.body() != BodyKind::Group && renamable(id) && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)
                   && mouse.y < layout.frame.min.y + theme_.headerHeight * worldScale()) {
            startRename(id);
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
        for (int i = 0; !view.shape.collapsed && i < portCount(view, isInput); ++i) {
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
    offerNodes(*wireDrag_, ImVec2((mouse.x - origin.x) / worldScale(), (mouse.y - origin.y) / worldScale()));
}

// Mở menu những node nối được với dây; node được chọn có port nằm ở pos.
void Editor::offerNodes(const WireDrag& wire, ImVec2 pos)
{
    addWire_ = wire;
    addPorts_.clear();
    for (const NodeType& type : types_)
        addPorts_.push_back(type.group.empty() ? -1 : graph_.fittingPort(addWire_->node, addWire_->port, addWire_->fromInput, type.make()));
    addPos_ = pos;
    ImGui::OpenPopup("add_menu");
}

// Tự sắp xếp các node đang chọn, hoặc mọi node đang thấy nếu chọn chưa tới hai node. Ghi chú đứng yên.
void Editor::arrangeNodes()
{
    std::vector<Placed*> chosen;
    for (Placed& p : placed_)
        if (shown(p) && !isNote(p.id) && selection_.contains(p.id))
            chosen.push_back(&p);
    const bool everything = chosen.size() < 2;
    if (everything && std::any_of(placed_.begin(), placed_.end(), [this](const Placed& p) { return shown(p) && isParty(p.id); })) {
        notify("Select the nodes of one Party to arrange them", false);
        return;
    }
    if (everything) {
        chosen.clear();
        for (Placed& p : placed_)
            if (shown(p) && !isNote(p.id))
                chosen.push_back(&p);
    }
    std::vector<ArrangeNode> nodes;
    std::vector<NodeLayout> layouts;
    std::map<NodeId, int> index;
    for (const Placed* p : chosen) {
        index[p->id] = static_cast<int>(nodes.size());
        layouts.push_back(layoutNode(viewOf(*p), theme_, ImVec2(0, 0), 1.0f));
        const ImVec2 size = layouts.back().frame.max;
        nodes.push_back({p->pos.x, p->pos.y, size.x, size.y});
    }
    std::vector<ArrangeLink> links;
    for (const Link& l : graph_.links()) {
        const auto from = index.find(boxOf(graph_, placed_, l.from, false));
        const auto to = index.find(boxOf(graph_, placed_, l.to, true));
        if (from != index.end() && to != index.end())
            links.push_back({from->second, to->second, layouts[static_cast<std::size_t>(from->second)].outputY[static_cast<std::size_t>(l.fromPort)],
                             layouts[static_cast<std::size_t>(to->second)].inputY[static_cast<std::size_t>(l.toPort)]});
    }
    // Mọi node đều đã lật thì xếp từ phải sang trái: arrange() trên hình đối xứng.
    const bool mirrored = std::all_of(chosen.begin(), chosen.end(), [](const Placed* p) { return p->shape.flipped; });
    const auto mirror = [&] {
        for (ArrangeNode& node : nodes)
            node.x = -node.x - node.width;
    };
    if (mirrored)
        mirror();
    arrange(nodes, links);
    if (mirrored)
        mirror();
    for (std::size_t i = 0; i < chosen.size(); ++i)
        chosen[i]->pos = ImVec2(std::round(nodes[i].x), std::round(nodes[i].y));
    if (everything)
        fitView();
}

// Căn các node đang chọn theo một cạnh, hoặc chia đều khoảng trống giữa chúng.
void Editor::alignSelected(Align how)
{
    struct Item {
        Placed* placed;
        ImVec2 size;
    };
    std::vector<Item> items;
    for (Placed& p : placed_)
        if (shown(p) && selection_.contains(p.id))
            items.push_back({&p, layoutNode(viewOf(p), theme_, ImVec2(0, 0), 1.0f).frame.max});
    if (items.size() < 2)
        return;
    const bool across = how == Align::Left || how == Align::Right || how == Align::SpaceAcross;
    const auto start = [across](const Item& item) -> float& { return across ? item.placed->pos.x : item.placed->pos.y; };
    const auto length = [across](const Item& item) { return across ? item.size.x : item.size.y; };
    std::stable_sort(items.begin(), items.end(), [&](const Item& a, const Item& b) { return start(a) < start(b); });
    float end = start(items[0]) + length(items[0]);
    float total = 0;
    for (const Item& item : items) {
        end = std::max(end, start(item) + length(item));
        total += length(item);
    }
    const float first = start(items[0]);
    // Không đủ chỗ thì để cách nhau một chút thay vì chồng lên nhau.
    const float gap = std::max((end - first - total) / static_cast<float>(items.size() - 1), 10.0f);
    float next = first;
    for (const Item& item : items) {
        if (how == Align::Right || how == Align::Bottom)
            start(item) = end - length(item);
        else if (how == Align::Left || how == Align::Top)
            start(item) = first;
        else
            start(item) = std::round(next);
        next += length(item) + gap;
    }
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
