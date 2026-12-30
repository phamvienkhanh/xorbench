#include "editor/editor.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <utility>

#include "core/code_trust.h"
#include "core/python.h"

#include "editor/node_view.h"
#include "editor/widgets.h"
#include "portable-file-dialogs.h"
#include "project/group.h"

Editor::Editor(const std::vector<NodeType>& types, std::filesystem::path settingsFile)
    : types_(types), finder_(types), settingsFile_(std::move(settingsFile)), settings_(loadSettings(settingsFile_))
{
    groupsFolder_ = settingsFile_.parent_path() / "groups";
    savedGroups_ = listGroups(groupsFolder_);
    const std::filesystem::path drafts = settingsFile_.parent_path() / "drafts";
    leftDrafts_ = leftDrafts(drafts);
    draftFile_ = newDraftFile(drafts);
    keepTrusted(settingsFile_.parent_path() / "known_code");
    setPythonPath(settings_.pythonPath);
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
    while (!outside_.empty())
        stopOutside(outside_.begin()->first);
}

void Editor::applyTheme()
{
    theme_ = themes[static_cast<std::size_t>(settings_.theme)].make();
    applyColors(theme_);
}

double Editor::waitTime() const
{
    if (animating_ || redraw_ || pythonTest_.valid() || !droppedFiles_.empty() || !queue_.empty() || command_ || openGroup_ || paletteRun_ || palette_.open || openSettings_ || openSlowNodes_ || openHistory_ || openFind_ || wantPicture_ || ImGui::IsAnyMouseDown())
        return 0;
    const bool busy = std::any_of(graph_.nodes().begin(), graph_.nodes().end(), [](const auto& n) { return n.second->busy(); });
    if (busy || tester_.busy() || bytes_.studying.valid() || bytes_.mapping.valid() || openFile_ || saveFile_)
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
        checkOutside();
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
    const float left = settings_.libraryCollapsed ? 0.0f : library;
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
    // Node đang sửa code không còn trong panel.
    if (draftCode_ && (!propertiesShown_ || selection_ != std::set<NodeId>{draftCode_->first}))
        applyCode();

    if (!settings_.libraryCollapsed) {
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

    if (!settings_.libraryCollapsed)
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
        picture_ = wantSequence_ ? makeSequencePicture() : makePicture();
        if (!picture_ && wantReport_)
            saveExport(DialogPurpose::SaveReport, "");  // vẫn lưu được phần chữ
        else if (!picture_)
            notify(std::any_of(placed_.begin(), placed_.end(), [this](const Placed& p) { return shown(p); })
                       ? "The nodes are too far apart for one image"
                       : "There is nothing to export", true);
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
    // Chờ thả chuột để panel không bật ra giữa lúc đang kéo. Lúc vừa thả cũng chờ: canvas còn phải kết thúc
    // thao tác kéo theo vị trí chuột, dời nó trước thì node, dây hay độ rộng đang kéo bị lệch theo.
    if (propertiesShown_ || ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseReleased(ImGuiMouseButton_Left))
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
    if (ImGui::IsItemDeactivated())
        storeSettings();
    ImGui::End();
}

void Editor::toggleLibrary()
{
    settings_.libraryCollapsed = !settings_.libraryCollapsed;
    // Mép trái canvas thay đổi: bù lại để các node đứng yên trên màn hình.
    const float width = libraryPixels_ / worldScale();
    pan_.x += settings_.libraryCollapsed ? width : -width;
    storeSettings();
}

void Editor::rememberWindow(float width, float height, bool maximized)
{
    if (width > 0 && height > 0) {
        settings_.windowWidth = static_cast<int>(std::lround(width));
        settings_.windowHeight = static_cast<int>(std::lround(height));
    }
    settings_.maximized = maximized;
    storeSettings();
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

int Editor::typeNamed(const std::string& name) const
{
    return static_cast<int>(std::find_if(types_.begin(), types_.end(), [&](const NodeType& t) { return t.name == name; }) - types_.begin());
}

int Editor::typeOf(NodeId id) const
{
    return placedOf(id).type;
}

const Editor::Placed& Editor::placedOf(NodeId id) const
{
    return *std::find_if(placed_.begin(), placed_.end(), [id](const Placed& p) { return p.id == id; });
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
        std::string message = !error.empty()                  ? error
                              : off                           ? "Inactive branch"
                              : working                       ? status
                              : waiting > 0 && status.empty() ? "Waiting for input"
                                                              : status;
        if (const std::string tests = testStatus(p.id); !tests.empty())
            message += (message.empty() ? "" : "\n") + tests;
        return view(in, out, std::move(message), !error.empty() || testsFail(p.id), off);
    }
    const std::string message = !node.error().empty() ? node.error()
                                : node.inactive()     ? "Inactive branch"
                                : node.waiting()      ? "Waiting for input"
                                : node.busy() && !node.progress().empty() ? node.progress()
                                                                          : node.status();
    if (node.error().empty() && !node.inactive() && node.protocolRole() != ProtocolRole::None && !isNote(p.id)) {
        const auto peers = protocol_.peers.find(p.id);
        const ProtocolWarning* warning = protocol_.warningOf(p.id);
        const bool sends = node.protocolRole() == ProtocolRole::Send;
        std::string line = warning != nullptr ? warning->text : sends ? "No receiver yet" : "No sender yet";
        if (warning == nullptr && peers != protocol_.peers.end()) {
            line = sends ? "To" : "From";
            for (const std::string& name : peers->second)
                line += (name == *peers->second.begin() ? " " : ", ") + name;
        }
        return view(p.id, p.id, line + (message.empty() ? "" : "\n" + message), warning != nullptr, node.bypassed());
    }
    // Bên trong nhóm, Inputs chỉ có port ra và Outputs chỉ có port vào. Khung nhóm không có port nào.
    const NodeId input = node.groupRole() == GroupRole::Inputs ? p.group : p.id;
    const NodeId output = node.groupRole() == GroupRole::Outputs ? p.group : p.id;
    return view(input, output, message, !node.error().empty(), node.inactive() || (node.bypassed() && node.bypassInput() >= 0));
}

// Dòng thông báo ở cuối node không tính vào vị trí, vì chính nó phụ thuộc kết quả này.
void Editor::updateProtocol()
{
    const std::vector<ProjectNode> nodes = projectNodes();
    const std::set<NodeId> levels = protocolLevels(graph_, nodes);
    std::map<NodeId, NodeBox> boxes;
    for (const Placed& p : placed_)
        if (levels.contains(p.group))
            boxes[p.id] = protocolBox(p);
    Protocol found = checkProtocol(graph_, nodes, boxes);
    redraw_ = redraw_ || found != protocol_;  // panel thuộc tính đã vẽ trước canvas
    protocol_ = std::move(found);
}

NodeBox Editor::protocolBox(const Placed& p) const
{
    NodeView view = viewOf(p, false);
    view.message.clear();
    const ImVec2 size = layoutNode(view, theme_, ImVec2(0, 0), 1.0f).frame.max;
    return {p.pos.x, p.pos.y, size.x, size.y};
}

void Editor::evaluateAll()
{
    evaluateGroups(graph_, projectNodes(), types_);
    tester_.update(graph_, projectNodes(), types_);
}

std::vector<ProjectNode> Editor::projectNodes() const
{
    std::vector<ProjectNode> nodes;
    for (const Placed& p : placed_)
        nodes.push_back({p.id, p.type, p.pos.x, p.pos.y, p.group, p.shape});
    return nodes;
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
        else if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_F, false))
            openFind_ = true;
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
            removeSelected(io.KeyShift);
        if (dragging)
            return;
        if (!io.KeyCtrl) {
            nudgeSelected();
            if (ImGui::IsKeyPressed(ImGuiKey_F, false))
                fitView();
            if (ImGui::IsKeyPressed(ImGuiKey_F2, false) && selection_.size() == 1 && renamable(*selection_.begin()))
                startRename(*selection_.begin());
        } else if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
            walk(ImGuiDir_Left);
        } else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
            walk(ImGuiDir_Right);
        } else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
            walk(ImGuiDir_Up);
        } else if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
            walk(ImGuiDir_Down);
        } else if (ImGui::IsKeyPressed(ImGuiKey_A, false)) {
            selectAll();
        } else if (ImGui::IsKeyPressed(ImGuiKey_L, false)) {
            arrangeNodes();
        } else if (ImGui::IsKeyPressed(ImGuiKey_C, false) && canGroup()) {
            copySelected();
        } else if (ImGui::IsKeyPressed(ImGuiKey_X, false) && canGroup()) {
            copySelected();
            removeSelected();
        } else if (ImGui::IsKeyPressed(ImGuiKey_B, false)) {
            bypassSelected();
        } else if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
            flipSelected();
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

void Editor::storeSettings()
{
    if (!saveSettings(settingsFile_, settings_))
        notify("Cannot save settings to " + settingsFile_.string(), true);
}

void Editor::notify(std::string text, bool failed)
{
    notice_ = std::move(text);
    noticeFailed_ = failed;
    noticeUntil_ = ImGui::GetTime() + (failed ? 8.0 : 4.0);
}
