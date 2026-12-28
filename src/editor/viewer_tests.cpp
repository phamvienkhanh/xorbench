#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

#include "editor/editor.h"
#include "editor/panel_fields.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/group.h"

// Bảng test vector của nhóm: mục trong panel và cửa sổ sửa bảng.

namespace {

constexpr std::size_t maxCellBytes = 4096;  // dài hơn thì ô chỉ ghi độ dài
constexpr int bytesPerRow = 16;

}  // namespace

// "5 of 6 pass", rỗng = nhóm không có bảng.
std::string Editor::testStatus(NodeId group) const
{
    if (graph_.nodes().at(group)->stored().empty())
        return "";
    const TestRunner::Results* results = tester_.results(group);
    return results == nullptr ? "Running tests..."
                              : std::to_string(results->passed) + " of " + std::to_string(results->outcomes.size()) + (results->outcomes.size() == 1 ? " test passes" : " tests pass");
}

bool Editor::testsFail(NodeId group) const
{
    const TestRunner::Results* results = tester_.results(group);
    return results != nullptr && results->passed < static_cast<int>(results->outcomes.size());
}

void Editor::addCurrentTest(NodeId group)
{
    const TestVector test = currentTest(graph_, projectNodes(), group);
    if (test.outputs.empty()) {
        notify("The group has no result yet", true);
        return;
    }
    Node& shell = *graph_.find(group);
    std::vector<TestVector> tests = loadTests(shell.stored());
    tests.push_back(test);
    shell.setStored(saveTests(tests));
}

void Editor::drawTests(NodeId group)
{
    sectionLabel("TESTS");
    const std::string status = testStatus(group);
    if (status.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
        ImGui::TextWrapped("Known inputs and the outputs they must give. They run again whenever the group changes.");
        ImGui::PopStyleColor();
    } else {
        const bool wrong = testsFail(group);
        ImGui::PushStyleColor(ImGuiCol_Text, wrong ? theme_.errorText : tester_.results(group) != nullptr ? theme_.valueTrue : theme_.previewText);
        ImGui::TextUnformatted(status.c_str());
        ImGui::PopStyleColor();
    }
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("Add current", ImVec2(half, 0)))
        addCurrentTest(group);
    ImGui::SetItemTooltip("Keep the inputs and outputs of now as a test");
    ImGui::SameLine();
    if (ImGui::Button("Open tests...", ImVec2(half, 0)))
        openViewer({ViewerKind::Tests, group});
}

void Editor::importTests(NodeId group, const std::string& path)
{
    if (graph_.find(group) == nullptr)
        return;
    std::ifstream in(path, std::ios::binary);
    const std::string csv{std::istreambuf_iterator<char>(in), {}};
    TestImport read;
    if (!in.is_open())
        read.error = "Cannot read " + path;
    else
        read = testsFromCsv(csv, testPorts(graph_, projectNodes(), group, true), testPorts(graph_, projectNodes(), group, false));
    tests_.failed = !read.error.empty();
    tests_.message = tests_.failed ? read.error : "Added " + std::to_string(read.tests.size()) + (read.tests.size() == 1 ? " test" : " tests");
    if (tests_.failed)
        return;
    Node& shell = *graph_.find(group);
    std::vector<TestVector> tests = loadTests(shell.stored());
    std::move(read.tests.begin(), read.tests.end(), std::back_inserter(tests));
    shell.setStored(saveTests(tests));
}

// Một ô sửa được. Chữ chưa đọc được thì giữ lại để sửa tiếp, giá trị cũ không đổi. Trả về true nếu giá trị đổi.
bool Editor::drawTestCell(int row, const TestPort& port, bool input, std::map<int, Bytes>& values)
{
    const auto value = values.find(port.slot);
    const std::size_t size = value == values.end() ? 0 : value->second.size();
    ImGui::PushID(port.slot * 2 + (input ? 1 : 0));
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (size > maxCellBytes) {
        ImGui::TextDisabled("%s", byteCount(size).c_str());
        ImGui::PopID();
        return false;
    }
    const std::tuple key(row, input, port.slot);
    const auto draft = tests_.drafts.find(key);
    std::string text = draft != tests_.drafts.end()  ? draft->second
                       : value != values.end()       ? testCellText(port.type, value->second)
                                                     : "";
    std::string error;
    if (draft != tests_.drafts.end())
        readTestCell(port, input, text, error);
    // Đang gõ dở thì chưa báo.
    const bool wrong = !error.empty() && tests_.typing != key;
    if (wrong)
        ImGui::PushStyleColor(ImGuiCol_FrameBg, theme_.errorBg);
    const char* hint = input ? "missing" : "not checked";
    bool changed = false;
    if (ImGui::InputTextWithHint("##cell", hint, &text))
        tests_.drafts[key] = text;
    if (ImGui::IsItemActivated()) {
        tests_.typing = key;
        tests_.chosen = row;
    }
    if (ImGui::IsItemDeactivated()) {
        if (tests_.typing == key)
            tests_.typing.reset();
        if (tests_.drafts.contains(key)) {
            const std::optional<Bytes> read = readTestCell(port, input, text, error);
            if (error.empty()) {
                tests_.drafts.erase(key);
                changed = read ? value == values.end() || value->second != *read : value != values.end();
                if (read)
                    values[port.slot] = *read;
                else
                    values.erase(port.slot);
            }
        }
    }
    if (wrong) {
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s", error.c_str());
    }
    ImGui::PopID();
    return changed;
}

void Editor::drawTestTable()
{
    const NodeId group = viewer_->node;
    Node& shell = *graph_.find(group);
    if (ImGui::Button("Add current values"))
        addCurrentTest(group);
    ImGui::SameLine();
    const bool addRow = ImGui::Button("Add empty row");
    ImGui::SameLine();
    if (ImGui::Button("Import CSV...") && openProjectDialog(DialogPurpose::ImportTests))
        dialogNode_ = group;
    ImGui::SetItemTooltip("The first line holds the port names, and \"name\" for a name column");
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, testsFail(group) ? theme_.errorText : theme_.previewText);
    ImGui::TextUnformatted(testStatus(group).c_str());
    ImGui::PopStyleColor();
    if (!tests_.message.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, tests_.failed ? theme_.errorText : theme_.previewText);
        ImGui::TextWrapped("%s", tests_.message.c_str());
        ImGui::PopStyleColor();
    }

    if (tests_.from != shell.stored()) {
        tests_.from = shell.stored();
        tests_.rows = loadTests(tests_.from);
    }
    std::vector<TestVector>& tests = tests_.rows;
    if (addRow)
        tests.emplace_back();
    const std::vector<TestPort> inputs = testPorts(graph_, projectNodes(), group, true);
    const std::vector<TestPort> outputs = testPorts(graph_, projectNodes(), group, false);
    const TestRunner::Results* results = tester_.results(group);
    if (results != nullptr && results->outcomes.size() != tests.size())
        results = nullptr;

    bool changed = addRow;
    std::optional<int> removed;
    if (tests.empty()) {
        ImGui::TextDisabled("No tests yet");
    } else {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable
                                          | ImGuiTableFlags_SizingFixedFit;
        const int columns = 3 + static_cast<int>(inputs.size() + outputs.size());
        if (ImGui::BeginTable(("tests" + std::to_string(columns)).c_str(), columns, flags, ImVec2(0, ImGui::GetContentRegionAvail().y * 0.55f))) {
            ImGui::TableSetupScrollFreeze(1, 1);
            ImGui::TableSetupColumn("Result", 0, 90.0f * scale_);
            ImGui::TableSetupColumn("Name", 0, 140.0f * scale_);
            const auto column = [&](const TestPort& port, const char* mark) {
                ImGui::TableSetupColumn((port.name + mark).c_str(), 0, (isShort(port.type) ? 90.0f : 260.0f) * scale_);
            };
            for (const TestPort& port : inputs)
                column(port, "");
            for (const TestPort& port : outputs)
                column(port, " (expected)");
            ImGui::TableSetupColumn("##delete", ImGuiTableColumnFlags_NoResize);
            ImGui::TableHeadersRow();
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(tests.size()));
            if (tests_.typing && std::get<0>(*tests_.typing) < static_cast<int>(tests.size()))
                clipper.IncludeItemByIndex(std::get<0>(*tests_.typing));  // cuộn đi thì ô đang gõ vẫn còn
            while (clipper.Step()) {
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                    TestVector& test = tests[static_cast<std::size_t>(i)];
                    const TestOutcome* outcome = results != nullptr ? &results->outcomes[static_cast<std::size_t>(i)] : nullptr;
                    const bool passed = outcome != nullptr && outcome->error.empty();
                    ImGui::PushID(i);
                    ImGui::TableNextRow();
                    if (outcome != nullptr)
                        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, passed ? withAlpha(theme_.valueTrue, 36) : theme_.errorBg);
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    if (ImGui::Selectable(outcome == nullptr ? "..." : passed ? "Pass" : "Fail", tests_.chosen == i))
                        tests_.chosen = i;
                    ImGui::TableNextColumn();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    changed |= ImGui::InputText("##name", &test.name);
                    if (ImGui::IsItemActivated())
                        tests_.chosen = i;
                    for (const TestPort& port : inputs) {
                        ImGui::TableNextColumn();
                        changed |= drawTestCell(i, port, true, test.inputs);
                    }
                    for (const TestPort& port : outputs) {
                        ImGui::TableNextColumn();
                        changed |= drawTestCell(i, port, false, test.outputs);
                    }
                    ImGui::TableNextColumn();
                    if (ImGui::Button("Delete"))
                        removed = i;
                    ImGui::PopID();
                }
            }
            ImGui::EndTable();
        }
        if (tests_.chosen < static_cast<int>(tests.size()))
            drawTestDetails(tests[static_cast<std::size_t>(tests_.chosen)], outputs, results != nullptr ? &results->outcomes[static_cast<std::size_t>(tests_.chosen)] : nullptr);
    }
    if (removed) {
        tests.erase(tests.begin() + *removed);
        tests_.drafts.clear();
        tests_.typing.reset();
        tests_.chosen = 0;
        changed = true;
    }
    if (changed) {
        tests_.message.clear();
        tests_.from = saveTests(tests);
        shell.setStored(tests_.from);
    }
}

// Hàng đang chọn: từng output, mong đợi bên trái, nhận được bên phải, byte sai màu đỏ.
void Editor::drawTestDetails(const TestVector& test, const std::vector<TestPort>& outputs, const TestOutcome* outcome)
{
    ImGui::Spacing();
    ImGui::BeginChild("details");
    if (outcome == nullptr) {
        ImGui::TextDisabled("Running...");
        ImGui::EndChild();
        return;
    }
    const std::string name = (test.name.empty() ? "Test " + std::to_string(tests_.chosen + 1) : test.name) + ": ";
    ImGui::PushStyleColor(ImGuiCol_Text, outcome->error.empty() ? theme_.valueTrue : theme_.errorText);
    ImGui::TextWrapped("%s", (name + (outcome->error.empty() ? "pass" : outcome->error)).c_str());
    ImGui::PopStyleColor();
    const float digit = ImGui::CalcTextSize("0").x;
    const float right = digit * (10 + bytesPerRow * 3 + 3);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    for (const TestPort& port : outputs) {
        const auto expected = test.outputs.find(port.slot);
        const auto got = outcome->got.find(port.slot);
        if (isShort(port.type) || expected == test.outputs.end() || got == outcome->got.end())
            continue;
        ImGui::Spacing();
        ImGui::TextUnformatted((port.name + ", expected " + byteCount(expected->second.size())).c_str());
        ImGui::SameLine(right + digit * 10);
        ImGui::TextUnformatted(("got " + byteCount(got->second.size())).c_str());
        const std::size_t size = std::max(expected->second.size(), got->second.size());
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>((size + bytesPerRow - 1) / bytesPerRow), ImGui::GetTextLineHeightWithSpacing());
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                char text[24];
                std::snprintf(text, sizeof text, "%08zx", static_cast<std::size_t>(row) * bytesPerRow);
                draw->AddText(at, theme_.previewText, text);
                for (int c = 0; c < bytesPerRow; ++c) {
                    const std::size_t i = static_cast<std::size_t>(row) * bytesPerRow + static_cast<std::size_t>(c);
                    const auto cell = [&](const Bytes& data) { return i < data.size() ? static_cast<int>(data[i]) : -1; };
                    const int want = cell(expected->second);
                    const int have = cell(got->second);
                    const auto put = [&](int byte, float x, ImU32 color) {
                        if (byte < 0)
                            return;
                        std::snprintf(text, sizeof text, "%02X", static_cast<unsigned>(byte));
                        draw->AddText(ImVec2(at.x + x + digit * static_cast<float>(10 + c * 3), at.y), color, text);
                    };
                    put(want, 0, theme_.titleText);
                    put(have, right, want == have ? theme_.titleText : theme_.error);
                }
                ImGui::Dummy(ImVec2(right * 2, ImGui::GetTextLineHeight()));
            }
        }
    }
    ImGui::EndChild();
}
