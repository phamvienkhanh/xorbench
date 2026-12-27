#include "editor/editor.h"

#include <algorithm>
#include <cfloat>
#include <cctype>
#include <chrono>
#include <fstream>
#include <iterator>
#include <utility>

#include <unistd.h>

#include "core/code_trust.h"
#include "core/function.h"
#include "core/function_examples.h"
#include "core/open_outside.h"
#include "core/python.h"
#include "editor/panel_fields.h"
#include "editor/widgets.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

// Panel của node Function: ô code, những gì code in ra, rồi tới các port.

namespace {

constexpr std::pair<ValueType, const char*> portTypes[] = {{ValueType::State, "State"}, {ValueType::Bytes, "Bytes"}, {ValueType::Text, "Text"},
                                                           {ValueType::Number, "Number"}, {ValueType::Bool, "Bool"}};

struct Typing {
    int size;    // độ dài của code trước lần gõ này
    int* line;   // cần đưa con trỏ tới dòng này, 0 = không
};

// Tab thành 4 dấu cách. Xuống dòng thì thụt bằng dòng trên, sau dấu hai chấm thì thụt thêm.
int whileTyping(ImGuiInputTextCallbackData* data)
{
    auto& typing = *static_cast<Typing*>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackAlways) {
        if (const int line = std::exchange(*typing.line, 0); line > 0) {
            int at = 0;
            for (int i = 1; i < line && at < data->BufTextLen; ++at)
                i += data->Buf[at] == '\n' ? 1 : 0;
            int end = at;
            while (end < data->BufTextLen && data->Buf[end] != '\n')
                ++end;
            data->CursorPos = data->SelectionStart = at;
            data->SelectionEnd = end;
        }
        return 0;
    }
    for (int i = 0; i < data->BufTextLen; ++i) {
        if (data->Buf[i] != '\t')
            continue;
        data->DeleteChars(i, 1);
        data->InsertChars(i, "    ");
    }
    const int cursor = data->CursorPos;
    if (data->BufTextLen == typing.size + 1 && cursor > 0 && data->Buf[cursor - 1] == '\n') {
        int start = cursor - 1;
        while (start > 0 && data->Buf[start - 1] != '\n')
            --start;
        std::string indent;
        for (int i = start; i < cursor - 1 && data->Buf[i] == ' '; ++i)
            indent += ' ';
        if (cursor > 1 && data->Buf[cursor - 2] == ':')
            indent += "    ";
        data->InsertChars(cursor, indent.c_str());
    }
    return 0;
}

}  // namespace

// Đổi port hoặc code. Giá trị gõ tay của port đã bỏ hoặc đã đổi kiểu thì xóa.
void Editor::setFunction(Node& node, const FunctionSetup& setup)
{
    const Bytes stored = writeFunction(setup);
    if (stored == node.stored())
        return;
    const FunctionSetup old = readFunction(node.stored()).value_or(FunctionSetup{});
    for (const FunctionPort& port : old.inputs)
        if (std::none_of(setup.inputs.begin(), setup.inputs.end(), [&](const FunctionPort& p) { return p.slot == port.slot && p.type == port.type; }))
            node.setLocal(port.slot, {});
    node.setStored(stored);
}

// Dùng code đang gõ dở, nếu có.
void Editor::applyCode()
{
    if (!draftCode_)
        return;
    const auto [id, code] = *std::exchange(draftCode_, std::nullopt);
    setCode(id, code);
}

// Code do người dùng viết, nên được phép chạy luôn.
void Editor::setCode(NodeId id, const std::string& code)
{
    Node* node = graph_.find(id);
    if (node == nullptr || node->codeRun() == nullptr)
        return;
    FunctionSetup setup = readFunction(node->stored()).value_or(FunctionSetup{});
    if (setup.code == code)
        return;
    setup.code = code;
    setFunction(*node, setup);
    trustCode(node->codeKey());
}

// Thay cả code lẫn port bằng một đoạn mẫu.
void Editor::insertExample(NodeId id, const FunctionSetup& setup)
{
    draftCode_.reset();
    draftName_.reset();
    Node& node = *graph_.find(id);
    setFunction(node, setup);
    allowCode({node.codeKey()});
}

namespace {

std::string readAll(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

}  // namespace

// Ghi code ra một file trong thư mục settings rồi mở nó. Không dùng /tmp, vì editor cài bằng Flatpak không thấy /tmp.
void Editor::editOutside(NodeId id)
{
    applyCode();
    const Node& node = *graph_.find(id);
    std::string name;
    for (const char c : node.name().empty() ? std::string("function") : node.name())
        name += std::isalnum(static_cast<unsigned char>(c)) != 0 ? c : '_';
    const std::filesystem::path folder = settingsFile_.parent_path() / "code";
    const std::filesystem::path file = folder / (name.substr(0, 40) + "-" + std::to_string(getpid()) + "-" + std::to_string(id) + ".py");
    const std::string code = readFunction(node.stored()).value_or(FunctionSetup{}).code;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    std::ofstream(file, std::ios::binary) << code;
    const auto time = std::filesystem::last_write_time(file, ec);
    if (ec || readAll(file) != code) {
        notify("Cannot write " + file.string(), true);
        return;
    }
    outside_[id] = {file, code, time};
    if (const std::string error = openOutside(settings_.editorCommand, std::filesystem::absolute(file)); !error.empty()) {
        stopOutside(id);
        notify(error + ". Choose an editor in Settings, Python", true);
    }
}

void Editor::stopOutside(NodeId id)
{
    std::error_code ec;
    if (const auto it = outside_.find(id); it != outside_.end()) {
        std::filesystem::remove(it->second.file, ec);
        outside_.erase(it);
    }
}

// Khoảng mỗi giây: lấy code vừa lưu ở editor ngoài.
void Editor::checkOutside()
{
    std::vector<NodeId> gone;
    for (auto& [id, outside] : outside_) {
        const Node* node = graph_.find(id);
        if (node == nullptr) {
            gone.push_back(id);
            continue;
        }
        std::error_code ec;
        const auto time = std::filesystem::last_write_time(outside.file, ec);
        if (ec)  // editor đang thay file, hoặc file đã bị xóa
            continue;
        if (time != outside.time) {
            // Editor có thể còn đang ghi dở.
            if (std::filesystem::file_time_type::clock::now() - time < std::chrono::milliseconds(300))
                continue;
            outside.time = time;
            outside.code = readAll(outside.file);
            setCode(id, outside.code);
        } else if (const std::string code = readFunction(node->stored()).value_or(FunctionSetup{}).code; code != outside.code) {
            // Undo hoặc đoạn mẫu đã đổi code trong app.
            outside.code = code;
            std::ofstream(outside.file, std::ios::binary) << code;
            outside.time = std::filesystem::last_write_time(outside.file, ec);
        }
    }
    for (const NodeId id : gone)
        stopOutside(id);
}

void Editor::drawPythonSettings()
{
    const auto field = [&](const char* label, const char* hint, std::string& value) {
        ImGui::TextDisabled("%s", label);
        ImGui::PushID(label);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##value", hint, &value);
        const bool done = ImGui::IsItemDeactivatedAfterEdit();
        ImGui::PopID();
        return done;
    };
    if (field("PYTHON", "python3", settings_.pythonPath)) {
        if (const char* home = std::getenv("HOME"); home != nullptr && settings_.pythonPath.starts_with("~/"))
            settings_.pythonPath.replace(0, 1, home);
        storeSettings();
        setPythonPath(settings_.pythonPath);
        pythonTested_.clear();
        // Những node chưa chạy được thì thử lại.
        for (const auto& [id, node] : graph_.nodes())
            if (node->codeRun() != nullptr && node->codeAllowed() && !node->error().empty() && !node->busy())
                node->runAction();
    }
    ImGui::TextWrapped("The program that runs Function nodes. Choose the one in a virtual environment to use its packages, such as numpy.");
    if (pythonTest_.valid() && pythonTest_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        pythonTested_ = pythonTest_.get();
    ImGui::BeginDisabled(pythonTest_.valid());
    if (ImGui::Button("Test", ImVec2(110.0f * scale_, 0))) {
        pythonTested_.clear();
        pythonTest_ = std::async(std::launch::async, [path = settings_.pythonPath] {
            std::string error;
            const std::string version = pythonVersion(path, error);
            return error.empty() ? "Works: Python " + version : error;
        });
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(pythonTest_.valid() ? "Starting Python..." : pythonTested_.c_str());
    ImGui::Spacing();
    ImGui::Spacing();
    if (field("CODE EDITOR", "The default app of this computer", settings_.editorCommand))
        storeSettings();
    ImGui::TextWrapped("The command behind \"Open in editor\", for example: code");
}

// Những đoạn code trong project chưa được phép chạy.
std::set<std::string> Editor::unknownCode() const
{
    std::set<std::string> keys;
    for (const auto& [id, node] : graph_.nodes())
        if (!node->codeAllowed())
            keys.insert(node->codeKey());
    return keys;
}

// Hỏi một lần cho mọi đoạn code vừa vào project, trừ những đoạn đã hỏi rồi.
void Editor::askCode(const std::set<std::string>& asked)
{
    std::set<std::string> keys = unknownCode();
    std::erase_if(keys, [&](const std::string& key) { return asked.contains(key); });
    if (keys.empty())
        return;
    question_ = Question{"This contains Python code that was not written on this computer.\n"
                         "Code can read, change and delete your files. Run it only if you trust where it came from.\n"
                         "To read it first, choose Not now and select a Function node.",
                         "Run code", [this, keys] { allowCode(keys); }, "Not now", "Python code"};
}

void Editor::allowCode(const std::set<std::string>& keys)
{
    for (const std::string& key : keys)
        trustCode(key);
    for (const auto& [id, node] : graph_.nodes())
        if (node->codeRun() != nullptr && keys.contains(node->codeKey()))
            node->setStored(Bytes(node->stored()));  // tính lại
}

void Editor::drawCode(NodeId id, Node& node)
{
    const FunctionSetup setup = readFunction(node.stored()).value_or(FunctionSetup{});
    if (draftCode_ && draftCode_->first != id)
        applyCode();
    const bool edited = draftCode_.has_value();
    const bool outside = outside_.contains(id);
    std::string code = edited ? draftCode_->second : setup.code;
    const auto lines = static_cast<int>(std::count(code.begin(), code.end(), '\n')) + 1;
    const ImGuiStyle& style = ImGui::GetStyle();
    const float gutter = ImGui::CalcTextSize(std::to_string(std::max(lines, 10)).c_str()).x + 14.0f * scale_;
    const float height = std::max(ImGui::GetContentRegionAvail().y * 0.45f, 220.0f * scale_);
    const ImVec2 corner = ImGui::GetCursorScreenPos();

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + gutter);
    const ImGuiID box = ImGui::GetID("##code");
    // Xem textBox(): rời ô rồi thì bỏ những gì ImGui nhớ, trừ khi sắp quay lại đúng chỗ cũ.
    if (ImGuiInputTextState* state = ImGui::GetInputTextState(box); state != nullptr && ImGui::GetActiveID() != box && !keepTyping_)
        state->ID = 0;
    if (codeLine_ > 0 && ImGui::GetActiveID() != box)
        ImGui::SetKeyboardFocusHere();
    keepTyping_ = false;
    Typing typing{static_cast<int>(code.size()), &codeLine_};
    if (ImGui::InputTextMultiline("##code", &code, ImVec2(-FLT_MIN, height),
                                  (outside ? ImGuiInputTextFlags_ReadOnly : 0) | ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackEdit | ImGuiInputTextFlags_CallbackAlways,
                                  whileTyping, &typing) && !outside)
        draftCode_ = {id, code};
    const bool shortcut = ImGui::IsItemActive() || ImGui::IsItemDeactivated()
                              ? ImGui::GetIO().KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))
                              : false;
    if (ImGui::IsItemDeactivated() || (command_ && ImGui::IsItemActive()))
        applyCode();
    if (shortcut) {
        runCodeNow(node);
        ImGui::SetKeyboardFocusHere(-1);  // Ctrl+Enter làm ô mất focus
        keepTyping_ = true;
    }

    // Số dòng nằm ngoài ô, cuộn theo ô.
    float scroll = 0;
    const ImGuiWindow* panel = ImGui::GetCurrentWindow();
    char name[256];
    std::snprintf(name, sizeof name, "%s/%s_%08X", panel->Name, "##code", box);
    if (const ImGuiWindow* child = ImGui::FindWindowByName(name))
        scroll = child->Scroll.y;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float step = ImGui::GetFontSize();
    const int wrong = edited ? 0 : node.codeRun()->line;
    draw->PushClipRect(corner, ImVec2(corner.x + gutter, corner.y + height), true);
    for (int i = std::max(0, static_cast<int>((scroll - style.FramePadding.y) / step)); i < lines; ++i) {
        const float y = corner.y + style.FramePadding.y + static_cast<float>(i) * step - scroll;
        if (y > corner.y + height)
            break;
        const std::string number = std::to_string(i + 1);
        const bool error = i + 1 == wrong;
        if (error)
            draw->AddRectFilled(ImVec2(corner.x, y), ImVec2(corner.x + gutter - 4.0f * scale_, y + step), theme_.errorBg, 3.0f * scale_);
        draw->AddText(ImVec2(corner.x + gutter - 8.0f * scale_ - ImGui::CalcTextSize(number.c_str()).x, y), error ? theme_.errorText : theme_.labelText,
                      number.c_str());
    }
    draw->PopClipRect();

    const bool allow = !edited && !node.codeAllowed();
    const bool stop = node.busy();
    if (ImGui::Button(allow ? "Allow" : stop ? "Stop" : "Run", ImVec2(110.0f * scale_, 0))) {
        if (allow)
            allowCode({node.codeKey()});
        else if (stop)
            node.runAction();
        else
            runCodeNow(node);
    }
    if (!stop && !allow)
        ImGui::SetItemTooltip("Ctrl+Enter in the code");
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", edited ? "Not used yet" : !node.status().empty() ? node.status().c_str() : node.error().empty() ? "Up to date" : "");

    if (ImGui::Button(outside ? "Stop editing outside" : "Open in editor")) {
        if (outside)
            stopOutside(id);
        else
            editOutside(id);
    }
    if (outside)
        ImGui::SetItemTooltip("Saving the file there updates this node. Stop to edit here again");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##example", "Insert example")) {
        for (const FunctionExample& example : functionExamples()) {
            if (ImGui::Selectable(example.name))
                insertExample(id, example.setup);
            ImGui::SetItemTooltip("%s. Replaces the code and the ports", example.about);
        }
        ImGui::EndCombo();
    }

    if (!node.error().empty() && !edited) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.errorText);
        ImGui::TextWrapped("%s", node.error().c_str());
        ImGui::PopStyleColor();
        if (wrong > 0) {
            ImGui::SetItemTooltip("Click to go to line %d", wrong);
            if (ImGui::IsItemHovered())
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsItemClicked())
                codeLine_ = wrong;
        }
    }
    if (std::string printed = node.codeRun()->printed; !printed.empty()) {
        sectionLabel("PRINTED");
        const auto shown = static_cast<float>(std::clamp<std::ptrdiff_t>(std::count(printed.begin(), printed.end(), '\n') + 1, 2, 10));
        textBox("##printed", &printed, ImVec2(-FLT_MIN, shown * step + style.FramePadding.y * 2), true);
    }
}

// Chạy ngay, kể cả khi code và input chưa đổi.
void Editor::runCodeNow(Node& node)
{
    const Bytes before = node.stored();
    applyCode();
    if (node.stored() == before && !node.busy() && node.codeAllowed())
        node.runAction();
}

// Tên, kiểu và nút xóa của từng port.
void Editor::drawFunctionPorts(NodeId id, Node& node, bool inputs)
{
    FunctionSetup setup = readFunction(node.stored()).value_or(FunctionSetup{});
    std::vector<FunctionPort>& ports = inputs ? setup.inputs : setup.outputs;
    sectionLabel(inputs ? "INPUTS" : "OUTPUTS");
    ImGui::PushID(inputs ? "in" : "out");
    std::optional<std::size_t> removed;
    bool changed = false;
    for (std::size_t i = 0; i < ports.size(); ++i) {
        FunctionPort& port = ports[i];
        ImGui::PushID(port.slot);
        const float height = ImGui::GetFrameHeight();
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float combo = 110.0f * scale_;
        const std::tuple<NodeId, bool, int> key{id, inputs, port.slot};
        const bool typing = draftName_ && draftName_->first == key;
        std::string name = typing ? draftName_->second : port.name;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - combo - height - spacing * 2);
        if (ImGui::InputText("##name", &name))
            draftName_ = {key, name};
        std::string error = portNameError(name, ports, static_cast<int>(i));
        if (ImGui::IsItemDeactivated() || (command_ && ImGui::IsItemActive())) {
            if (error.empty() && name != port.name) {
                port.name = name;
                changed = true;
            }
            draftName_.reset();
            error.clear();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(combo);
        const auto current = std::find_if(std::begin(portTypes), std::end(portTypes), [&](const auto& t) { return t.first == port.type; });
        if (ImGui::BeginCombo("##type", current->second)) {
            for (const auto& [type, label] : portTypes)
                if (ImGui::Selectable(label, type == port.type) && type != port.type) {
                    port.type = type;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("##remove", ImVec2(height, height)))
            removed = i;
        ImGui::SetItemTooltip(inputs ? "Remove input" : "Remove output");
        drawCross(ImGui::GetItemRectMin(), height);
        if (!error.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, theme_.errorText);
            ImGui::TextWrapped("%s", error.c_str());
            ImGui::PopStyleColor();
        }
        if (!changed && !removed)
            drawFunctionValue(id, node, inputs, port);
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (removed)
        ports.erase(ports.begin() + static_cast<std::ptrdiff_t>(*removed));
    if (static_cast<int>(ports.size()) < maxFunctionPorts && ImGui::Button(inputs ? "Add input" : "Add output", ImVec2(-FLT_MIN, 0))) {
        addPort(ports, inputs ? "x" : "y");
        changed = true;
    }
    if (changed || removed)
        setFunction(node, setup);
    ImGui::PopID();
}

// Giá trị của một port, ngay dưới tên của nó.
void Editor::drawFunctionValue(NodeId id, Node& node, bool input, const FunctionPort& port)
{
    const float height = 130.0f * scale_;
    if (input) {
        if (graph_.linkTo(id, port.slot) != nullptr && port.type == ValueType::Bytes)
            ImGui::TextDisabled("%s, connected", byteCount(node.inputValue(port.slot).size()).c_str());
        else
            drawInput(id, node, port.slot, height);
        return;
    }
    const Bytes& value = node.outputValue(port.slot);
    if (isShort(port.type)) {
        shortLine(theme_, port.type, value);
    } else if (port.type == ValueType::Text) {
        float rest = height;
        std::string text = longText(value, rest);
        textBox("##text", &text, ImVec2(-FLT_MIN, rest), true);
    } else if (port.type == ValueType::State) {
        drawStateGrid(id, port.slot, value, false, height);
    } else {
        drawHexGrid(id, false, port.slot, value, false, height);
    }
}

void Editor::drawFunction(NodeId id, Node& node)
{
    drawCode(id, node);
    drawFunctionPorts(id, node, true);
    drawFunctionPorts(id, node, false);
    sectionLabel("OPTIONS");
    drawNumbers(node, -1);
    if (!dialogMessage_.empty())
        ImGui::TextWrapped("%s", dialogMessage_.c_str());
}
