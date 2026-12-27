#include <algorithm>
#include <cfloat>
#include <string>
#include <utility>

#include "editor/editor.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

// Đọc hai text chỉ biết XOR của chúng: gõ chữ vào text này thì text kia hiện ra, hoặc giữ lại một chỗ khớp của từ đoán.
// Những byte đã đoán nằm trong stored() của node, nên được lưu cùng project.

void Editor::drawCribViewer()
{
    Node& node = *graph_.find(viewer_->node);
    const Bytes data = portData(viewer_->node, true, 0);
    if (data.empty()) {
        ImGui::TextDisabled("Connect two ciphertexts XORed together first");
        return;
    }
    bytes_.caret = std::min(bytes_.caret, data.size() - 1);

    ImGui::BeginChild("guess", ImVec2(std::min(260.0f * scale_, ImGui::GetContentRegionAvail().x * 0.35f), 0));
    drawCribGuess(node, data);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("texts", ImVec2(0, 0));
    CribNotes notes = readCribNotes(node.stored());
    const auto known = static_cast<std::size_t>(
        std::count_if(notes.begin(), notes.begin() + static_cast<std::ptrdiff_t>(std::min(notes.size(), data.size())),
                      [](const auto& byte) { return byte.has_value(); }));
    ImGui::TextDisabled("%zu of %zu characters known", known, data.size());
    ImGui::SameLine(ImGui::GetContentRegionMax().x - 90.0f * scale_);
    ImGui::BeginDisabled(notes.empty());
    if (ImGui::Button("Clear all", ImVec2(90.0f * scale_, 0))) {
        notes.clear();
        node.setStored({});
    }
    ImGui::EndDisabled();
    typeCrib(node, data, notes);
    const float help = ImGui::GetTextLineHeightWithSpacing() * 2;
    drawCribTexts(data, notes, ImGui::GetContentRegionAvail().y - help);
    ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
    ImGui::TextWrapped("Click a place in either text and type: the other text appears. Backspace removes, Tab switches text.");
    ImGui::PopStyleColor();
    ImGui::EndChild();
}

// Từ đoán, những chỗ nó khớp, và nút giữ lại chỗ đang chọn.
void Editor::drawCribGuess(Node& node, const Bytes& data)
{
    ImGui::TextUnformatted("Guess");
    std::string guess = toUtf8(portData(viewer_->node, true, 1));
    const bool linked = graph_.linkTo(viewer_->node, 1) != nullptr;
    ImGui::BeginDisabled(linked);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##guess", "A word, spaces count", &guess))
        node.setLocal(1, toBytes(guess));
    ImGui::EndDisabled();
    if (crib_.guess != guess || crib_.data != data)
        crib_ = {data, guess, dragCrib(data, toBytes(guess), 200), std::nullopt, crib_.second, crib_.columns};
    ImGui::TextDisabled("%zu of %zu places give text", crib_.hits.count,
                        guess.empty() || guess.size() > data.size() ? 0 : data.size() - guess.size() + 1);

    const float buttons = crib_.at ? ImGui::GetFrameHeightWithSpacing() * 2 : 0;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.nodeBg);
    ImGui::BeginChild("places", ImVec2(0, -std::max(buttons, 1.0f)), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    for (const std::size_t at : crib_.hits.at) {
        std::string other;
        for (std::size_t i = 0; i < guess.size(); ++i) {
            const auto byte = static_cast<std::uint8_t>(data[at + i] ^ static_cast<std::uint8_t>(guess[i]));
            other += byte < 0x20 ? '.' : static_cast<char>(byte);
        }
        ImGui::PushID(static_cast<int>(at));
        if (ImGui::Selectable("##place", crib_.at == at)) {
            crib_.at = at;
            bytes_.caret = at;
            bytes_.follow = true;
        }
        ImGui::PopID();
        ImGui::SameLine(0, 0);
        ImGui::TextDisabled("%6zu  ", at);
        ImGui::SameLine(0, 0);
        ImGui::TextUnformatted(other.c_str());
    }
    ImGui::EndChild();
    if (!crib_.at)
        return;
    for (const bool second : {false, true}) {
        if (!ImGui::Button(second ? "The guess is in text 2" : "The guess is in text 1", ImVec2(-FLT_MIN, 0)) || !crib_.at)
            continue;
        CribNotes notes = readCribNotes(node.stored());
        for (std::size_t i = 0; i < guess.size(); ++i)
            setCribByte(data, notes, *crib_.at + i, second, static_cast<std::uint8_t>(guess[i]));
        node.setStored(writeCribNotes(notes));
        crib_.second = second;
        bytes_.caret = std::min(*crib_.at + guess.size(), data.size() - 1);
        crib_.at.reset();
    }
}

// Phím gõ khi không có ô nhập nào đang mở.
void Editor::typeCrib(Node& node, const Bytes& data, CribNotes& notes)
{
    if (ImGui::IsAnyItemActive())
        return;
    ImGui::SetKeyOwner(ImGuiKey_Tab, ImGui::GetID("texts"));  // không để ImGui chuyển sang ô nhập
    const auto move = [&](std::ptrdiff_t by) {
        const auto to = static_cast<std::ptrdiff_t>(bytes_.caret) + by;
        bytes_.caret = static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(to, 0, static_cast<std::ptrdiff_t>(data.size()) - 1));
        bytes_.follow = true;
    };
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
        move(-1);
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
        move(1);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        move(-static_cast<std::ptrdiff_t>(crib_.columns));
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        move(static_cast<std::ptrdiff_t>(crib_.columns));
    if (ImGui::IsKeyPressed(ImGuiKey_Tab, false))
        crib_.second = !crib_.second;

    bool changed = false;
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) {
        // Ở vị trí cuối, con trỏ không dời sau khi gõ, nên ký tự cần xóa có thể nằm ngay tại con trỏ.
        const bool here = bytes_.caret + 1 == data.size() && cribByte(data, notes, bytes_.caret, false);
        if (here || bytes_.caret > 0) {
            move(here ? 0 : -1);
            setCribByte(data, notes, bytes_.caret, false, std::nullopt);
            changed = true;
        }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Delete)) {
        setCribByte(data, notes, bytes_.caret, false, std::nullopt);
        changed = true;
    }
    for (const ImWchar c : ImGui::GetIO().InputQueueCharacters) {
        if (c < 0x20 || c == 0x7F || ImGui::GetIO().KeyCtrl)
            continue;
        char utf8[5] = {};
        ImTextCharToUtf8(utf8, c);
        for (const char* byte = utf8; *byte != '\0'; ++byte) {
            setCribByte(data, notes, bytes_.caret, crib_.second, static_cast<std::uint8_t>(*byte));
            move(1);
        }
        changed = true;
    }
    if (changed)
        node.setStored(writeCribNotes(notes));
}

// Hai text nằm trên dưới nhau theo từng vị trí. Chỗ đang thử có nền sáng, chỗ chưa biết là dấu _.
void Editor::drawCribTexts(const Bytes& data, const CribNotes& notes, float height)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.nodeBg);
    ImGui::BeginChild("grid", ImVec2(0, height), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    const float letter = ImGui::CalcTextSize("0").x;
    const float cell = letter * 1.25f;
    const float gutter = letter * 10;
    const float line = ImGui::GetTextLineHeight() * 1.35f;
    const float block = line * 2 + ImGui::GetTextLineHeight() * 0.6f;
    crib_.columns = static_cast<std::size_t>(std::max((ImGui::GetContentRegionAvail().x - gutter) / cell, 8.0f));
    const std::size_t columns = crib_.columns;
    const std::size_t rows = (data.size() + columns - 1) / columns;
    if (std::exchange(bytes_.follow, false)) {
        const float top = static_cast<float>(bytes_.caret / columns) * block;
        if (top < ImGui::GetScrollY() || top + block > ImGui::GetScrollY() + ImGui::GetWindowHeight())
            ImGui::SetScrollY(std::max(top - ImGui::GetWindowHeight() * 0.3f, 0.0f));
    }
    const ImVec2 spacing = ImGui::GetStyle().ItemSpacing;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing.x, 0));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(rows), block);
    while (clipper.Step())
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            const std::size_t first = static_cast<std::size_t>(row) * columns;
            ImGui::PushID(row);
            if (ImGui::InvisibleButton("row", ImVec2(gutter + cell * static_cast<float>(columns), block)) || ImGui::IsItemActivated()) {
                const ImVec2 mouse = ImGui::GetMousePos();
                const auto column = std::clamp<std::ptrdiff_t>(static_cast<std::ptrdiff_t>((mouse.x - origin.x - gutter) / cell), 0,
                                                               static_cast<std::ptrdiff_t>(columns) - 1);
                bytes_.caret = std::min(first + static_cast<std::size_t>(column), data.size() - 1);
                crib_.second = mouse.y - origin.y > line;
            }
            ImGui::PopID();
            const float inset = (line - ImGui::GetTextLineHeight()) * 0.5f;
            draw->AddText(ImVec2(origin.x, origin.y + inset), theme_.previewText, (std::to_string(first) + (row == 0 ? "  1" : "")).c_str());
            if (row == 0)
                draw->AddText(ImVec2(origin.x + ImGui::CalcTextSize("0  ").x, origin.y + line + inset), theme_.previewText, "2");
            for (std::size_t at = first; at < std::min(first + columns, data.size()); ++at)
                for (const bool second : {false, true}) {
                    const ImVec2 min(origin.x + gutter + static_cast<float>(at - first) * cell, origin.y + (second ? line : 0));
                    const ImVec2 max(min.x + cell, min.y + line);
                    std::optional<std::uint8_t> byte = cribByte(data, notes, at, second);
                    const bool tried = crib_.at && at >= *crib_.at && at - *crib_.at < crib_.guess.size();
                    if (tried) {
                        const auto typed = static_cast<std::uint8_t>(crib_.guess[at - *crib_.at]);
                        byte = second ? static_cast<std::uint8_t>(typed ^ data[at]) : typed;
                        draw->AddRectFilled(min, max, withAlpha(theme_.portText, 60));
                    }
                    if (at == bytes_.caret && second == crib_.second)
                        draw->AddRectFilled(min, max, withAlpha(theme_.borderSelected, 130), 2.0f * scale_);
                    const bool printable = byte && *byte >= 0x20 && *byte < 0x7F;
                    const char shown[2] = {printable ? static_cast<char>(*byte) : byte ? '?' : '_', '\0'};
                    draw->AddText(ImVec2(min.x + (cell - letter) * 0.5f, min.y + inset),
                                  !byte ? theme_.previewText : printable ? theme_.titleText : theme_.error, shown);
                }
        }
    ImGui::PopStyleVar();
    ImGui::EndChild();
}
