#include <algorithm>
#include <cfloat>
#include <sstream>
#include <utility>

#include "editor/editor.h"
#include "editor/node_view.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/samples.h"

// Bảng lệnh: gõ để tìm node trên canvas, chạy lệnh hoặc thêm node.

void Editor::openPalette()
{
    palette_ = {};
    palette_.open = true;
    std::vector<PaletteItem>& items = palette_.items;

    for (const Placed& p : placed_) {
        const Node& node = *graph_.find(p.id);
        std::string where;
        for (NodeId id = p.group; id != 0; id = placedOf(id).group) {
            const Node& group = *graph_.find(id);
            where = (group.name().empty() ? group.label() : group.name()) + (where.empty() ? "" : " > " + where);
        }
        // Node đã đặt tên thì vẫn tìm được theo loại.
        const std::string kind = node.name().empty() || node.groupRole() == GroupRole::Shell || isNote(p.id) ? "" : node.label() + ", ";
        std::string title = titleOf(p.id);
        std::replace(title.begin(), title.end(), '\n', ' ');  // ghi chú có thể nhiều dòng
        items.push_back({std::move(title), kind + (where.empty() ? "go to node" : "go to node in " + where), p.type, [this, id = p.id] { goTo(id); }});
    }

    const auto command = [&](const char* name, const char* detail, std::function<void()> run) {
        items.push_back({name, detail, -1, std::move(run)});
    };
    command("Save project", "Ctrl+S", [this] { command_ = ProjectCommand::Save; });
    command("Save project as", "Ctrl+Shift+S", [this] { command_ = ProjectCommand::SaveAs; });
    command("Export the diagram as an image", "", [this] { askPicture(false); });
    command(selection_.empty() ? "Copy a report of the project" : "Copy a report of the selected nodes", "", [this] { copyReport(); });
    command(selection_.empty() ? "Save a report of the project" : "Save a report of the selected nodes", "", [this] { askPicture(true); });
    command("Open project", "Ctrl+O", [this] { command_ = ProjectCommand::Open; });
    command("New project", "Ctrl+N", [this] { command_ = ProjectCommand::New; });
    for (int i = 0; i < static_cast<int>(samples().size()); ++i)
        command(("Open sample: " + samples()[static_cast<std::size_t>(i)].name).c_str(), "", [this, i] { openSample(i); });
    if (history_.canUndo())
        command("Undo", "Ctrl+Z", [this] { undo(); });
    if (history_.canRedo())
        command("Redo", "Ctrl+Shift+Z", [this] { redo(); });
    command("Find in data...", "Ctrl+Shift+F", [this] { openFind_ = true; });
    command("History of changes", "Ctrl+H", [this] { openHistory_ = true; });
    if (!failingNodes().empty())
        command("Go to the next error", "", [this] { goToNextError(); });
    if (!protocol_.warnings.empty())
        command("Go to the next warning", "", [this] { goToNextWarning(); });
    if (sequenceNode() != 0)
        command("Sequence diagram", "", [this] { openSequence(); });
    command("Show all nodes", "F", [this] { fitView(); });
    command("Zoom to 100%", "", [this] { setZoom(1.0f, ImVec2(canvasSize_.x * 0.5f, canvasSize_.y * 0.5f)); });
    command("Select all nodes", "Ctrl+A", [this] { selectAll(); });
    command("Arrange all nodes", "", [this] {
        selection_.clear();
        arrangeNodes();
    });
    if (!selection_.empty() && canGroup()) {
        command("Group selected nodes", "Ctrl+G", [this] { groupSelected(); });
        command("Duplicate selected nodes", "Ctrl+D", [this] { duplicateSelected(); });
    }
    if (!bypassable().empty())
        command("Bypass selected nodes", "Ctrl+B", [this] { bypassSelected(); });
    if (!selection_.empty()) {
        command("Select everything before", "", [this] { selectConnected(false); });
        command("Select everything after", "", [this] { selectConnected(true); });
        command("Select nodes of the same type", "", [this] { selectSameType(); });
        command(allCollapsed() ? "Expand selected nodes" : "Collapse selected nodes", "", [this] { collapseSelected(); });
        command("Flip the ports of the selected nodes", "Ctrl+R", [this] { flipSelected(); });
    }
    if (comparable().size() > 1)
        command("Compare the selected outputs", "", [this] { openCompare(); });
    command("Show or hide the node library", "", [this] { toggleLibrary(); });
    command("Show or hide the properties panel", "", [this] { propertiesCollapsed_ = !propertiesCollapsed_; });
    command(settings_.wireValues ? "Hide values on wires" : "Show values on wires", "", [this] {
        settings_.wireValues = !settings_.wireValues;
        storeSettings();
    });
    command("Slowest nodes", "", [this] { openSlowNodes_ = true; });
    command("Settings", "", [this] { openSettings_ = true; });
    command("Keyboard shortcuts", "F1", [this] { showShortcuts(); });
    for (int i = 0; i < static_cast<int>(std::size(themes)); ++i)
        command((std::string("Theme: ") + themes[i].name).c_str(), "", [this, i] {
            settings_.theme = static_cast<ThemeId>(i);
            applyTheme();
            storeSettings();
        });

    const auto middle = [this] {
        return ImVec2(canvasSize_.x * 0.5f / worldScale() - pan_.x - theme_.nodeWidth * 0.5f, canvasSize_.y * 0.4f / worldScale() - pan_.y);
    };
    for (int i = 0; i < static_cast<int>(types_.size()); ++i)
        if (!types_[i].group.empty())
            items.push_back({"Add " + types_[i].name, types_[i].description, i, [this, i, middle] { addNode(i, middle(), addQuery()); }, true});
}

// Mở nhóm chứa node, chọn node và đưa nó vào giữa canvas.
// Mọi node đang lỗi, kể cả trong nhóm, trừ những lỗi mà nhóm lặp được bảo bỏ qua.
std::vector<NodeId> Editor::failingNodes() const
{
    std::vector<NodeId> failing;
    std::vector<ProjectNode> nodes;
    for (const Placed& p : placed_) {
        if (graph_.nodes().at(p.id)->error().empty())
            continue;
        NodeId top = p.group;  // nhóm ngoài cùng chứa node
        while (top != 0 && placedOf(top).group != 0)
            top = placedOf(top).group;
        if (nodes.empty())
            nodes = projectNodes();
        if (top == 0 || !errorSkipped(graph_, nodes, p.id, top))
            failing.push_back(p.id);
    }
    std::sort(failing.begin(), failing.end());
    return failing;
}

void Editor::goToNextError()
{
    const std::vector<NodeId> failing = failingNodes();
    if (failing.empty())
        return;
    const auto next = std::upper_bound(failing.begin(), failing.end(), errorSeen_);
    errorSeen_ = next != failing.end() ? *next : failing[0];
    goTo(errorSeen_);
}

void Editor::goToNextWarning()
{
    if (protocol_.warnings.empty())
        return;
    goTo(protocol_.warnings[warningSeen_++ % protocol_.warnings.size()].node);
}

void Editor::goTo(NodeId id)
{
    const Placed target = placedOf(id);
    if (view_ != target.group)
        showGroup(target.group);
    selection_ = {id};
    const ImVec2 size = layoutNode(viewOf(target), theme_, ImVec2(0, 0), 1.0f).frame.max;
    pan_ = ImVec2((canvasSize_.x / worldScale() - size.x) * 0.5f - target.pos.x, (canvasSize_.y / worldScale() - size.y) * 0.5f - target.pos.y);
}

void Editor::drawPalette()
{
    if (std::exchange(palette_.open, false))
        ImGui::OpenPopup("palette");
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float width = std::min(560.0f * scale_, viewport->WorkSize.x * 0.95f);
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y * 0.16f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(width, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * scale_, 10.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10.0f * scale_);
    if (ImGui::BeginPopup("palette")) {
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-FLT_MIN);
        const bool typed = ImGui::InputTextWithHint("##query", "Find a node, run a command or add a node", &palette_.query);
        if (typed || ImGui::IsWindowAppearing()) {
            palette_.shown = matchingItems();
            palette_.chosen = 0;
        }

        const int count = static_cast<int>(palette_.shown.size());
        const int before = palette_.chosen;
        if (count > 0) {
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
                palette_.chosen = (palette_.chosen + 1) % count;
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
                palette_.chosen = (palette_.chosen + count - 1) % count;
        }
        bool run = count > 0 && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));

        const float row = ImGui::GetTextLineHeight() + 10.0f * scale_;
        ImGui::BeginChild("items", ImVec2(0, row * static_cast<float>(std::clamp(count, 1, 12))));
        if (count == 0)
            ImGui::TextDisabled("Nothing matches");
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0));
        if (before != palette_.chosen || typed) {
            const float top = row * static_cast<float>(palette_.chosen);
            if (top < ImGui::GetScrollY())
                ImGui::SetScrollY(top);
            else if (top + row > ImGui::GetScrollY() + ImGui::GetWindowHeight())
                ImGui::SetScrollY(top + row - ImGui::GetWindowHeight());
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImGuiListClipper clipper;
        clipper.Begin(count, row);
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const PaletteItem& item = palette_.items[static_cast<std::size_t>(palette_.shown[static_cast<std::size_t>(i)])];
                const ImVec2 min = ImGui::GetCursorScreenPos();
                const float room = ImGui::GetContentRegionAvail().x;
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("item", ImVec2(room, row))) {
                    palette_.chosen = i;
                    run = true;
                }
                ImGui::PopID();
                const ImVec2 mouse = ImGui::GetIO().MouseDelta;
                if (ImGui::IsItemHovered() && (mouse.x != 0 || mouse.y != 0))  // chuột đứng yên thì phím mũi tên được ưu tiên
                    palette_.chosen = i;
                if (i == palette_.chosen)
                    draw->AddRectFilled(min, offset(min, room, row), theme_.headerBg, 6.0f * scale_);
                const float inset = (row - ImGui::GetTextLineHeight()) * 0.5f;
                const float badge = row - 8.0f * scale_;
                if (item.type >= 0)
                    drawBadge(draw, theme_, offset(min, 6.0f * scale_, 4.0f * scale_), badge, theme_.accent(item.type),
                              types_[static_cast<std::size_t>(item.type)].icon);
                const float left = badge + 16.0f * scale_;
                const std::string name = ellipsizeEnd(item.name, ImGui::GetFontSize(), room * 0.62f - left);
                draw->AddText(offset(min, left, inset), theme_.titleText, name.c_str());
                const auto hit = item.adds ? finder_.find(item.type, addQuery()) : std::nullopt;
                const std::string detail = ellipsizeEnd(hit && !hit->options.empty() ? hit->optionText() : item.detail, ImGui::GetFontSize(), room * 0.36f);
                draw->AddText(offset(min, room - ImGui::CalcTextSize(detail.c_str()).x - 8.0f * scale_, inset), theme_.previewText, detail.c_str());
            }
        ImGui::PopStyleVar();
        ImGui::EndChild();

        // Chạy ở đầu frame sau, khi bảng đã đóng.
        if (run)
            paletteRun_ = palette_.items[static_cast<std::size_t>(palette_.shown[static_cast<std::size_t>(palette_.chosen)])].run;
        if (run || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}

// Các mục chứa mọi từ đã gõ; mục có tên bắt đầu bằng cả câu thì lên trước.
std::vector<int> Editor::matchingItems() const
{
    std::vector<std::string> words;
    std::istringstream query(palette_.query);
    for (std::string word; query >> word;)
        words.push_back(word);
    std::vector<int> found;
    for (int i = 0; i < static_cast<int>(palette_.items.size()); ++i) {
        const PaletteItem& item = palette_.items[static_cast<std::size_t>(i)];
        const std::string text = item.name + " " + item.detail;
        if (item.adds ? finder_.find(item.type, addQuery()).has_value() : std::all_of(words.begin(), words.end(), [&](const std::string& word) { return containsIgnoreCase(text, word); }))
            found.push_back(i);
    }
    // Tên bắt đầu bằng câu tìm lên trước; loại node chỉ khớp nhờ mô tả hay lựa chọn thì xuống cuối.
    const auto rank = [&](int i) {
        const PaletteItem& item = palette_.items[static_cast<std::size_t>(i)];
        if (containsIgnoreCase(item.name.substr(0, palette_.query.size()), palette_.query))
            return 0;
        return item.adds && !finder_.find(item.type, addQuery())->byName ? 2 : 1;
    };
    std::stable_sort(found.begin(), found.end(), [&](int a, int b) { return rank(a) < rank(b); });
    return found;
}

// Câu tìm trong bảng lệnh, bỏ chữ "add" ở đầu.
std::string Editor::addQuery() const
{
    const std::string& query = palette_.query;
    const std::size_t space = std::min(query.find(' '), query.size());
    const bool add = space > 0 && containsIgnoreCase(std::string("add").substr(0, space), query.substr(0, space)) && space <= 3;
    return add ? query.substr(space) : query;
}
