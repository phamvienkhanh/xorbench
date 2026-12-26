#include "editor/editor.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

#include "core/evaluator.h"
#include "portable-file-dialogs.h"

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
    : types_(types), settingsFile_(std::move(settingsFile)), settings_(loadSettings(settingsFile_))
{
    applyTheme();
    for (const NodeType& type : types_)
        if (std::find(groups_.begin(), groups_.end(), type.group) == groups_.end())
            groups_.push_back(type.group);
}

Editor::~Editor()
{
    // Đóng dialog còn mở, nếu không destructor của nó sẽ chờ người dùng.
    if (openFile_)
        openFile_->kill();
    if (saveFile_)
        saveFile_->kill();
}

void Editor::applyTheme()
{
    theme_ = themes[static_cast<std::size_t>(settings_.theme)].make();
    applyColors(theme_);
}

void Editor::frame(float scale)
{
    scale_ = scale;
    // Click bất kỳ đâu thì rời ô hex; click trúng một ô sẽ chọn lại ngay trong frame này.
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        hex_.node = 0;

    pollDialog();
    handleKeys();
    evaluate(graph_);
    recordHistory();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 pos = viewport->WorkPos;
    const float footer = theme_.footerHeight * scale;
    const ImVec2 size(viewport->WorkSize.x, std::max(viewport->WorkSize.y - footer, 1.0f));
    const float left = libraryCollapsed_ ? 0.0f : theme_.libraryWidth * scale;
    const float fullRight = theme_.propertiesWidth * scale;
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
        const float hidden = it->pos.x + pan_.x + theme_.nodeWidth + 24.0f - canvasWidth;
        pan_.x -= std::max(hidden, 0.0f);
    }
}

void Editor::toggleLibrary()
{
    libraryCollapsed_ = !libraryCollapsed_;
    // Mép trái canvas thay đổi: bù lại để các node đứng yên trên màn hình.
    const float width = theme_.libraryWidth / zoom_;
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

void Editor::addNode(int type, ImVec2 pos)
{
    const NodeId id = graph_.add(types_[type].make());
    placed_.push_back({id, type, pos});
    selection_ = {id};
}

int Editor::typeOf(NodeId id) const
{
    return std::find_if(placed_.begin(), placed_.end(), [id](const Placed& p) { return p.id == id; })->type;
}

void Editor::removeSelected()
{
    for (const NodeId id : selection_)
        graph_.remove(id);
    std::erase_if(placed_, [this](const Placed& p) { return selection_.contains(p.id); });
    selection_.clear();
    hex_.node = 0;
    textEdit_ = 0;
    dragNode_ = 0;
    wireDrag_.reset();
    marquee_.reset();
}

// Bản sao giữ giá trị và công tắc, không giữ dây nối.
void Editor::duplicateSelected()
{
    // addNode() đổi cả placed_ lẫn selection_, nên duyệt trên bản chụp.
    const std::vector<Placed> before = placed_;
    const std::set<NodeId> originals = selection_;
    std::set<NodeId> copies;
    for (const Placed& p : before) {
        if (!originals.contains(p.id))
            continue;
        const Node& source = *graph_.find(p.id);
        addNode(p.type, ImVec2(p.pos.x + 24.0f, p.pos.y + 24.0f));
        const NodeId copyId = placed_.back().id;
        Node& copy = *graph_.find(copyId);
        for (int i = 0; i < static_cast<int>(source.inputs().size()); ++i) {
            copy.setLocal(i, source.inputs()[i].local);
            copy.setInputLabel(i, source.inputs()[i].label);
        }
        for (int i = 0; i < static_cast<int>(source.toggles().size()); ++i)
            copy.setToggle(i, source.toggles()[i].on);
        for (int i = 0; i < static_cast<int>(source.choices().size()); ++i)
            copy.setChoice(i, source.choices()[i].selected);
        for (int i = 0; i < static_cast<int>(source.numbers().size()); ++i)
            copy.setNumber(i, source.numbers()[i].value);
        for (int i = 0; i < static_cast<int>(source.outputs().size()); ++i)
            copy.setOutputLabel(i, source.outputs()[i].label);
        copy.setStored(source.stored());
        copies.insert(copyId);
    }
    selection_ = copies;
}

void Editor::disconnectSelected()
{
    const std::vector<Link> links = graph_.links();
    for (const Link& link : links)
        if (selection_.contains(link.from) || selection_.contains(link.to))
            graph_.disconnect(link.to, link.toPort);
}

void Editor::runAction(NodeId id)
{
    evaluate(graph_);  // input vừa sửa phải có hiệu lực trước khi chạy
    graph_.find(id)->runAction();
}

std::vector<ProjectNode> Editor::projectNodes() const
{
    std::vector<ProjectNode> nodes;
    for (const Placed& p : placed_)
        nodes.push_back({p.id, p.type, p.pos.x, p.pos.y});
    return nodes;
}

// Một lần kéo hoặc một lần nhập text là một bước, nên chờ thao tác xong mới ghi.
void Editor::recordHistory()
{
    if (dragNode_ != 0 || wireDrag_)
        return;
    // Click mới có thể bắt đầu thao tác khác: ghi phần đã nhập trước đó thành bước riêng.
    if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)
        && (ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsAnyItemActive()))
        return;
    history_.record(graph_, projectNodes());
}

void Editor::undo()
{
    evaluate(graph_);
    history_.record(graph_, projectNodes());  // thay đổi của frame trước chưa kịp ghi
    std::vector<ProjectNode> nodes = projectNodes();
    history_.undo(graph_, nodes, types_);
    restorePlaced(nodes);
}

void Editor::redo()
{
    evaluate(graph_);
    history_.record(graph_, projectNodes());
    std::vector<ProjectNode> nodes = projectNodes();
    history_.redo(graph_, nodes, types_);
    restorePlaced(nodes);
}

void Editor::restorePlaced(const std::vector<ProjectNode>& nodes)
{
    placed_.clear();
    for (const ProjectNode& node : nodes)
        placed_.push_back({node.id, node.type, ImVec2(node.x, node.y)});
    std::erase_if(selection_, [this](NodeId id) { return graph_.find(id) == nullptr; });
    hex_.node = 0;
    textEdit_ = 0;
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
    }
    // Đang nhập text thì Ctrl+Z là của ô text.
    if (io.WantTextInput)
        return;

    if (io.KeyCtrl && !dragging) {
        if (ImGui::IsKeyPressed(ImGuiKey_Y) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z)))
            redo();
        else if (ImGui::IsKeyPressed(ImGuiKey_Z))
            undo();
    }

    Node* node = graph_.find(hex_.node);
    if (node == nullptr || graph_.linkTo(hex_.node, hex_.input) != nullptr) {
        // Không đang nhập ô hex nào: Delete xóa các node đang chọn.
        if (!selection_.empty() && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
            removeSelected();
        return;
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        hex_.node = 0;
        return;
    }

    const bool backspace = ImGui::IsKeyPressed(ImGuiKey_Backspace);
    if (io.InputQueueCharacters.empty() && !backspace)
        return;

    Bytes data = node->inputs()[hex_.input].local;
    bool changed = false;
    for (const ImWchar c : io.InputQueueCharacters)
        changed |= typeHex(data, hex_.cursor, c);
    if (backspace)
        changed |= backspaceHex(data, hex_.cursor);
    if (changed)
        node->setLocal(hex_.input, std::move(data));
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

void Editor::openFrom(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    if (!in) {
        notify("Cannot read " + path, true);
        return;
    }
    try {
        pendingProject_ = importProject(text, types_);
    } catch (const std::exception& e) {
        notify(std::string("Cannot open project: ") + e.what(), true);
        return;
    }
    pendingFile_ = path;
    leaveProject(ProjectCommand::Open);
}

bool Editor::saveTo(const std::filesystem::path& path)
{
    evaluate(graph_);  // ngắt các dây ở port vừa bị ẩn
    // Project cần sở hữu graph, nên mượn graph hiện tại trong lúc xuất.
    Project project;
    project.graph = std::move(graph_);
    project.panX = pan_.x;
    project.panY = pan_.y;
    project.zoom = zoom_;
    project.nodes = projectNodes();
    project.wires = WireSettings{settings_.wire, settings_.flow};
    const std::string text = exportProject(project, types_);
    graph_ = std::move(project.graph);

    if (!replaceFile(path, text)) {
        notify("Cannot write " + path.string(), true);
        return false;
    }
    projectFile_ = path;
    history_.markSaved(graph_, projectNodes());
    notify("Saved " + path.string(), false);
    return true;
}

// Project lưu cách hiện dây khác với settings hiện tại.
bool Editor::otherWires(const Project& project) const
{
    return project.wires && *project.wires != WireSettings{settings_.wire, settings_.flow};
}

// Rời project hiện tại để New, Open hoặc Quit; drawProjectPrompt() hỏi nếu cần.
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
    dialogNode_ = 0;
    dialogMessage_.clear();
    evaluate(graph_);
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
