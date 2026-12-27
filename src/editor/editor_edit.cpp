#include "editor/editor.h"
#include "editor/state_edit.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <utility>

#include "editor/node_view.h"
#include "project/group.h"
#include "project/report.h"

// Thêm, xóa, chép, gom nhóm, hoàn tác, và nhập byte trong ô hex.

// Project thì mở, các file khác thành node Read File ở chỗ con trỏ.
void Editor::addFiles(const std::vector<std::string>& paths)
{
    redraw_ = true;
    if (pending_ || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
        notify("Close the open window before dropping files", true);
        return;
    }
    if (paths.size() == 1 && looksLikeProject(paths[0])) {
        openFrom(paths[0]);
        return;
    }
    const int type = typeNamed("Read File");
    std::set<NodeId> added;
    ImVec2 pos(pointer_.x - theme_.nodeWidth * 0.5f, pointer_.y - theme_.headerHeight * 0.5f);
    for (const std::string& path : paths) {
        std::error_code ec;
        if (std::filesystem::is_directory(path, ec)) {
            notify(std::filesystem::path(path).filename().string() + " is a folder", true);
            continue;
        }
        addNode(type, pos);
        const NodeId id = placed_.back().id;
        Node& node = *graph_.find(id);
        node.setLocal(pathInput(node), toBytes(path));
        added.insert(id);
        pos.y += layoutNode(viewOf(placed_.back()), theme_, ImVec2(0, 0), 1.0f).frame.max.y + 24.0f;
    }
    if (!added.empty())
        selection_ = added;
}

void Editor::addNode(int type, ImVec2 pos, const std::string& query)
{
    const NodeId id = graph_.add(types_[type].make());
    if (const auto hit = finder_.find(type, query))
        applyOptions(*graph_.find(id), hit->options);
    placed_.push_back({id, type, pos, view_});
    selection_ = {id};
}

void Editor::removeSelected(bool reconnect)
{
    std::vector<ProjectNode> nodes = projectNodes();
    (reconnect ? removeAndReconnect : removeNodes)(graph_, nodes, selection_);
    restorePlaced(nodes);
    dragNode_ = 0;
    wireDrag_.reset();
    marquee_.reset();
}

// Bản sao giữ giá trị và công tắc, không giữ dây nối.
// Giữ phím mũi tên để dịch các node đang chọn; cả lần giữ là một bước hoàn tác.
bool Editor::nudging() const
{
    if (selection_.empty() || hex_.node != 0 || ImGui::GetIO().KeyCtrl || ImGui::GetIO().WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
        return false;
    return ImGui::IsKeyDown(ImGuiKey_LeftArrow) || ImGui::IsKeyDown(ImGuiKey_RightArrow) || ImGui::IsKeyDown(ImGuiKey_UpArrow)
           || ImGui::IsKeyDown(ImGuiKey_DownArrow);
}

void Editor::nudgeSelected()
{
    const auto pressed = [](ImGuiKey key) { return ImGui::IsKeyPressed(key) ? 1.0f : 0.0f; };
    const float step = ImGui::GetIO().KeyShift ? 1.0f : 10.0f;
    const ImVec2 by((pressed(ImGuiKey_RightArrow) - pressed(ImGuiKey_LeftArrow)) * step,
                    (pressed(ImGuiKey_DownArrow) - pressed(ImGuiKey_UpArrow)) * step);
    if (by.x == 0 && by.y == 0)
        return;
    startDrag(0);  // ghi chú mang theo những node nằm trong nó
    for (Placed& p : placed_)
        if (selection_.contains(p.id) || carried_.contains(p.id))
            p.pos = offset(p.pos, by.x, by.y);
}

// Từ node đang chọn sang node khác: trái và phải đi theo dây, ưu tiên port trên cùng; lên và xuống tới node gần nhất.
void Editor::walk(ImGuiDir direction)
{
    if (selection_.size() != 1)
        return;
    const Placed from = placedOf(*selection_.begin());
    const NodeView here = viewOf(from);
    const Placed* next = nullptr;
    std::pair<float, float> best(FLT_MAX, FLT_MAX);
    const auto offer = [&](const Placed& p, float first, float second) {
        if (const std::pair<float, float> score(first, second); score < best) {
            best = score;
            next = &p;
        }
    };
    for (const Placed& p : placed_) {
        if (!shown(p) || p.id == from.id)
            continue;
        const float down = direction == ImGuiDir_Down ? p.pos.y - from.pos.y : from.pos.y - p.pos.y;
        if (direction == ImGuiDir_Up || direction == ImGuiDir_Down) {
            if (down > 0)
                offer(p, down + std::abs(p.pos.x - from.pos.x) * 2, 0);
            continue;
        }
        const NodeView there = viewOf(p);
        const bool back = direction == ImGuiDir_Left;
        const NodeId taker = back ? here.inputId : there.inputId;
        const NodeId giver = back ? there.outputId : here.outputId;
        for (int i = 0; i < static_cast<int>(graph_.nodes().at(taker)->inputs().size()); ++i)
            if (const Link* link = graph_.linkTo(taker, i); link != nullptr && link->from == giver)
                offer(p, static_cast<float>(back ? i : link->fromPort), p.pos.y);
    }
    if (next == nullptr)
        return;
    selection_ = {next->id};
    // Chỉ dời canvas khi node nằm ngoài chỗ nhìn thấy.
    constexpr float margin = 24.0f;
    const Box frame = layoutNode(viewOf(*next), theme_, offset(pan_, next->pos.x, next->pos.y), 1.0f).frame;
    const ImVec2 room(canvasSize_.x / worldScale(), canvasSize_.y / worldScale());
    const auto shift = [](float min, float max, float size) {
        return min < margin ? margin - min : std::max(std::min(size - margin - max, 0.0f), margin - min);
    };
    pan_ = offset(pan_, shift(frame.min.x, frame.max.x, room.x), shift(frame.min.y, frame.max.y, room.y));
}

void Editor::duplicateSelected()
{
    std::vector<ProjectNode> nodes = projectNodes();
    selection_ = copyNodes(graph_, nodes, selection_, false, graph_, nodes, view_, 24.0f, types_);
    restorePlaced(nodes);
}

bool Editor::canGroup() const
{
    return std::any_of(selection_.begin(), selection_.end(), [this](NodeId id) {
        const GroupRole role = graph_.nodes().at(id)->groupRole();
        return role == GroupRole::None || role == GroupRole::Shell;
    });
}

void Editor::selectConnected(bool after)
{
    for (bool grown = true; grown;) {
        grown = false;
        for (const Link& link : graph_.links()) {
            const NodeId from = boxOf(graph_, placed_, link.from, false);
            const NodeId to = boxOf(graph_, placed_, link.to, true);
            if (selection_.contains(after ? from : to) && shown(placedOf(after ? to : from)))
                grown = selection_.insert(after ? to : from).second || grown;
        }
    }
}

void Editor::selectSameType()
{
    std::set<int> types;
    for (const NodeId id : selection_)
        types.insert(typeOf(id));
    for (const Placed& p : placed_)
        if (shown(p) && types.contains(p.type))
            selection_.insert(p.id);
}

void Editor::keepValue(const PortRef& source)
{
    const NodeView view = viewOf(placedOf(source.node));
    const bool text = view.out.outputs()[source.port].type == ValueType::Text;
    const Bytes value = view.out.outputValue(source.port);
    const std::string name = titleOf(source.node) + ", kept";
    const NodeLayout layout = layoutNode(view, theme_, placedOf(source.node).pos, 1.0f);
    addNode(typeNamed(text ? "Text" : "Hex"), ImVec2(layout.frame.min.x, layout.frame.max.y + 24.0f));
    Node& node = *graph_.find(placed_.back().id);
    node.setLocal(0, value);
    node.setName(name);
}

void Editor::groupSelected()
{
    evaluateAll();  // ngắt các dây ở port vừa bị ẩn
    std::vector<ProjectNode> nodes = projectNodes();
    const GroupResult made = makeGroup(graph_, nodes, selection_, types_);
    if (!made.error.empty()) {
        notify(made.error, true);
        return;
    }
    selection_ = {made.id};
    restorePlaced(nodes);
}

void Editor::ungroupSelected()
{
    evaluateAll();
    std::vector<ProjectNode> nodes = projectNodes();
    std::set<NodeId> freed;
    for (const NodeId id : selection_)
        if (graph_.find(id)->groupRole() == GroupRole::Shell)
            freed.merge(ungroup(graph_, nodes, id));
    if (freed.empty() && nodes.size() == placed_.size())
        return;
    selection_ = freed;
    restorePlaced(nodes);
}

void Editor::copySelected()
{
    Project copied;
    copyNodes(graph_, projectNodes(), selection_, true, copied.graph, copied.nodes, 0, 0.0f, types_);
    ImGui::SetClipboardText(exportProject(copied, types_).c_str());
}

std::string Editor::reportText() const
{
    std::set<NodeId> ids = selection_;
    if (ids.empty())
        for (const Placed& p : placed_)
            ids.insert(p.id);
    return projectReport(graph_, projectNodes(), ids, projectName(), [this](NodeId id) { return titleOf(id); });
}

void Editor::copyReport()
{
    ImGui::SetClipboardText(reportText().c_str());
    notify(selection_.empty() ? "Report copied" : "Report of the selected nodes copied", false);
}

// Đặt các node đã chép vào nhóm đang mở, giữa chúng là con trỏ chuột.
void Editor::paste()
{
    const char* clipboard = ImGui::GetClipboardText();
    const std::string text = clipboard != nullptr ? clipboard : "";
    if (text.empty())
        return;
    Project pasted;
    try {
        pasted = importProject(text, types_);
    } catch (const std::exception&) {
        // Không phải node đã chép: tạo node chứa nội dung đó.
        if (text.size() > maxTextBytes) {
            notify("The clipboard text is too large, use Read File instead", true);
            return;
        }
        const std::optional<Bytes> bytes = parseHex(text);
        const bool hex = bytes && bytes->size() >= 4;
        const int type = typeNamed(hex ? "Hex" : "Text");
        const NodeId id = pasted.graph.add(types_[type].make());
        pasted.graph.find(id)->setLocal(0, hex ? *bytes : toBytes(text));
        pasted.nodes.push_back({id, type, 0, 0});
    }
    std::set<NodeId> ids;
    for (const ProjectNode& p : pasted.nodes)
        if (p.group == 0)
            ids.insert(p.id);
    if (ids.empty())
        return;

    ImVec4 box(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (const ProjectNode& p : pasted.nodes)
        if (ids.contains(p.id))
            box = ImVec4(std::min(box.x, p.x), std::min(box.y, p.y), std::max(box.z, p.x), std::max(box.w, p.y));
    ImVec2 move(pointer_.x - (box.x + box.z + theme_.nodeWidth) * 0.5f,
                pointer_.y - (box.y + box.w + theme_.headerHeight) * 0.5f);
    // Dán nhiều lần tại một chỗ thì xếp lệch nhau.
    const auto taken = [&] {
        return std::any_of(placed_.begin(), placed_.end(), [&](const Placed& p) {
            return shown(p) && std::any_of(pasted.nodes.begin(), pasted.nodes.end(), [&](const ProjectNode& c) {
                return ids.contains(c.id) && std::abs(c.x + move.x - p.pos.x) < 1.0f
                       && std::abs(c.y + move.y - p.pos.y) < 1.0f;
            });
        });
    };
    while (taken())
        move = ImVec2(move.x + 24.0f, move.y + 24.0f);

    insertNodes(pasted, ids, move);
}

// Chép ids từ source vào nhóm đang mở, dời đi một khoảng, rồi chọn chúng.
void Editor::insertNodes(const Project& source, const std::set<NodeId>& ids, ImVec2 move)
{
    std::vector<ProjectNode> nodes = projectNodes();
    const std::set<std::string> asked = unknownCode();
    selection_ = copyNodes(source.graph, source.nodes, ids, true, graph_, nodes, view_, 0.0f, types_);
    for (ProjectNode& p : nodes) {
        if (selection_.contains(p.id)) {
            p.x += move.x;
            p.y += move.y;
        }
    }
    restorePlaced(nodes);
    askCode(asked);
}

// Lưu nhóm đang chọn thành một file trong thư viện.
void Editor::saveSelectedGroup()
{
    const NodeId shell = *selection_.begin();
    const std::filesystem::path file = groupFile(groupsFolder_, graph_.find(shell)->label());
    Project project;
    copyNodes(graph_, projectNodes(), {shell}, false, project.graph, project.nodes, 0, 0.0f, types_);
    const auto save = [this, file, text = exportProject(project, types_)] {
        std::error_code ec;
        std::filesystem::create_directories(groupsFolder_, ec);
        if (replaceFile(file, text))
            notify("Saved \"" + file.stem().string() + "\" to the library", false);
        else
            notify("Cannot write " + file.string(), true);
        savedGroups_ = listGroups(groupsFolder_);
    };
    if (std::filesystem::exists(file))
        question_ = Question{"Replace \"" + file.stem().string() + "\" in the library?", "Replace", save};
    else
        save();
}

// Mỗi lần kéo ra là một bản sao độc lập với file trong thư viện.
void Editor::insertGroup(const std::filesystem::path& file, ImVec2 pos)
{
    const std::optional<Project> project = readProject(file);
    if (!project)
        return;
    std::set<NodeId> ids;
    ImVec2 first;
    for (const ProjectNode& p : project->nodes) {
        if (p.group != 0)
            continue;
        if (ids.empty())
            first = ImVec2(p.x, p.y);
        ids.insert(p.id);
    }
    insertNodes(*project, ids, ImVec2(pos.x - first.x, pos.y - first.y));
}

void Editor::selectAll()
{
    for (const Placed& p : placed_)
        if (shown(p))
            selection_.insert(p.id);
}

void Editor::disconnectSelected()
{
    const std::vector<Link> links = graph_.links();
    for (const Link& link : links)
        if (touches(link, selection_))
            graph_.disconnect(link.to, link.toPort);
}

void Editor::runAction(NodeId id)
{
    evaluateAll();  // input vừa sửa phải có hiệu lực trước khi chạy
    Node* repeated = graph_.find(id)->groupRole() == GroupRole::Shell
                         ? graph_.find(endOf(graph_, placed_, id, GroupRole::Outputs))
                         : nullptr;
    if (repeated != nullptr && repeated->actionLabel() != nullptr)
        repeated->runAction();
    else if (repeated != nullptr)
        queue_ = inFlowOrder(graph_, actionsIn(graph_, placed_, id));
    else if (Node& node = *graph_.find(id); node.codeAllowed())
        node.runAction();
    else
        allowCode({node.codeKey()});
}

// Một lần kéo hoặc một lần nhập text là một bước, nên chờ thao tác xong mới ghi.
void Editor::recordHistory()
{
    if (dragNode_ != 0 || wireDrag_ || nudging())
        return;
    // Mọi chữ đoán được trong một lần mở cửa sổ là một bước.
    if (viewer_ && viewer_->kind == ViewerKind::Crib)
        return;
    // Click mới có thể bắt đầu thao tác khác: ghi phần đã nhập trước đó thành bước riêng.
    if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)
        && (ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsAnyItemActive()))
        return;
    history_.record(graph_, projectNodes());
}

void Editor::undo()
{
    evaluateAll();
    history_.record(graph_, projectNodes());  // thay đổi của frame trước chưa kịp ghi
    if (history_.canUndo())
        restoreStep(history_.current() - 1);
}

void Editor::redo()
{
    evaluateAll();
    history_.record(graph_, projectNodes());
    if (history_.canRedo())
        restoreStep(history_.current() + 1);
}

void Editor::goToStep(std::size_t step)
{
    const unsigned version = history_.version();
    evaluateAll();
    history_.record(graph_, projectNodes());
    if (history_.version() == version)  // khác tức là vừa có thêm một bước, danh sách người dùng thấy đã cũ
        restoreStep(step);
}

void Editor::restoreStep(std::size_t step)
{
    std::vector<ProjectNode> nodes = projectNodes();
    history_.goTo(step, graph_, nodes, types_);
    restorePlaced(nodes);
}

void Editor::restorePlaced(const std::vector<ProjectNode>& nodes)
{
    queue_.clear();  // các node vừa đổi, đừng chạy tiếp việc của trạng thái cũ
    placed_.clear();
    for (const ProjectNode& node : nodes)
        placed_.push_back({node.id, node.type, ImVec2(node.x, node.y), node.group, node.shape});
    // Nhóm đang mở có thể vừa biến mất.
    if (view_ != 0 && graph_.find(view_) == nullptr)
        showGroup(0);
    std::erase_if(selection_, [this](NodeId id) { return graph_.find(id) == nullptr || !shown(placedOf(id)); });
    hex_.node = 0;
    textEdit_ = 0;
    rename_ = 0;
}

void Editor::clickHex(NodeId id, int input, std::size_t index, bool follow, int columns)
{
    const bool extend = ImGui::GetIO().KeyShift && hex_.left == id && hex_.input == input;
    hex_ = {id, input, hex_.cursor, follow, columns};
    if (graph_.find(id)->body() == BodyKind::State) {
        hex_.cursor = {index, -1};
        return;
    }
    moveHex(graph_.find(id)->inputs()[input].local.size(), hex_.cursor, index, extend);
}

// Phím khi con trỏ đang ở trong một lưới hex nhập được.
// Nhập vào lưới của node State.
void Editor::handleStateKeys(Node& node)
{
    const std::optional<StateShape> shape = shapeOf(node.outputValue(0));
    if (!shape)
        return;
    const ImGuiIO& io = ImGui::GetIO();
    HexCursor& cursor = hex_.cursor;
    const auto last = static_cast<std::size_t>(shape->size()) - 1;
    const auto columns = static_cast<std::size_t>(hex_.columns);
    std::optional<std::size_t> target;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
        target = cursor.index - std::min<std::size_t>(cursor.index, 1);
    else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
        target = cursor.index + 1;
    else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        target = cursor.index >= columns ? cursor.index - columns : cursor.index;
    else if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        target = cursor.index + columns <= last ? cursor.index + columns : cursor.index;
    else if (ImGui::IsKeyPressed(ImGuiKey_Home))
        target = 0;
    else if (ImGui::IsKeyPressed(ImGuiKey_End))
        target = last;
    if (target) {
        cursor = {std::min(*target, last), -1};
        hex_.follow = true;
        return;
    }

    Bytes data = stateData(node.outputValue(0));
    bool changed = false;
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false)) {
        ImGui::SetClipboardText(stateText(*shape, data, shape->matrix ? shape->cols : hex_.columns).c_str());
        return;
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) {
        const char* text = ImGui::GetClipboardText();
        changed = pasteState(*shape, data, cursor, text != nullptr ? text : "");
        if (!changed)
            notify("The clipboard does not hold elements of this size", true);
    } else if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) {
        changed = backspaceState(*shape, data, cursor);
    } else if (ImGui::IsKeyPressed(ImGuiKey_Delete)) {
        changed = cursor.index <= last;
        if (changed)
            setStateElement(*shape, data, shape->elementOf(static_cast<int>(cursor.index)), 0);
        cursor.nibble = -1;
    } else if (!io.KeyCtrl) {
        for (const ImWchar c : io.InputQueueCharacters)
            changed |= typeState(*shape, data, cursor, c);
    }
    if (!changed)
        return;
    node.setLocal(0, std::move(data));
    hex_.follow = true;
}

void Editor::handleHexKeys(Node& node)
{
    if (node.body() == BodyKind::State) {
        handleStateKeys(node);
        return;
    }
    const ImGuiIO& io = ImGui::GetIO();
    HexCursor& cursor = hex_.cursor;
    const Bytes& local = node.inputs()[hex_.input].local;
    const std::size_t size = local.size();
    const auto columns = static_cast<std::size_t>(hex_.columns);

    std::optional<std::size_t> target;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
        target = cursor.index - std::min<std::size_t>(cursor.index, 1);
    else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
        target = cursor.index + 1;
    else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        target = cursor.index >= columns ? cursor.index - columns : cursor.index;
    else if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        target = cursor.index + columns;
    else if (ImGui::IsKeyPressed(ImGuiKey_Home))
        target = 0;
    else if (ImGui::IsKeyPressed(ImGuiKey_End))
        target = size;
    if (target) {
        moveHex(size, cursor, *target, io.KeyShift);
        hex_.follow = true;
        return;
    }

    const bool cut = io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_X, false);
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A, false) && size > 0) {
        cursor = {size - 1, -1, 0};
        return;
    }
    if (cut || (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false))) {
        const auto [begin, end] = hexRange(size, cursor);
        if (begin == end)
            return;
        ImGui::SetClipboardText(hexText(Bytes(local.begin() + static_cast<std::ptrdiff_t>(begin),
                                              local.begin() + static_cast<std::ptrdiff_t>(end)), " ").c_str());
        if (!cut)
            return;
    }
    const bool paste = io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false);
    const bool backspace = ImGui::IsKeyPressed(ImGuiKey_Backspace);
    const bool erase = cut || ImGui::IsKeyPressed(ImGuiKey_Delete);
    if (io.InputQueueCharacters.empty() && !paste && !backspace && !erase)
        return;

    std::optional<Bytes> pasted;
    if (paste) {
        const char* text = ImGui::GetClipboardText();
        pasted = parseHex(text != nullptr ? text : "");
        if (!pasted) {
            notify("The clipboard does not hold hex bytes", true);
            return;
        }
    }
    Bytes data = local;
    bool changed = paste;
    if (pasted)
        insertHex(data, cursor, *pasted);
    else if (erase)
        changed = eraseHex(data, cursor);
    else if (backspace)
        changed = backspaceHex(data, cursor);
    else
        for (const ImWchar c : io.InputQueueCharacters)
            changed |= typeHex(data, cursor, c);
    if (changed)
        node.setLocal(hex_.input, std::move(data));
    hex_.follow = true;
}
