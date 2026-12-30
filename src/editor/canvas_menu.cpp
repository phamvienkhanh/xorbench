#include <algorithm>

#include "editor/node_view.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/change_type.h"
#include "project/group.h"

// Các menu mở bằng click phải trên canvas.

// Click phải vào port: mở menu của port.
// Click phải vào node: chọn node đó (trừ khi nó đã nằm trong nhóm đang chọn) rồi mở menu.
// Click phải vào nền: mở menu thêm node.
void Editor::handleContextClick(ImVec2 origin)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    for (auto it = placed_.rbegin(); it != placed_.rend(); ++it) {
        const ImVec2 min = offset(origin, it->pos.x * worldScale(), it->pos.y * worldScale());
        if (!shown(*it))
            continue;
        const NodeView view = viewOf(*it);
        const NodeLayout layout = layoutNode(view, theme_, min, worldScale());
        for (const bool input : {true, false})
            if (const int port = portAt(view, layout, theme_, worldScale(), input, mouse); port >= 0) {
                menuPort_ = PortHover{it->id, input, port, 0};
                ImGui::OpenPopup("port_menu");
                return;
            }
        if (!grabbable(*graph_.find(it->id), layout, mouse))
            continue;
        if (!selection_.contains(it->id))
            selection_ = {it->id};
        ImGui::OpenPopup("node_menu");
        return;
    }
    addPos_ = ImVec2((mouse.x - origin.x) / worldScale(), (mouse.y - origin.y) / worldScale());
    addWire_.reset();
    addInto_.reset();
    changing_ = 0;
    menuWire_ = wireUnder_;
    ImGui::OpenPopup(menuWire_ ? "wire_menu" : "add_menu");
}

// Đặt node vào giữa một dây.
void Editor::insertInto(NodeId id, const Link& link)
{
    const std::optional<std::pair<int, int>> ports = insertPorts(id, link);
    if (!ports)
        return;
    const NodeView view = viewOf(placedOf(id));
    // Nối đầu ra không được thì trả lại như cũ.
    if (graph_.connect(link.from, link.fromPort, view.inputId, ports->first)
        && !graph_.connect(view.outputId, ports->second, link.to, link.toPort))
        graph_.disconnect(view.inputId, ports->first);
}

void Editor::drawWireMenu()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    bool insert = false;
    const bool shown = ImGui::BeginPopup("wire_menu");
    if (shown && !menuWire_) {  // vừa mở project khác
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    } else if (shown) {
        const Link link = *menuWire_;
        const NodeId source = boxOf(graph_, placed_, link.from, false);
        const NodeId target = boxOf(graph_, placed_, link.to, true);
        insert = ImGui::MenuItem("Insert a node...");
        const Node& from = *graph_.find(link.from);
        if (ImGui::MenuItem("Inspect data", nullptr, false, !from.outputValue(link.fromPort).empty()))
            openViewer({ViewerKind::Bytes, link.from, false, link.fromPort}, from.outputs()[link.fromPort].type == ValueType::Text ? BytesPage::Text : BytesPage::Bytes);
        ImGui::Separator();
        if (ImGui::MenuItem(("Go to " + titleOf(source)).c_str()))
            goTo(source);
        ImGui::PushID("target");  // hai node có thể trùng tên
        if (ImGui::MenuItem(("Go to " + titleOf(target)).c_str()))
            goTo(target);
        ImGui::PopID();
        ImGui::Separator();
        if (ImGui::MenuItem("Disconnect"))
            graph_.disconnect(link.to, link.toPort);
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    if (insert) {
        addInto_ = menuWire_;
        addPorts_.clear();
        for (const NodeType& type : types_)
            addPorts_.push_back(type.group.empty() || graph_.fittingPort(addInto_->to, addInto_->toPort, true, type.make()) < 0
                                    ? -1
                                    : graph_.fittingPort(addInto_->from, addInto_->fromPort, false, type.make()));
        ImGui::OpenPopup("add_menu");
    }
    if (!ImGui::IsPopupOpen("wire_menu"))
        menuWire_.reset();
}

// So được khi cùng nằm trên canvas đang thấy, và cùng là số hoặc cùng là bytes, text.
bool Editor::comparable(const PortRef& a, const PortRef& b) const
{
    if ((a.node == b.node && a.port == b.port) || !graph_.nodes().contains(a.node) || !graph_.nodes().contains(b.node)
        || !shown(placedOf(a.node)) || !shown(placedOf(b.node)))
        return false;
    const NodeView viewA = viewOf(placedOf(a.node));
    const NodeView viewB = viewOf(placedOf(b.node));
    if (!watchable(viewA, a.port) || !watchable(viewB, b.port))
        return false;
    const auto data = [](ValueType type) { return type == ValueType::Bytes || type == ValueType::Text; };
    const ValueType typeA = portType(viewA, false, a.port);
    const ValueType typeB = portType(viewB, false, b.port);
    return (data(typeA) && data(typeB)) || (typeA == ValueType::Number && typeB == ValueType::Number);
}

// Thêm một node Compare nhận hai output, đặt bên phải cả hai.
void Editor::comparePorts(const PortRef& a, const PortRef& b)
{
    ImVec2 pos(0, 0);
    for (const PortRef& port : {a, b}) {
        const Placed& p = placedOf(port.node);
        pos.x = std::max(pos.x, p.pos.x + layoutNode(viewOf(p), theme_, ImVec2(0, 0), 1.0f).frame.max.x + 80.0f);
        pos.y += p.pos.y * 0.5f;
    }
    const NodeView viewA = viewOf(placedOf(a.node));
    const NodeView viewB = viewOf(placedOf(b.node));
    const ValueType typeA = portType(viewA, false, a.port);
    const ValueType typeB = portType(viewB, false, b.port);
    const NodeId fromA = viewA.outputId;
    const NodeId fromB = viewB.outputId;
    addNode(typeNamed("Compare"), pos, "");
    const NodeId id = placed_.back().id;
    graph_.find(id)->setChoice(0, typeA == ValueType::Number ? 2 : typeA == ValueType::Text && typeB == ValueType::Text ? 1 : 0);
    graph_.connect(fromA, a.port, id, 0);
    graph_.connect(fromB, b.port, id, 1);
    if (typeA != ValueType::Number)
        openViewer({ViewerKind::Diff, id});
}

void Editor::drawPortMenu()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    std::optional<WireDrag> add;
    std::optional<PortRef> keep;
    std::optional<std::pair<PortRef, PortRef>> compare;
    const bool shown = ImGui::BeginPopup("port_menu");
    if (shown && (!menuPort_ || !graph_.nodes().contains(menuPort_->node))) {  // vừa mở project khác
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    } else if (shown) {
        const auto [box, input, port, since] = *menuPort_;
        const NodeView view = viewOf(placedOf(box));
        const Node& node = input ? view.in : view.out;
        const NodeId id = input ? view.inputId : view.outputId;
        const Bytes& value = input ? node.inputValue(port) : node.outputValue(port);
        ImGui::TextDisabled("%s", (input ? node.inputs()[port].shownName() : node.outputs()[port].shownName()).c_str());
        if (ImGui::MenuItem("Inspect data", nullptr, false, !value.empty()))
            openViewer({ViewerKind::Bytes, id, input, port}, portType(view, input, port) == ValueType::Text ? BytesPage::Text : BytesPage::Bytes);
        if (ImGui::BeginMenu("Copy", !value.empty() && value.size() <= std::size_t{16} << 20)) {
            for (int i = 0; i < static_cast<int>(std::size(copyFormatNames)); ++i)
                if (ImGui::MenuItem(copyFormatNames[i]))
                    ImGui::SetClipboardText(copyText(value, static_cast<CopyFormat>(i)).c_str());
            ImGui::EndMenu();
        }
        const Link* const link = input ? graph_.linkTo(id, port) : nullptr;
        if (!input) {
            const PortRef self{box, port};
            const bool on = std::any_of(watched_.begin(), watched_.end(), [&](const PortRef& p) { return p.node == box && p.port == port; });
            if (ImGui::MenuItem("Watch", nullptr, on))
                toggleWatch(self);
            ImGui::Separator();
            if (compareWith_ && comparable(*compareWith_, self)) {
                const std::string name = titleOf(compareWith_->node) + ", " + viewOf(placedOf(compareWith_->node)).out.outputs()[compareWith_->port].shownName();
                if (ImGui::MenuItem(("Compare with " + name).c_str()))
                    compare = {*compareWith_, self};
            }
            if (ImGui::MenuItem("Compare with another output...", nullptr, false, portType(view, false, port) != ValueType::None && portType(view, false, port) != ValueType::Bool)) {
                compareWith_ = self;
                notify("Now right-click the other output and choose Compare", false);
            }
            if (ImGui::MenuItem("Remember this value", nullptr, false, !value.empty()))
                remembered_[{id, port}] = node.sharedOutput(port);
            if (const ValueType type = portType(view, false, port);
                ImGui::MenuItem("Keep this value in a new node", nullptr, false,
                                !value.empty() && value.size() <= std::size_t{16} << 20 && (type == ValueType::Bytes || type == ValueType::Text)))
                keep = self;
            if (remembered_.contains({id, port}) && ImGui::MenuItem("Show what changed"))
                openViewer({ViewerKind::Changes, id, false, port});
        }
        ImGui::Separator();
        if (link == nullptr && ImGui::MenuItem("Connect a new node..."))
            add = WireDrag{id, port, input};
        if (link != nullptr) {
            const NodeId source = boxOf(graph_, placed_, link->from, false);
            if (ImGui::MenuItem(("Go to " + titleOf(source)).c_str()))
                goTo(source);
            if (ImGui::MenuItem("Disconnect"))
                graph_.disconnect(id, port);
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    if (compare) {
        compareWith_.reset();
        comparePorts(compare->first, compare->second);
    }
    if (keep)
        keepValue(*keep);
    if (add) {
        const Placed& p = placedOf(menuPort_->node);
        const ImVec2 at = portPos(layoutNode(viewOf(p), theme_, p.pos, 1.0f), add->fromInput, add->port);
        offerNodes(*add, offset(at, add->fromInput != p.shape.flipped ? -80.0f : 80.0f, 0));
    }
    if (!ImGui::IsPopupOpen("port_menu"))
        menuPort_.reset();
}

// Một node trong menu thêm node; chọn thì thêm vào canvas.
bool Editor::addMenuItem(int type, const char* shortcut)
{
    const float size = ImGui::GetTextLineHeight() + 4.0f * scale_;
    drawBadge(ImGui::GetWindowDrawList(), theme_, offset(ImGui::GetCursorScreenPos(), 0, -2.0f * scale_), size,
              theme_.accent(type), types_[type].icon);
    ImGui::Dummy(ImVec2(size, ImGui::GetTextLineHeight()));
    ImGui::SameLine();
    const bool chosen = ImGui::MenuItem(types_[type].name.c_str(), shortcut);
    if (chosen)
        addFromMenu(type);
    return chosen;
}

// Thêm node. Có dây đang chờ thì nối luôn, và đặt node sao cho port nằm đúng đầu dây.
void Editor::addFromMenu(int type)
{
    if (changing_ != 0) {
        std::vector<ProjectNode> nodes = projectNodes();
        const TypeChange change = changeType(graph_, nodes, changing_, type, types_);
        restorePlaced(nodes);
        selection_ = {change.id};
        if (const auto hit = finder_.find(type, addSearch_))
            applyOptions(*graph_.find(change.id), hit->options);
        if (change.lost > 0)
            notify(std::to_string(change.lost) + (change.lost == 1 ? " wire does not fit" : " wires do not fit") + " the new node", true);
        return;
    }
    addNode(type, addPos_, addSearch_);
    Placed& added = placed_.back();
    if (addInto_) {
        const ImVec2 size = layoutNode(viewOf(added), theme_, ImVec2(0, 0), 1.0f).frame.max;
        added.pos = offset(added.pos, -size.x * 0.5f, -size.y * 0.5f);
        insertInto(added.id, *addInto_);
    }
    if (!addWire_)
        return;
    added.shape.flipped = !isNote(added.id) && placedOf(boxOf(graph_, placed_, addWire_->node, addWire_->fromInput)).shape.flipped;
    const int port = addPorts_[static_cast<std::size_t>(type)];
    const ImVec2 at = portPos(layoutNode(viewOf(added), theme_, ImVec2(0, 0), 1.0f), !addWire_->fromInput, port);
    added.pos = offset(added.pos, -at.x, -at.y);
    if (addWire_->fromInput)
        graph_.connect(added.id, port, addWire_->node, addWire_->port);
    else
        graph_.connect(addWire_->node, addWire_->port, added.id, port);
}

void Editor::drawAddMenu()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    if (ImGui::BeginPopup("add_menu")) {
        if (ImGui::IsWindowAppearing()) {
            addSearch_.clear();
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(220.0f * scale_);
        ImGui::InputTextWithHint("##add_search", "Search nodes", &addSearch_);
        const bool enter = ImGui::IsItemDeactivated()
                           && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
        if (ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();

        const auto offered = [this](int type) {
            return !types_[type].group.empty() && ((!addWire_ && !addInto_ && changing_ == 0) || addPorts_[static_cast<std::size_t>(type)] >= 0);
        };
        if (addSearch_.empty()) {
            if (changing_ != 0)
                ImGui::TextDisabled("Change to");
            else if (addWire_ || addInto_)
                ImGui::TextDisabled("Add a node to this wire");
            for (const std::string& group : nodeGroups) {
                bool any = false;
                for (int i = 0; i < static_cast<int>(types_.size()); ++i)
                    any = any || (types_[i].group == group && offered(i));
                if (!any || !ImGui::BeginMenu(group.c_str()))
                    continue;
                for (int i = 0; i < static_cast<int>(types_.size()); ++i)
                    if (types_[i].group == group && offered(i))
                        addMenuItem(i, nullptr);
                ImGui::EndMenu();
            }
            if (!addWire_ && !addInto_ && changing_ == 0) {
                ImGui::Separator();
                if (ImGui::MenuItem("Arrange all", nullptr, false, graph_.nodes().size() > 1)) {
                    selection_.clear();
                    arrangeNodes();
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Undo", "Ctrl+Z", false, history_.canUndo()))
                    undo();
                if (ImGui::MenuItem("Redo", "Ctrl+Shift+Z", false, history_.canRedo()))
                    redo();
                if (ImGui::MenuItem("History...", "Ctrl+H"))
                    openHistory_ = true;
            }
        } else {
            // Đang tìm: danh sách phẳng, Enter thêm kết quả đầu tiên.
            int first = -1;
            bool chosen = false;
            for (const int i : finder_.matches(addSearch_)) {
                if (!offered(i))
                    continue;
                std::string shortcut = finder_.find(i, addSearch_)->optionText();
                if (first < 0)
                    shortcut += shortcut.empty() ? "Enter" : "  Enter";
                chosen |= addMenuItem(i, shortcut.c_str());
                if (first < 0)
                    first = i;
            }
            if (first < 0)
                ImGui::TextDisabled("No matching nodes");
            else if (enter && !chosen) {
                addFromMenu(first);
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    } else {
        addWire_.reset();
        addInto_.reset();
        changing_ = 0;
    }
    ImGui::PopStyleVar();
}

// Mở menu những loại node mà node này đổi sang được mà không mất dây nào.
void Editor::offerTypes(NodeId id)
{
    changing_ = id;
    addPorts_.clear();
    for (const NodeType& type : types_)
        addPorts_.push_back(!type.group.empty() && canChangeType(graph_, id, type.make()) ? 0 : -1);
    ImGui::OpenPopup("add_menu");
}

void Editor::drawContextMenu()
{
    // Canvas có padding bằng 0, menu thì không.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    NodeId change = 0;
    if (ImGui::BeginPopup("node_menu")) {
        const bool linked = std::any_of(graph_.links().begin(), graph_.links().end(), [this](const Link& l) {
            return touches(l, selection_);
        });
        const bool shell = std::any_of(selection_.begin(), selection_.end(), [this](NodeId id) {
            return graph_.find(id)->groupRole() == GroupRole::Shell;
        });
        const bool removable = canGroup();  // node Inputs và Outputs luôn đi cùng nhóm của nó
        if (shell && selection_.size() == 1) {
            if (ImGui::MenuItem("Open group"))
                openGroup_ = *selection_.begin();
            if (ImGui::MenuItem("Save to library"))
                saveSelectedGroup();
        }
        if (ImGui::MenuItem("Group", "Ctrl+G", false, removable))
            groupSelected();
        if (ImGui::MenuItem("Ungroup", "Ctrl+Shift+G", false, shell))
            ungroupSelected();
        ImGui::Separator();
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, removable))
            duplicateSelected();
        if (ImGui::MenuItem("Disconnect all", nullptr, false, linked))
            disconnectSelected();
        if (std::any_of(selection_.begin(), selection_.end(), [this](NodeId id) { return !isNote(id); })
            && ImGui::MenuItem(allCollapsed() ? "Expand" : "Collapse"))
            collapseSelected();
        if (std::any_of(selection_.begin(), selection_.end(), [this](NodeId id) { return !isNote(id); })
            && ImGui::MenuItem("Flip ports", "Ctrl+R", allFlipped()))
            flipSelected();
        if (const std::vector<Node*> nodes = bypassable();
            ImGui::MenuItem("Bypass", "Ctrl+B", !nodes.empty() && nodes[0]->bypassed(), !nodes.empty()))
            bypassSelected();
        if (selection_.size() == 1 && renamable(*selection_.begin()) && ImGui::MenuItem("Rename", "F2"))
            startRename(*selection_.begin());
        if (selection_.size() == 1) {
            const Node& node = *graph_.find(*selection_.begin());
            if (node.groupRole() == GroupRole::None && node.body() != BodyKind::Note && ImGui::MenuItem("Change type..."))
                change = *selection_.begin();
            drawWatchMenu(*selection_.begin());
        }
        if (ImGui::BeginMenu("Select")) {
            if (ImGui::MenuItem("Everything before", nullptr, false, linked))
                selectConnected(false);
            if (ImGui::MenuItem("Everything after", nullptr, false, linked))
                selectConnected(true);
            if (ImGui::MenuItem("Nodes of the same type"))
                selectSameType();
            ImGui::EndMenu();
        }
        if (selection_.size() > 1) {
            ImGui::Separator();
            if (ImGui::MenuItem("Arrange", "Ctrl+L"))
                arrangeNodes();
            if (ImGui::BeginMenu("Align")) {
                constexpr std::pair<const char*, Align> ways[] = {
                    {"Left edges", Align::Left},           {"Right edges", Align::Right},
                    {"Top edges", Align::Top},             {"Bottom edges", Align::Bottom},
                    {"Space evenly across", Align::SpaceAcross}, {"Space evenly down", Align::SpaceDown}};
                for (const auto& [name, way] : ways)
                    if (ImGui::MenuItem(name))
                        alignSelected(way);
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Compare outputs...", nullptr, false, comparable().size() > 1))
                openCompare();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Delete and reconnect", "Shift+Del", false, removable && !bypassable().empty()))
            removeSelected(true);
        if (ImGui::MenuItem("Delete", "Del", false, removable))
            removeSelected();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    if (change != 0)
        offerTypes(change);
}
