#include <algorithm>
#include <cstdio>
#include <utility>

#include "editor/editor.h"

namespace {

constexpr std::size_t maxDifferences = 100'000;

}  // namespace

// Cửa sổ lớn giữa màn hình, cho những dữ liệu cần nhiều chỗ hơn panel.
void Editor::openViewer(Viewer viewer, BytesPage page)
{
    viewer_ = viewer;
    bytes_ = {};
    bytes_.page = page;
    openViewer_ = true;
}

void Editor::drawViewer()
{
    if (openViewer_)
        ImGui::OpenPopup("###Viewer");
    openViewer_ = false;
    if (!viewer_)
        return;
    const bool alive = graph_.find(viewer_->node) != nullptr;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x * 0.86f, viewport->WorkSize.y * 0.86f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 14.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale_);
    bool open = true;
    const std::string title = (alive ? viewerTitle() : std::string("Viewer")) + "###Viewer";
    if (ImGui::BeginPopupModal(title.c_str(), &open,
                               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
        const bool outside = ImGui::IsMouseClicked(ImGuiMouseButton_Left)
                             && !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows
                                                      | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem
                                                      | ImGuiHoveredFlags_AllowWhenBlockedByPopup);
        const bool escaped = ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::IsAnyItemActive();
        if (alive && viewer_->kind == ViewerKind::Rounds)
            drawRounds();
        else if (alive && (viewer_->kind == ViewerKind::Diff || viewer_->kind == ViewerKind::Changes))
            drawDiffViewer();
        else if (alive && viewer_->kind == ViewerKind::Diffusion)
            drawDiffusion();
        else if (alive && viewer_->kind == ViewerKind::Sbox)
            drawSboxTables();
        else if (alive && viewer_->kind == ViewerKind::Tests)
            drawTestTable();
        else if (alive && viewer_->kind == ViewerKind::Compare)
            drawCompare();
        else if (alive && viewer_->kind == ViewerKind::Crib)
            drawCribViewer();
        else if (alive)
            drawByteViewer();
        if (!alive || outside || escaped || !viewer_)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    } else {
        viewer_.reset();
        rounds_ = {};
        tests_ = {};
        diffusionRound_ = -1;
        sboxShown_ = {};
        bytes_ = {};
        crib_ = {};
        compared_ = {};
    }
    ImGui::PopStyleVar(2);
}

std::string Editor::viewerTitle() const
{
    const Node& node = *graph_.nodes().at(viewer_->node);
    const std::string name = titleOf(viewer_->node);
    if (viewer_->kind == ViewerKind::Compare)
        return "Compare " + std::to_string(compared_.ports.size()) + " outputs";
    if (viewer_->kind == ViewerKind::Tests)
        return "Tests of " + name;
    if (viewer_->kind == ViewerKind::Rounds)
        return "Rounds of " + name;
    if (viewer_->kind == ViewerKind::Diff || viewer_->kind == ViewerKind::Crib || viewer_->kind == ViewerKind::Diffusion)
        return name;
    if (viewer_->kind == ViewerKind::Sbox)
        return "Tables of " + name;
    if (viewer_->kind == ViewerKind::Changes)
        return name + ", " + node.outputs()[viewer_->port].shownName() + ": before and now";
    return name + ", " + (viewer_->input ? node.inputs()[viewer_->port].shownName() : node.outputs()[viewer_->port].shownName())
           + ": " + byteCount(portData(viewer_->node, viewer_->input, viewer_->port).size());
}

// Dữ liệu của một input (nối dây thì lấy từ dây) hoặc một output.
const Bytes& Editor::portData(NodeId id, bool input, int port) const
{
    if (!input || graph_.linkTo(id, port) != nullptr)
        return *plainValue(id, input, port);
    return graph_.nodes().at(id)->inputs()[port].local;
}

// Giá trị của một input đang nối hoặc một output, với state thì chỉ còn dữ liệu. Giá trị chưa đổi thì trả về cùng một bản.
const SharedBytes& Editor::plainValue(NodeId id, bool input, int port) const
{
    const Node& node = *graph_.nodes().at(id);
    const SharedBytes& value = input ? node.sharedInput(port) : node.sharedOutput(port);
    if ((input ? node.inputs()[port].type : node.outputs()[port].type) != ValueType::State)
        return value;
    auto& [from, plain] = plainStates_[{id, input, port}];
    if (from != value) {
        from = value;
        plain = convert(value, ValueType::State, ValueType::Bytes);
    }
    return plain;
}

void Editor::jumpTo(std::size_t begin, std::size_t size)
{
    bytes_.anchor = begin;
    bytes_.caret = begin + std::max<std::size_t>(size, 1) - 1;
    bytes_.follow = true;
}

void Editor::drawByteViewer()
{
    const Bytes& data = portData(viewer_->node, viewer_->input, viewer_->port);
    if (data.empty()) {
        ImGui::TextDisabled("No data");
        return;
    }
    if (!ImGui::BeginTabBar("pages", ImGuiTabBarFlags_DrawSelectedOverline))
        return;
    const std::optional<BytesPage> go = std::exchange(bytes_.page, std::nullopt);
    const auto page = [&](const char* name, BytesPage which, void (Editor::*content)(const Bytes&)) {
        if (!ImGui::BeginTabItem(name, nullptr, go == which ? ImGuiTabItemFlags_SetSelected : 0))
            return;
        (this->*content)(data);
        ImGui::EndTabItem();
    };
    page("Bytes", BytesPage::Bytes, &Editor::drawBytesPage);
    page("Text", BytesPage::Text, &Editor::drawTextPage);
    page("Statistics", BytesPage::Statistics, &Editor::drawStatisticsPage);
    page("Blocks", BytesPage::Blocks, &Editor::drawBlocksPage);
    page("Picture", BytesPage::Picture, &Editor::drawPicturePage);
    page("Columns", BytesPage::Columns, &Editor::drawColumnsPage);
    page("Structure", BytesPage::Structure, &Editor::drawStructurePage);
    ImGui::EndTabBar();
}

// Giữ dữ liệu đang xem cho việc chạy nền, kể cả khi node đổi hoặc bị xóa.
SharedBytes Editor::keepViewed(const Bytes& data) const
{
    const SharedBytes& kept = plainValue(viewer_->node, viewer_->input, viewer_->port);
    return kept && kept->data() == data.data() ? kept : share(Bytes(data));
}

void Editor::drawDiffViewer()
{
    const bool changes = viewer_->kind == ViewerKind::Changes;
    const Bytes& a = changes ? *remembered_.at({viewer_->node, viewer_->port}) : portData(viewer_->node, true, 0);
    const Bytes& b = changes ? portData(viewer_->node, false, viewer_->port) : portData(viewer_->node, true, 1);
    const char* const nameA = changes ? "before" : "a";
    const char* const nameB = changes ? "now" : "b";
    if (std::max(a.size(), b.size()) == 0 || (!changes && !graph_.find(viewer_->node)->comparesInputs())) {
        ImGui::TextDisabled("No data");
        return;
    }
    const auto show = [this](std::size_t index) {
        bytes_.at = index;
        const auto [begin, end] = bytes_.lines.different.ranges[index];
        jumpTo(begin, end - begin);
    };
    const decltype(bytes_.seen) seen = {{a.data(), a.size()}, {b.data(), b.size()}};
    if (bytes_.seen != seen) {
        const bool first = bytes_.seen.empty();
        bytes_.seen = seen;
        bytes_.lines = byPosition(a, b, maxDifferences);
        bytes_.linedUp = false;
        bytes_.sharesA = byteShares(a);
        bytes_.sharesB = byteShares(b);
        bytes_.bits = a.size() == b.size() ? ", " + differentBits(a, b) : "";
        // Chỉ chừa chỗ khi nhờ vậy mà khớp hơn hẳn, nếu không thì so theo vị trí dễ hiểu hơn.
        if (bytes_.lineUp && bytes_.lines.different.bytes > 0) {
            std::optional<Alignment> lined = lineUp(a, b, maxDifferences);
            if (lined && lined->different.bytes * 2 <= bytes_.lines.different.bytes) {
                bytes_.lines = std::move(*lined);
                bytes_.linedUp = true;
            }
        }
        bytes_.at = 0;
        if (first && !bytes_.lines.different.ranges.empty())
            show(0);
    }
    if (ImGui::BeginTabBar("pages")) {
        if (ImGui::BeginTabItem("Bytes"))
            ImGui::EndTabItem();
        const bool shares = ImGui::BeginTabItem("Byte counts");
        if (shares) {
            drawSharesPage(nameA, nameB);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
        if (shares)
            return;
    }
    const std::size_t length = bytes_.lines.length;
    bytes_.anchor = std::min(bytes_.anchor, length - 1);
    bytes_.caret = std::min(bytes_.caret, length - 1);

    const std::size_t count = bytes_.lines.different.ranges.size();
    ImGui::BeginDisabled(count == 0);
    if (ImGui::ArrowButton("previous", ImGuiDir_Up))
        show((bytes_.at + count - 1) % count);
    ImGui::SameLine();
    if (ImGui::ArrowButton("next", ImGuiDir_Down) || (count > 0 && ImGui::IsKeyPressed(ImGuiKey_Enter)))
        show((bytes_.at + 1) % count);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (count == 0)
        ImGui::TextDisabled("%s and %s are the same", nameA, nameB);
    else
        ImGui::TextDisabled("Difference %zu of %zu%s, %zu of %zu bytes differ%s", bytes_.at + 1, count,
                            count == maxDifferences ? "+" : "", bytes_.lines.different.bytes, length,
                            !bytes_.lineUp ? "" : bytes_.linedUp ? ", lined up" : ", by position");
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("Line up inserted bytes").x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::Checkbox("Line up inserted bytes", &bytes_.lineUp))
        bytes_.seen.clear();
    ImGui::SetItemTooltip("Leave gaps where bytes were added or lost, when that makes the rest match");

    moveByteCaret(length);
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const ImVec2 half((room.x - ImGui::GetStyle().ItemSpacing.x) * 0.5f, room.y - line * 2);
    ImGui::TextDisabled("%s, %s", nameA, byteCount(a.size()).c_str());
    ImGui::SameLine(half.x + ImGui::GetStyle().ItemSpacing.x + ImGui::GetStyle().WindowPadding.x);
    ImGui::TextDisabled("%s, %zu bytes%s", nameB, b.size(), bytes_.bits.c_str());
    drawByteGrid("a", a, &b, false, half);
    ImGui::SameLine();
    drawByteGrid("b", b, &a, true, half);

    const std::optional<std::size_t> inA = bytes_.lines.source(bytes_.caret, false);
    const std::optional<std::size_t> inB = bytes_.lines.source(bytes_.caret, true);
    const auto at = [&](const Bytes& data, std::optional<std::size_t> index) {
        if (!index)
            return std::string("none");
        char text[96];
        std::snprintf(text, sizeof text, "0x%02X (%u) at %zu (0x%zX)", static_cast<unsigned>(data[*index]), static_cast<unsigned>(data[*index]), *index, *index);
        return std::string(text);
    };
    char tail[32] = "";
    if (inA && inB)
        std::snprintf(tail, sizeof tail, "   xor = 0x%02X", static_cast<unsigned>(a[*inA] ^ b[*inB]));
    ImGui::TextDisabled("%s = %s   %s = %s%s", nameA, at(a, inA).c_str(), nameB, at(b, inB).c_str(), tail);
}
