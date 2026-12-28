#include "editor/editor.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

#include "portable-file-dialogs.h"
#include "project/samples.h"

// Mở, lưu và rời project, bản nháp, và các hộp thoại chọn file.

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
    if (purpose == DialogPurpose::SaveReport) {
        saveFile_ = std::make_unique<pfd::save_file>("Save report", projectName() + ".md", std::vector<std::string>{"Markdown", "*.md", "All files", "*"});
        return true;
    }
    if (purpose == DialogPurpose::ImportTests) {
        openFile_ = std::make_unique<pfd::open_file>("Import tests", "", std::vector<std::string>{"CSV", "*.csv", "All files", "*"});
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

// Hỏi chỗ lưu cho data.
void Editor::saveExport(DialogPurpose purpose, std::string data)
{
    if (!openFile_ && !saveFile_) {  // không thì hộp thoại đang mở vẫn cần dữ liệu của nó
        exported_ = std::move(data);
        report_ = purpose == DialogPurpose::SaveReport ? reportText() : "";
    }
    openProjectDialog(purpose);
}

void Editor::saveReport(const std::string& path)
{
    const std::filesystem::path file(path);
    const std::string picture = file.stem().string() + "-diagram.png";
    bool saved = true;
    if (!exported_.empty()) {
        saved = replaceFile(file.parent_path() / picture, exported_);
        report_.insert(report_.find('\n') + 1, "\n![Diagram](<" + picture + ">)\n");  // ngay dưới tên project
    }
    saved = saved && replaceFile(file, report_);
    notify((!saved ? "Cannot write " : exported_.empty() ? "Saved without the diagram: " : "Saved ") + path, !saved);
    exported_.clear();
    report_.clear();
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
    case DialogPurpose::SaveReport:
        saveReport(path);
        break;
    case DialogPurpose::ImportTests:
        importTests(dialogNode_, path);
        break;
    case DialogPurpose::SaveProject: {
        const bool saved = saveTo(path);
        if (savingPending_)
            saved ? finishPending() : cancelPending();
        break;
    }
    }
}

void Editor::setPath(const std::string& path)
{
    // Node có thể đã bị xóa hoặc port đã được nối trong lúc dialog mở.
    Node* node = graph_.find(dialogNode_);
    if (node != nullptr && graph_.linkTo(dialogNode_, dialogInput_) == nullptr)
        node->setLocal(dialogInput_, toBytes(path));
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
    pendingProject_ = ::openSample(samples()[static_cast<std::size_t>(index)], types_);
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
    storeSettings();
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
    plainStates_.clear();
    draftCode_.reset();
    draftName_.reset();
    openInputs_.clear();
    codeLine_ = 0;
    while (!outside_.empty())
        stopOutside(outside_.begin()->first);
    wireUnder_.reset();
    palette_ = {};
    paletteRun_ = nullptr;
    found_.clear();
    if (viewer_)
        viewer_->node = 0;  // cửa sổ đang mở tự đóng ở lần vẽ tới
    dialogNode_ = 0;
    dialogMessage_.clear();
    evaluateAll();
    // Không undo ngược về project cũ, nếu không Ctrl+S sẽ ghi nội dung cũ vào file mới.
    history_.reset(graph_, projectNodes());
    askCode({});

    if (importWires_ && project.wires) {
        settings_.wire = project.wires->style;
        settings_.flow = project.wires->flow;
        storeSettings();
    }
}
