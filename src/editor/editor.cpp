#include "editor/editor.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

#include "editor/node_view.h"
#include "editor/widgets.h"
#include "portable-file-dialogs.h"
#include "project/group.h"
#include "project/samples.h"

namespace {

// Đường dẫn gợi ý cho dialog lưu file, luôn có tên file. Nếu để rỗng, zenity lấy tên thư mục hiện tại
// làm tên file, và bấm lưu chỉ mở thư mục đó thay vì tạo file.
std::string suggestedSavePath(const std::string& current, const char* name)
{
    std::error_code ec;
    std::filesystem::path path = current.empty() ? std::filesystem::current_path(ec) : std::filesystem::path(current);
    if (std::filesystem::is_directory(path, ec))
        path /= name;
    return path.string();
}

}  // namespace

Editor::Editor(const std::vector<NodeType>& types, std::filesystem::path settingsFile)
    : types_(types), finder_(types), settingsFile_(std::move(settingsFile)), settings_(loadSettings(settingsFile_))
{
    groupsFolder_ = settingsFile_.parent_path() / "groups";
    savedGroups_ = listGroups(groupsFolder_);
    const std::filesystem::path drafts = settingsFile_.parent_path() / "drafts";
    leftDrafts_ = leftDrafts(drafts);
    draftFile_ = newDraftFile(drafts);
    applyTheme();
}

Editor::~Editor()
{
    // Đóng dialog còn mở, nếu không destructor của nó sẽ chờ người dùng.
    if (openFile_)
        openFile_->kill();
    if (saveFile_)
        saveFile_->kill();
    // Tới được đây là app đóng đàng hoàng, người dùng đã được hỏi về thay đổi chưa lưu.
    std::error_code ec;
    if (drafted_)
        std::filesystem::remove(draftFile_, ec);
}

void Editor::applyTheme()
{
    theme_ = themes[static_cast<std::size_t>(settings_.theme)].make();
    applyColors(theme_);
}

double Editor::waitTime() const
{
    if (animating_ || redraw_ || !droppedFiles_.empty() || !queue_.empty() || command_ || openGroup_ || paletteRun_ || palette_.open || openSettings_ || openSlowNodes_ || openHistory_ || wantPicture_ || ImGui::IsAnyMouseDown())
        return 0;
    const bool busy = std::any_of(graph_.nodes().begin(), graph_.nodes().end(), [](const auto& n) { return n.second->busy(); });
    if (busy || bytes_.studying.valid() || bytes_.mapping.valid() || openFile_ || saveFile_)
        return 0.03;
    if (ImGui::GetIO().WantTextInput || ImGui::GetTime() < noticeUntil_)  // con trỏ nhấp nháy, thông báo tự tắt
        return 0.1;
    return 1;  // tự lưu bản nháp
}

void Editor::frame(float scale)
{
    scale_ = scale;
    // Click bất kỳ đâu thì rời ô hex; click trúng một ô sẽ chọn lại ngay trong frame này.
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        hex_.left = std::exchange(hex_.node, 0);

    redraw_ = false;
    pollDialog();
    if (openGroup_)
        showGroup(*std::exchange(openGroup_, std::nullopt));
    if (paletteRun_)
        std::exchange(paletteRun_, nullptr)();
    handleKeys();
    if (ImGui::GetTime() >= nextCheck_) {
        nextCheck_ = ImGui::GetTime() + 1;
        for (const auto& entry : graph_.nodes())
            entry.second->checkOutside();
    }
    evaluateAll();
    runQueued(graph_, projectNodes(), types_, queue_);
    recordHistory();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 pos = viewport->WorkPos;
    const float footer = theme_.footerHeight * scale;
    const ImVec2 size(viewport->WorkSize.x, std::max(viewport->WorkSize.y - footer, 1.0f));
    // Cửa sổ hẹp thì panel hẹp lại, để canvas luôn còn chỗ.
    const float library = std::min(static_cast<float>(settings_.libraryWidth) * scale, std::max(size.x * 0.35f, minLibraryWidth * scale));
    if (resizingLibrary_)  // mép trái canvas thay đổi: bù lại để các node đứng yên trên màn hình
        pan_.x -= (library - libraryPixels_) / worldScale();
    libraryPixels_ = library;
    const float left = libraryCollapsed_ ? 0.0f : library;
    const float fullRight = std::min(static_cast<float>(settings_.propertiesWidth) * scale, std::max(size.x * 0.6f, minPropertiesWidth * scale));
    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
                                       | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
    constexpr ImGuiWindowFlags panelFlags = flags & ~ImGuiWindowFlags_NoScrollbar;  // nội dung dài thì cuộn

    // Panel thuộc tính vẽ trước canvas: ô text đang nhập kịp ghi giá trị trước khi đổi node đang chọn.
    updatePropertiesVisibility((size.x - left - fullRight) / worldScale());
    const float right = propertiesShown_ ? fullRight : 0.0f;
    if (propertiesShown_) {
        ImGui::SetNextWindowPos(ImVec2(pos.x + size.x - right, pos.y));
        ImGui::SetNextWindowSize(ImVec2(right, size.y));
        // Không giành focus khi hiện ra, nếu không ô text vừa click trên canvas sẽ mất focus.
        ImGui::Begin("Properties", nullptr, panelFlags | ImGuiWindowFlags_NoFocusOnAppearing);
        drawProperties();
        ImGui::End();
    }

    if (!libraryCollapsed_) {
        ImGui::SetNextWindowPos(pos);
        ImGui::SetNextWindowSize(ImVec2(left, size.y));
        ImGui::Begin("Library", nullptr, panelFlags | ImGuiWindowFlags_NoFocusOnAppearing);
        drawLibrary();
        ImGui::End();
    }

    ImGui::SetNextWindowPos(ImVec2(pos.x + left, pos.y));
    ImGui::SetNextWindowSize(ImVec2(std::max(size.x - left - right, 1.0f), size.y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("Canvas", nullptr, flags | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    drawCanvas();
    ImGui::End();

    if (!libraryCollapsed_)
        drawPanelEdge("Left edge", ImVec2(pos.x + left, pos.y), size.y, true);
    if (propertiesShown_)
        drawPanelEdge("Right edge", ImVec2(pos.x + size.x - right, pos.y), size.y, false);

    ImGui::SetNextWindowPos(ImVec2(pos.x, pos.y + size.y));
    ImGui::SetNextWindowSize(ImVec2(size.x, footer));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
    ImGui::Begin("Footer", nullptr, flags | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::PopStyleVar(3);
    drawFooter();
    ImGui::End();

    if (command_)
        runCommand(*std::exchange(command_, std::nullopt));
    if (std::exchange(wantPicture_, false)) {
        picture_ = makePicture();
        if (!picture_)
            notify("There is nothing to export", true);
    }
    updateDraft();
}

// Panel thuộc tính chỉ hiện khi có node được chọn và người dùng không đóng nó.
// canvasWidth: chiều rộng canvas khi panel mở, tọa độ world.
void Editor::updatePropertiesVisibility(float canvasWidth)
{
    if (selection_.empty() || propertiesCollapsed_) {
        propertiesShown_ = false;
        return;
    }
    // Chờ thả chuột để panel không bật ra giữa lúc đang kéo.
    if (propertiesShown_ || ImGui::IsMouseDown(ImGuiMouseButton_Left))
        return;
    propertiesShown_ = true;

    // Node vừa chọn nằm dưới chỗ panel hiện ra: dời canvas để vẫn nhìn thấy nó.
    if (selection_.size() == 1) {
        const auto it = std::find_if(placed_.begin(), placed_.end(),
                                     [this](const Placed& p) { return selection_.contains(p.id); });
        const float hidden = it->pos.x + pan_.x + std::max(theme_.nodeWidth, it->shape.width) + 24.0f - canvasWidth;
        pan_.x -= std::max(hidden, 0.0f);
    }
}

// Dải mảnh ở mép panel, phía canvas, để kéo đổi bề rộng. Double-click trở về mặc định.
void Editor::drawPanelEdge(const char* name, ImVec2 corner, float height, bool leftSide)
{
    const float thick = 5.0f * scale_;
    int& width = leftSide ? settings_.libraryWidth : settings_.propertiesWidth;
    ImGui::SetNextWindowPos(ImVec2(leftSide ? corner.x : corner.x - thick, corner.y));
    ImGui::SetNextWindowSize(ImVec2(thick, height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
    ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
                                    | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar(3);
    ImGui::InvisibleButton("edge", ImVec2(thick, height));
    if (ImGui::IsItemActivated())
        edgeFrom_ = width;
    const bool active = ImGui::IsItemActive();
    if (leftSide)
        resizingLibrary_ = active;
    if (active || ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), withAlpha(theme_.borderSelected, active ? 200 : 110));
    }
    if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        const float moved = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x / scale_;
        width = std::clamp(edgeFrom_ + static_cast<int>(leftSide ? moved : -moved), leftSide ? minLibraryWidth : minPropertiesWidth,
                           leftSide ? maxLibraryWidth : maxPropertiesWidth);
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        width = leftSide ? Settings{}.libraryWidth : Settings{}.propertiesWidth;
    if (ImGui::IsItemDeactivated() && !saveSettings(settingsFile_, settings_))
        notify("Cannot save settings to " + settingsFile_.string(), true);
    ImGui::End();
}

void Editor::toggleLibrary()
{
    libraryCollapsed_ = !libraryCollapsed_;
    // Mép trái canvas thay đổi: bù lại để các node đứng yên trên màn hình.
    const float width = libraryPixels_ / worldScale();
    pan_.x += libraryCollapsed_ ? width : -width;
}

// anchor: điểm đứng yên khi zoom, tính bằng pixel từ góc canvas.
void Editor::setZoom(float zoom, ImVec2 anchor)
{
    const float before = worldScale();
    zoom_ = std::clamp(zoom, minZoom, maxZoom);
    const float after = worldScale();
    pan_.x += anchor.x / after - anchor.x / before;
    pan_.y += anchor.y / after - anchor.y / before;
}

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
    const auto type = std::find_if(types_.begin(), types_.end(), [](const NodeType& t) { return t.icon == NodeIcon::ReadFile; });
    std::set<NodeId> added;
    ImVec2 pos(pointer_.x - theme_.nodeWidth * 0.5f, pointer_.y - theme_.headerHeight * 0.5f);
    for (const std::string& path : paths) {
        std::error_code ec;
        if (std::filesystem::is_directory(path, ec)) {
            notify(std::filesystem::path(path).filename().string() + " is a folder", true);
            continue;
        }
        addNode(static_cast<int>(type - types_.begin()), pos);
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

int Editor::typeOf(NodeId id) const
{
    return placedOf(id).type;
}

const Editor::Placed& Editor::placedOf(NodeId id) const
{
    return *std::find_if(placed_.begin(), placed_.end(), [id](const Placed& p) { return p.id == id; });
}

void Editor::removeSelected()
{
    std::vector<ProjectNode> nodes = projectNodes();
    removeNodes(graph_, nodes, selection_);
    restorePlaced(nodes);
    dragNode_ = 0;
    wireDrag_.reset();
    marquee_.reset();
}

// Bản sao giữ giá trị và công tắc, không giữ dây nối.
// Giữ phím mũi tên để dịch các node đang chọn; cả lần giữ là một bước hoàn tác.
bool Editor::nudging() const
{
    if (selection_.empty() || hex_.node != 0 || ImGui::GetIO().WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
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

// Mở một nhóm, 0 = ra ngoài cùng. Lần đầu mở thì đưa mọi node bên trong vào tầm nhìn.
void Editor::showGroup(NodeId group)
{
    places_[view_] = {pan_, zoom_};
    view_ = group;
    selection_.clear();
    hex_.node = 0;
    textEdit_ = 0;
    rename_ = 0;
    dragNode_ = 0;
    wireDrag_.reset();
    marquee_.reset();
    minimapDrag_.reset();
    if (const auto place = places_.find(group); place != places_.end()) {
        pan_ = place->second.pan;
        zoom_ = place->second.zoom;
    } else {
        fitView();
    }
}

// Các nhóm từ ngoài vào tới nhóm đang mở.
std::vector<NodeId> Editor::groupPath() const
{
    std::vector<NodeId> path;
    for (NodeId id = view_; id != 0; id = placedOf(id).group)
        path.insert(path.begin(), id);
    return path;
}

// Dây có hiện ở nhóm đang mở không.
bool Editor::touches(const Link& link, const std::set<NodeId>& boxes) const
{
    return boxes.contains(boxOf(graph_, placed_, link.from, false)) || boxes.contains(boxOf(graph_, placed_, link.to, true));
}

// Lỗi của node đầu tiên bị lỗi bên trong nhóm.
std::string Editor::groupError(NodeId group) const
{
    for (const NodeId id : withContents(placed_, {group})) {
        const Node& node = *graph_.nodes().at(id);
        if (!node.error().empty() && !errorSkipped(graph_, projectNodes(), id, group))
            return (node.groupRole() == GroupRole::Outputs ? "" : titleOf(id) + ": ") + node.error();
    }
    return {};
}

// Tiêu đề đầy đủ để dùng ngoài canvas.
std::string Editor::titleOf(NodeId id) const
{
    const Node& node = *graph_.nodes().at(id);
    if (!node.name().empty())
        return node.name();
    const std::string purpose = purposeOf(graph_, id);
    return purpose.empty() ? node.label() : node.label() + " \u2192 " + purpose;
}

bool Editor::renamable(NodeId id) const
{
    const GroupRole role = graph_.nodes().at(id)->groupRole();
    return !isNote(id) && (role == GroupRole::None || role == GroupRole::Shell);
}

void Editor::startRename(NodeId id)
{
    rename_ = id;
    renameFocus_ = true;
}

NodeView Editor::viewOf(const Placed& p, bool purpose) const
{
    const Node& node = *graph_.nodes().at(p.id);
    std::string action = node.actionLabel() != nullptr ? node.actionLabel() : "";
    bool canAct = node.canAct();
    const bool named = !node.name().empty() && !isNote(p.id);
    const auto view = [&](NodeId input, NodeId output, std::string message, bool failed, bool inactive) {
        return NodeView{p.id,   input,  output,  node, *graph_.nodes().at(input), *graph_.nodes().at(output),
                        std::move(message), failed, inactive, p.shape,
                        named ? node.name() : node.label(), named || !purpose ? std::string() : purposeOf(graph_, p.id),
                        named && node.groupRole() == GroupRole::None ? node.label() : std::string(), action, canAct};
    };
    if (node.groupRole() == GroupRole::Shell) {
        const NodeId in = endOf(graph_, placed_, p.id, GroupRole::Inputs);
        const NodeId out = endOf(graph_, placed_, p.id, GroupRole::Outputs);
        const Node& results = *graph_.nodes().at(out);
        int visible = 0;
        int waiting = 0;
        int inactive = 0;
        for (int i = 0; i < static_cast<int>(results.outputs().size()); ++i) {
            if (!results.outputs()[i].visible)
                continue;
            ++visible;
            waiting += results.outputState(i) == OutputState::Waiting ? 1 : 0;
            inactive += results.outputState(i) == OutputState::Inactive ? 1 : 0;
        }
        const std::string error = groupError(p.id);
        const bool off = visible > 0 && inactive == visible;

        // Nút của khung chạy mọi hành động bên trong. Chỉ có một thì khung hiện như chính node đó.
        const std::vector<NodeId> actions = actionsIn(graph_, placed_, p.id);
        bool working = false;
        bool sameLabel = true;
        canAct = false;
        for (const NodeId id : actions) {
            const Node& inner = *graph_.nodes().at(id);
            working = working || inner.busy() || std::find(queue_.begin(), queue_.end(), id) != queue_.end();
            canAct = canAct || inner.canAct();
            sameLabel = sameLabel && std::string(inner.actionLabel()) == graph_.nodes().at(actions[0])->actionLabel();
        }
        canAct = canAct && !working;
        if (!actions.empty())
            action = sameLabel ? graph_.nodes().at(actions[0])->actionLabel() : "Run";
        if (actions.size() > 1)
            action += " all (" + std::to_string(actions.size()) + ")";
        // Đang lặp, hoặc lặp dở thì bị dừng: nút của khung điều khiển việc lặp.
        if (results.actionLabel() != nullptr) {
            action = results.actionLabel();
            canAct = true;
        }
        const std::string repeating = results.choices()[0].selected == 0  ? ""
                                      : !results.progress().empty() ? results.progress()
                                                                    : results.status();
        const std::string status = !repeating.empty()    ? repeating
                                   : working             ? "Working..."
                                   : actions.size() == 1 ? graph_.nodes().at(actions[0])->status()
                                                         : "";
        return view(in, out,
                    !error.empty()                   ? error
                    : off                            ? "Inactive branch"
                    : working                        ? status
                    : waiting > 0 && status.empty()  ? "Waiting for input"
                                                     : status,
                    !error.empty(), off);
    }
    const std::string message = !node.error().empty() ? node.error()
                                : node.inactive()     ? "Inactive branch"
                                : node.waiting()      ? "Waiting for input"
                                : node.busy() && !node.progress().empty() ? node.progress()
                                                                          : node.status();
    // Bên trong nhóm, Inputs chỉ có port ra và Outputs chỉ có port vào. Khung nhóm không có port nào.
    const NodeId input = node.groupRole() == GroupRole::Inputs ? p.group : p.id;
    const NodeId output = node.groupRole() == GroupRole::Outputs ? p.group : p.id;
    return view(input, output, message, !node.error().empty(), node.inactive());
}

void Editor::copySelected()
{
    clipboard_ = Project{};
    clipboardIds_ = copyNodes(graph_, projectNodes(), selection_, true, clipboard_.graph, clipboard_.nodes, 0, 0.0f, types_);
}

// Đặt các node đã chép vào nhóm đang mở, giữa chúng là con trỏ chuột.
void Editor::paste()
{
    if (clipboardIds_.empty())
        return;
    ImVec4 box(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (const ProjectNode& p : clipboard_.nodes)
        if (clipboardIds_.contains(p.id))
            box = ImVec4(std::min(box.x, p.x), std::min(box.y, p.y), std::max(box.z, p.x), std::max(box.w, p.y));
    ImVec2 move(pointer_.x - (box.x + box.z + theme_.nodeWidth) * 0.5f,
                pointer_.y - (box.y + box.w + theme_.headerHeight) * 0.5f);
    // Dán nhiều lần tại một chỗ thì xếp lệch nhau.
    const auto taken = [&] {
        return std::any_of(placed_.begin(), placed_.end(), [&](const Placed& p) {
            return shown(p) && std::any_of(clipboard_.nodes.begin(), clipboard_.nodes.end(), [&](const ProjectNode& c) {
                return clipboardIds_.contains(c.id) && std::abs(c.x + move.x - p.pos.x) < 1.0f
                       && std::abs(c.y + move.y - p.pos.y) < 1.0f;
            });
        });
    };
    while (taken())
        move = ImVec2(move.x + 24.0f, move.y + 24.0f);

    insertNodes(clipboard_, clipboardIds_, move);
}

// Chép ids từ source vào nhóm đang mở, dời đi một khoảng, rồi chọn chúng.
void Editor::insertNodes(const Project& source, const std::set<NodeId>& ids, ImVec2 move)
{
    std::vector<ProjectNode> nodes = projectNodes();
    selection_ = copyNodes(source.graph, source.nodes, ids, true, graph_, nodes, view_, 0.0f, types_);
    for (ProjectNode& p : nodes) {
        if (selection_.contains(p.id)) {
            p.x += move.x;
            p.y += move.y;
        }
    }
    restorePlaced(nodes);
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
    else
        graph_.find(id)->runAction();
}

void Editor::evaluateAll()
{
    evaluateGroups(graph_, projectNodes(), types_);
}

std::vector<ProjectNode> Editor::projectNodes() const
{
    std::vector<ProjectNode> nodes;
    for (const Placed& p : placed_)
        nodes.push_back({p.id, p.type, p.pos.x, p.pos.y, p.group, p.shape});
    return nodes;
}

// Một lần kéo hoặc một lần nhập text là một bước, nên chờ thao tác xong mới ghi.
void Editor::recordHistory()
{
    if (dragNode_ != 0 || wireDrag_ || nudging())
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
    std::vector<ProjectNode> nodes = projectNodes();
    history_.undo(graph_, nodes, types_);
    restorePlaced(nodes);
}

void Editor::goToStep(std::size_t step)
{
    const unsigned version = history_.version();
    evaluateAll();
    history_.record(graph_, projectNodes());
    if (history_.version() != version)  // vừa có thêm một bước, danh sách người dùng thấy đã cũ
        return;
    std::vector<ProjectNode> nodes = projectNodes();
    history_.goTo(step, graph_, nodes, types_);
    restorePlaced(nodes);
}

void Editor::redo()
{
    evaluateAll();
    history_.record(graph_, projectNodes());
    std::vector<ProjectNode> nodes = projectNodes();
    history_.redo(graph_, nodes, types_);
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

void Editor::handleKeys()
{
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
        return;
    const bool dragging = ImGui::IsMouseDown(ImGuiMouseButton_Left) || dragNode_ != 0 || wireDrag_;
    if (io.KeyCtrl && !dragging) {
        if (ImGui::IsKeyPressed(ImGuiKey_S, false))
            command_ = io.KeyShift ? ProjectCommand::SaveAs : ProjectCommand::Save;
        else if (ImGui::IsKeyPressed(ImGuiKey_O, false))
            command_ = ProjectCommand::Open;
        else if (ImGui::IsKeyPressed(ImGuiKey_N, false))
            command_ = ProjectCommand::New;
        else if (ImGui::IsKeyPressed(ImGuiKey_P, false) || ImGui::IsKeyPressed(ImGuiKey_F, false))
            openPalette();
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F1, false))
        showShortcuts();
    // Đang nhập text thì Ctrl+Z là của ô text.
    if (io.WantTextInput)
        return;

    if (io.KeyCtrl && !dragging) {
        if (ImGui::IsKeyPressed(ImGuiKey_H, false))
            openHistory_ = true;
        else if (ImGui::IsKeyPressed(ImGuiKey_Y) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z)))
            redo();
        else if (ImGui::IsKeyPressed(ImGuiKey_Z))
            undo();
        else if (ImGui::IsKeyPressed(ImGuiKey_G, false)) {
            if (io.KeyShift)
                ungroupSelected();
            else if (canGroup())
                groupSelected();
        }
    }

    Node* node = graph_.find(hex_.node);
    if (node == nullptr || graph_.linkTo(hex_.node, hex_.input) != nullptr) {
        // Không đang nhập ô hex nào: Delete xóa các node đang chọn.
        if (!selection_.empty() && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
            removeSelected();
        if (dragging)
            return;
        if (!io.KeyCtrl) {
            nudgeSelected();
            if (ImGui::IsKeyPressed(ImGuiKey_F, false))
                fitView();
            if (ImGui::IsKeyPressed(ImGuiKey_F2, false) && selection_.size() == 1 && renamable(*selection_.begin()))
                startRename(*selection_.begin());
        } else if (ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            selectAll();
        } else if (ImGui::IsKeyPressed(ImGuiKey_L, false)) {
            arrangeNodes();
        } else if (ImGui::IsKeyPressed(ImGuiKey_C, false) && canGroup()) {
            copySelected();
        } else if (ImGui::IsKeyPressed(ImGuiKey_X, false) && canGroup()) {
            copySelected();
            removeSelected();
        } else if (ImGui::IsKeyPressed(ImGuiKey_D, false) && canGroup()) {
            duplicateSelected();
        } else if (ImGui::IsKeyPressed(ImGuiKey_V, false)) {
            paste();
        }
        return;
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        hex_.node = 0;
    else
        handleHexKeys(*node);
}

void Editor::clickHex(NodeId id, int input, std::size_t index, bool follow, int columns)
{
    const bool extend = ImGui::GetIO().KeyShift && hex_.left == id && hex_.input == input;
    hex_ = {id, input, hex_.cursor, follow, columns};
    moveHex(graph_.find(id)->inputs()[input].local.size(), hex_.cursor, index, extend);
}

// Phím khi con trỏ đang ở trong một lưới hex nhập được.
void Editor::handleHexKeys(Node& node)
{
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

void Editor::openDialog(NodeId id, int input)
{
    if (openFile_ || saveFile_)
        return;
    if (!pfd::settings::available()) {
        dialogMessage_ = "No file dialog found (install zenity). Type the path here instead.";
        selection_ = {id};
        propertiesCollapsed_ = false;
        return;
    }

    dialogPurpose_ = DialogPurpose::NodePath;
    dialogNode_ = id;
    dialogInput_ = input;
    const Node& node = *graph_.find(id);
    const std::string current = toString(node.inputs()[input].local);
    if (node.inputs()[input].kind == InputKind::SavePath)
        saveFile_ = std::make_unique<pfd::save_file>("Save file", suggestedSavePath(current, "untitled.bin"));
    else
        openFile_ = std::make_unique<pfd::open_file>("Open file", current);
}

// Trả về false nếu không mở được dialog.
bool Editor::openProjectDialog(DialogPurpose purpose)
{
    if (openFile_ || saveFile_) {
        notify("Close the open file dialog first", true);
        return false;
    }
    if (!pfd::settings::available()) {
        notify("No file dialog found: install zenity", true);
        return false;
    }
    dialogPurpose_ = purpose;
    if (purpose == DialogPurpose::SaveCsv) {
        saveFile_ = std::make_unique<pfd::save_file>("Save table", "rounds.csv", std::vector<std::string>{"CSV", "*.csv", "All files", "*"});
        return true;
    }
    if (purpose == DialogPurpose::SaveBytes) {
        saveFile_ = std::make_unique<pfd::save_file>("Save bytes", "data.bin");
        return true;
    }
    if (purpose == DialogPurpose::SavePicture) {
        saveFile_ = std::make_unique<pfd::save_file>("Export image", projectName() + ".png", std::vector<std::string>{"PNG image", "*.png", "All files", "*"});
        return true;
    }
    const std::vector<std::string> filters = {"XorBench project", "*.json", "All files", "*"};
    if (purpose == DialogPurpose::OpenProject)
        openFile_ = std::make_unique<pfd::open_file>("Open project", projectFile_.string(), filters);
    else
        saveFile_ = std::make_unique<pfd::save_file>("Save project",
                                                     suggestedSavePath(projectFile_.string(), "project.json"), filters);
    return true;
}

void Editor::pollDialog()
{
    if (openFile_ && openFile_->ready(0)) {
        const auto result = openFile_->result();
        openFile_.reset();
        if (!result.empty())
            finishDialog(result.front());
    }
    if (saveFile_ && saveFile_->ready(0)) {
        const std::string path = saveFile_->result();
        saveFile_.reset();
        if (!path.empty())
            finishDialog(path);
        else if (savingPending_)
            cancelPending();
    }
}

void Editor::finishDialog(const std::string& path)
{
    switch (dialogPurpose_) {
    case DialogPurpose::NodePath:
        setPath(path);
        break;
    case DialogPurpose::OpenProject:
        openFrom(path);
        break;
    case DialogPurpose::SaveCsv:
    case DialogPurpose::SaveBytes:
    case DialogPurpose::SavePicture: {
        const bool saved = replaceFile(path, exported_);
        notify((saved ? "Saved " : "Cannot write ") + path, !saved);
        exported_.clear();
        break;
    }
    case DialogPurpose::SaveProject: {
        const bool saved = saveTo(path);
        if (savingPending_)
            saved ? finishPending() : cancelPending();
        break;
    }
    }
}

void Editor::runCommand(ProjectCommand command)
{
    switch (command) {
    case ProjectCommand::Open:
        openProjectDialog(DialogPurpose::OpenProject);
        break;
    case ProjectCommand::OpenRecent:
        if (std::error_code ec; !std::filesystem::exists(recentPath_, ec)) {
            std::erase(settings_.recent, recentPath_.string());
            saveSettings(settingsFile_, settings_);
        }
        openFrom(recentPath_.string());  // file không còn thì hàm này báo lỗi
        break;
    case ProjectCommand::Save:
        if (!projectFile_.empty()) {
            saveTo(projectFile_);
            break;
        }
        [[fallthrough]];
    case ProjectCommand::SaveAs:
        openProjectDialog(DialogPurpose::SaveProject);
        break;
    case ProjectCommand::New:
    case ProjectCommand::Quit:
        leaveProject(command);
        break;
    }
}

// Không có giá trị nếu không đọc được; người dùng đã được báo.
std::optional<Project> Editor::readProject(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    if (!in) {
        notify("Cannot read " + path.string(), true);
        return std::nullopt;
    }
    try {
        return importProject(text, types_);
    } catch (const std::exception& e) {
        notify("Cannot open " + path.filename().string() + ": " + e.what(), true);
        return std::nullopt;
    }
}

// Mở như một project chưa lưu lần nào.
void Editor::openSample(int index)
{
    pendingProject_ = importProject(samples()[static_cast<std::size_t>(index)].project, types_);
    pendingFile_.clear();
    leaveProject(ProjectCommand::Open);
}

void Editor::openFrom(const std::string& path)
{
    std::optional<Project> project = readProject(path);
    if (!project)
        return;
    pendingProject_ = std::move(project);
    pendingFile_ = path;
    leaveProject(ProjectCommand::Open);
}

std::string Editor::projectText()
{
    evaluateAll();  // ngắt các dây ở port vừa bị ẩn
    // Project cần sở hữu graph, nên mượn graph hiện tại trong lúc xuất.
    Project project;
    for (const PortRef& p : watchedNow())
        project.watched.push_back({p.node, p.port});
    for (const MarkedPort& m : marked_)
        if (graph_.nodes().contains(m.node) && !m.marks.empty())
            project.marked.push_back(m);
    project.graph = std::move(graph_);
    const ViewPlace place = view_ == 0 ? ViewPlace{pan_, zoom_} : places_.at(0);
    project.panX = place.pan.x;
    project.panY = place.pan.y;
    project.zoom = place.zoom;
    project.nodes = projectNodes();
    project.wires = WireSettings{settings_.wire, settings_.flow};
    std::string text = exportProject(project, types_);
    graph_ = std::move(project.graph);
    return text;
}

bool Editor::saveTo(const std::filesystem::path& path)
{
    const std::string text = projectText();
    if (!replaceFile(path, text)) {
        notify("Cannot write " + path.string(), true);
        return false;
    }
    projectFile_ = path;
    history_.markSaved(graph_, projectNodes());
    savedMarks_ = marked_;
    rememberProject();
    notify("Saved " + path.string(), false);
    return true;
}

// Project lưu cách hiện dây khác với settings hiện tại.
bool Editor::otherWires(const Project& project) const
{
    return project.wires && *project.wires != WireSettings{settings_.wire, settings_.flow};
}

// Rời project hiện tại để New, Open hoặc Quit; drawProjectPrompt() hỏi nếu cần.
void Editor::rememberProject()
{
    addRecent(settings_, projectFile_);
    if (!saveSettings(settingsFile_, settings_))
        notify("Cannot save settings to " + settingsFile_.string(), true);
}

// Khi có thay đổi chưa lưu thì ghi bản nháp, cách nhau ít nhất 10 giây. Không còn gì chưa lưu thì xóa nó.
void Editor::updateDraft()
{
    if (!modified_) {
        std::error_code ec;
        if (std::exchange(drafted_, false))
            std::filesystem::remove(draftFile_, ec);
        return;
    }
    const bool changed = !drafted_ || draftVersion_ != history_.version() || draftMarks_ != marked_ || ImGui::IsAnyItemActive();
    const bool dragging = dragNode_ != 0 || resizeNote_ != 0 || wireDrag_;
    if (!changed || dragging || ImGui::GetTime() < draftTime_ + 10.0)
        return;
    if (!saveDraft() && !std::exchange(draftFailed_, true))
        notify("Cannot save a draft to " + draftFile_.string(), true);
}

bool Editor::saveDraft()
{
    draftTime_ = ImGui::GetTime();
    draftVersion_ = history_.version();
    draftMarks_ = marked_;
    const bool written = writeDraft(draftFile_, {projectFile_, projectText()});
    drafted_ = drafted_ || written;
    return written;
}

// Mở bản nháp đầu tiên của lần chạy trước như một project có thay đổi chưa lưu.
void Editor::restoreDraft()
{
    const std::filesystem::path file = leftDrafts_.front().file;
    leftDrafts_.clear();
    std::optional<Draft> draft = readDraft(file);
    if (!draft) {
        notify("Cannot read " + file.string(), true);
        return;
    }
    try {
        Project project = importProject(draft->project, types_);
        projectFile_ = draft->original;
        importWires_ = false;
        applyProject(std::move(project));
    } catch (const std::exception& e) {
        notify(std::string("Cannot restore: ") + e.what(), true);
        return;
    }
    history_.markUnsaved();
    modified_ = true;  // updateDraft() còn chạy trong frame này
    // Chỉ bỏ file cũ khi đã có bản nháp mới, để tắt đột ngột lần nữa cũng không mất.
    std::error_code ec;
    if (saveDraft())
        std::filesystem::remove(file, ec);
}

void Editor::leaveProject(ProjectCommand command)
{
    if (command != ProjectCommand::Open)
        pendingProject_.reset();
    pending_ = command;
    savingPending_ = false;
    importWires_ = false;
    if (!needsPrompt())
        finishPending();
}

bool Editor::needsPrompt() const
{
    return isModified() || (pendingProject_ && otherWires(*pendingProject_));
}

// Lưu rồi mới làm tiếp. Lưu không được thì ở lại project hiện tại.
void Editor::savePending()
{
    if (!projectFile_.empty())
        saveTo(projectFile_) ? finishPending() : cancelPending();
    else if (openProjectDialog(DialogPurpose::SaveProject))
        savingPending_ = true;
    else
        cancelPending();
}

void Editor::finishPending()
{
    const ProjectCommand command = *pending_;
    std::optional<Project> project = std::move(pendingProject_);
    cancelPending();
    if (command == ProjectCommand::Quit) {
        closed_ = true;
    } else if (command == ProjectCommand::New) {
        projectFile_.clear();
        applyProject(Project{});
    } else {
        projectFile_ = pendingFile_;
        applyProject(std::move(*project));
        if (projectFile_.empty()) {  // project mẫu
            fitView();
            return;
        }
        rememberProject();
        notify("Opened " + projectFile_.string(), false);
    }
}

void Editor::cancelPending()
{
    pending_.reset();
    pendingProject_.reset();
    savingPending_ = false;
}

void Editor::applyProject(Project project)
{
    graph_ = std::move(project.graph);
    view_ = 0;
    openGroup_.reset();
    places_.clear();
    pan_ = ImVec2(project.panX, project.panY);
    zoom_ = project.zoom;

    // Mọi trạng thái trỏ tới node của project cũ.
    selection_.clear();
    restorePlaced(project.nodes);
    dragNode_ = 0;
    wireDrag_.reset();
    marquee_.reset();
    minimapDrag_.reset();
    flows_.clear();
    watched_.clear();
    for (const WatchedPort& p : project.watched)
        watched_.push_back({p.node, p.port});
    marked_ = std::move(project.marked);
    savedMarks_ = marked_;
    resizeNode_ = 0;
    resizeNote_ = 0;
    carried_.clear();
    addWire_.reset();
    addInto_.reset();
    changing_ = 0;
    menuWire_.reset();
    menuPort_.reset();
    compareWith_.reset();
    remembered_.clear();
    wireUnder_.reset();
    palette_ = {};
    paletteRun_ = nullptr;
    if (viewer_)
        viewer_->node = 0;  // cửa sổ đang mở tự đóng ở lần vẽ tới
    dialogNode_ = 0;
    dialogMessage_.clear();
    evaluateAll();
    // Không undo ngược về project cũ, nếu không Ctrl+S sẽ ghi nội dung cũ vào file mới.
    history_.reset(graph_, projectNodes());

    if (importWires_ && project.wires) {
        settings_.wire = project.wires->style;
        settings_.flow = project.wires->flow;
        if (!saveSettings(settingsFile_, settings_))
            notify("Cannot save settings to " + settingsFile_.string(), true);
    }
}

void Editor::notify(std::string text, bool failed)
{
    notice_ = std::move(text);
    noticeFailed_ = failed;
    noticeUntil_ = ImGui::GetTime() + (failed ? 8.0 : 4.0);
}

void Editor::setPath(const std::string& path)
{
    // Node có thể đã bị xóa hoặc port đã được nối trong lúc dialog mở.
    Node* node = graph_.find(dialogNode_);
    if (node != nullptr && graph_.linkTo(dialogNode_, dialogInput_) == nullptr)
        node->setLocal(dialogInput_, toBytes(path));
}
