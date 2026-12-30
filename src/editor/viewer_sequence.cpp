#include <algorithm>
#include <cfloat>
#include <cmath>

#include "editor/editor.h"
#include "editor/picture.h"
#include "project/sequence.h"

namespace {

// Kích thước ở scale 1.
constexpr float margin = 24.0f;
constexpr float headerHeight = 34.0f;
constexpr float rowHeight = 52.0f;
constexpr float labelPadding = 28.0f;  // giữa chữ và hai cột
constexpr float arrowSize = 8.0f;
constexpr float shortArrow = 60.0f;    // chưa có ai nhận, hoặc một bên gửi cho chính nó

struct SequenceLayout {
    std::vector<float> columns;       // tâm của từng cột
    std::vector<float> headers;       // độ rộng ô tên
    std::vector<std::string> labels;  // chữ của từng mũi tên
    ImVec2 size;
};

float textWidth(const Theme& theme, const std::string& text)
{
    return ImGui::GetFont()->CalcTextSizeA(theme.textSize, FLT_MAX, 0.0f, text.c_str()).x;
}

std::size_t columnOf(const Sequence& sequence, const std::string& party)
{
    return static_cast<std::size_t>(std::ranges::find(sequence.columns, party) - sequence.columns.begin());
}

// Mũi tên chỉ có một đầu ở cột: chữ nằm bên phải cột đó.
bool isShort(const SequenceArrow& arrow)
{
    return arrow.to.empty() || arrow.to == arrow.from;
}

std::string labelOf(const Graph& graph, const SequenceArrow& arrow)
{
    const Node& source = *graph.nodes().at(arrow.source);
    std::string text = (arrow.number == 0 ? "! " : std::to_string(arrow.number) + ". ") + arrow.name;
    if (source.outputState(arrow.port) == OutputState::Ready)
        text += ", " + byteCount(source.outputValue(arrow.port).size());
    if (!arrow.via.empty())
        text += ", via " + arrow.via;
    if (!arrow.fault.empty())
        text += ", " + arrow.fault;
    return arrow.to.empty() ? text + ", No receiver yet" : text;
}

// Các cột cách nhau vừa đủ để mọi chữ nằm gọn trên mũi tên của nó.
SequenceLayout layoutSequence(const Theme& theme, const Graph& graph, const Sequence& sequence)
{
    SequenceLayout layout;
    for (const std::string& name : sequence.columns)
        layout.headers.push_back(std::max(100.0f, textWidth(theme, name) + 32.0f));
    std::vector<float> gaps(sequence.columns.size(), 0.0f);  // từ cột i tới cột i + 1, hoặc tới mép phải
    for (std::size_t i = 0; i < gaps.size(); ++i)
        gaps[i] = i + 1 < gaps.size() ? std::max(200.0f, (layout.headers[i] + layout.headers[i + 1]) * 0.5f + margin)
                                      : layout.headers[i] * 0.5f;
    for (const SequenceArrow& arrow : sequence.arrows) {
        layout.labels.push_back(labelOf(graph, arrow));
        const float width = textWidth(theme, layout.labels.back()) + labelPadding;
        const auto [first, last] = std::minmax({columnOf(sequence, arrow.from), columnOf(sequence, isShort(arrow) ? arrow.from : arrow.to)});
        const std::size_t end = std::max(last, first + 1);
        for (std::size_t i = first; i < end; ++i)
            gaps[i] = std::max(gaps[i], width / static_cast<float>(end - first));
    }
    float x = margin + (layout.headers.empty() ? 0.0f : layout.headers[0] * 0.5f);
    for (const float gap : gaps) {
        layout.columns.push_back(x);
        x += gap;
    }
    layout.size = ImVec2(std::ceil(x + margin), margin * 2 + headerHeight + rowHeight * (static_cast<float>(sequence.arrows.size()) + 0.5f));
    return layout;
}

float rowTop(std::size_t row)
{
    return margin + headerHeight + rowHeight * static_cast<float>(row);
}

void drawText(ImDrawList* draw, const Theme& theme, ImVec2 pos, float scale, ImU32 color, const std::string& text)
{
    draw->AddText(ImGui::GetFont(), theme.textSize * scale, pos, color, text.c_str());
}

void drawHeaders(ImDrawList* draw, const Theme& theme, const Sequence& sequence, const SequenceLayout& layout, ImVec2 origin, float scale)
{
    for (std::size_t i = 0; i < layout.columns.size(); ++i) {
        const float x = origin.x + layout.columns[i] * scale;
        const float half = layout.headers[i] * 0.5f * scale;
        const ImVec2 min(x - half, origin.y + margin * scale);
        const ImVec2 max(x + half, min.y + headerHeight * scale);
        draw->AddRectFilled(min, max, theme.headerBg, theme.rounding * scale);
        draw->AddRect(min, max, theme.border, theme.rounding * scale, 0, theme.borderThickness * scale);
        drawText(draw, theme, ImVec2(x - textWidth(theme, sequence.columns[i]) * 0.5f * scale, min.y + (headerHeight - theme.textSize) * 0.5f * scale),
                 scale, theme.titleText, sequence.columns[i]);
    }
}

void drawArrow(ImDrawList* draw, const Theme& theme, const Sequence& sequence, const SequenceLayout& layout, std::size_t row, ImVec2 origin, float scale)
{
    const SequenceArrow& arrow = sequence.arrows[row];
    const bool fault = !arrow.fault.empty();
    const ImU32 color = fault ? theme.error : theme.labelText;
    const float line = theme.wireThickness * 0.7f * scale;
    const float y = origin.y + (rowTop(row) + rowHeight * 0.75f) * scale;
    const float from = origin.x + layout.columns[columnOf(sequence, arrow.from)] * scale;
    const float to = isShort(arrow) ? from + shortArrow * scale : origin.x + layout.columns[columnOf(sequence, arrow.to)] * scale;
    const float width = textWidth(theme, layout.labels[row]) * scale;
    const float left = isShort(arrow) ? from + labelPadding * 0.5f * scale : (from + to - width) * 0.5f;
    drawText(draw, theme, ImVec2(left, y - (theme.textSize + 6.0f) * scale), scale, fault ? theme.errorText : theme.titleText, layout.labels[row]);

    const auto head = [&](float x, float at, float side) {
        draw->AddTriangleFilled(ImVec2(x, at), ImVec2(x - side * arrowSize * scale, at - arrowSize * 0.5f * scale),
                                ImVec2(x - side * arrowSize * scale, at + arrowSize * 0.5f * scale), color);
    };
    if (arrow.to == arrow.from) {
        const float low = y + 8.0f * scale;
        const ImVec2 loop[] = {ImVec2(from, y), ImVec2(to, y), ImVec2(to, low), ImVec2(from, low)};
        draw->AddPolyline(loop, 4, color, line);
        head(from, low, -1.0f);
        return;
    }
    const float side = to > from ? 1.0f : -1.0f;
    const float dash = fault ? 7.0f * scale : std::abs(to - from);
    for (float at = 0; at < std::abs(to - from); at += dash * 1.6f)
        draw->AddLine(ImVec2(from + side * at, y), ImVec2(from + side * std::min(at + dash, std::abs(to - from) - 1.0f), y), color, line);
    head(to, y, side);
}

void drawSequence(ImDrawList* draw, const Theme& theme, const Sequence& sequence, const SequenceLayout& layout, ImVec2 origin, float scale)
{
    for (const float column : layout.columns) {
        const float x = origin.x + column * scale;
        draw->AddLine(ImVec2(x, origin.y + rowTop(0) * scale), ImVec2(x, origin.y + (layout.size.y - margin) * scale), theme.border,
                      theme.borderThickness * scale);
    }
    for (std::size_t row = 0; row < sequence.arrows.size(); ++row)
        drawArrow(draw, theme, sequence, layout, row, origin, scale);
}

}  // namespace

NodeId Editor::sequenceNode() const
{
    const auto party = std::ranges::find_if(placed_, [this](const Placed& p) { return shown(p) && isParty(p.id); });
    return party == placed_.end() ? 0 : party->id;
}

void Editor::drawSequenceViewer()
{
    const Sequence sequence = makeSequence(graph_, projectNodes(), protocol_, view_);
    const SequenceLayout layout = layoutSequence(theme_, graph_, sequence);
    if (ImGui::Button("Export image..."))
        askPicture(false, true);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", sequence.arrows.empty() ? "Connect a Send node of one party to a Receive node of another"
                                                      : "Click a message to go to its node. Of two independent messages, the higher Send node goes first");

    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.canvasBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    if (ImGui::BeginChild("sequence", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        NodeId go = 0;
        for (std::size_t row = 0; row < sequence.arrows.size(); ++row) {
            const SequenceArrow& arrow = sequence.arrows[row];
            ImGui::PushID(static_cast<int>(row));
            ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + (rowTop(row) + rowHeight * 0.1f) * scale_));
            if (ImGui::InvisibleButton("message", ImVec2(layout.size.x * scale_, rowHeight * scale_)))
                go = arrow.node;
            if (ImGui::IsItemHovered()) {
                draw->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), theme_.headerBg);
                const Node& source = *graph_.find(arrow.source);
                if (ImGui::BeginTooltip()) {
                    ImGui::TextUnformatted(layout.labels[row].c_str());
                    drawValue(source.outputs()[arrow.port].type, source.outputValue(arrow.port), source.outputState(arrow.port));
                    ImGui::EndTooltip();
                }
            }
            ImGui::PopID();
        }
        drawSequence(draw, theme_, sequence, layout, origin, scale_);
        // Tên các bên luôn ở trên cùng khi cuộn.
        const ImVec2 top(origin.x, ImGui::GetWindowPos().y);
        draw->AddRectFilled(top, ImVec2(top.x + std::max(layout.size.x * scale_, ImGui::GetWindowWidth()), top.y + rowTop(0) * scale_), theme_.canvasBg);
        drawHeaders(draw, theme_, sequence, layout, top, scale_);
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy(ImVec2(layout.size.x * scale_, layout.size.y * scale_));
        if (go != 0) {
            viewer_.reset();
            goTo(go);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

std::unique_ptr<Picture> Editor::makeSequencePicture() const
{
    const Sequence sequence = makeSequence(graph_, projectNodes(), protocol_, view_);
    const SequenceLayout layout = layoutSequence(theme_, graph_, sequence);
    const float scale = std::min(2.0f, 16000.0f / std::max(layout.size.x, layout.size.y));
    auto picture = std::make_unique<Picture>();
    picture->width = static_cast<int>(layout.size.x * scale);
    picture->height = static_cast<int>(layout.size.y * scale);
    picture->background = theme_.canvasBg;
    auto draw = std::make_unique<ImDrawList>(ImGui::GetDrawListSharedData());
    draw->_ResetForNewFrame();
    draw->_SetPixelDensity(1.0f);
    draw->PushTexture(ImGui::GetIO().Fonts->TexRef);
    draw->PushClipRect(ImVec2(0, 0), ImVec2(layout.size.x * scale, layout.size.y * scale));
    drawSequence(draw.get(), theme_, sequence, layout, ImVec2(0, 0), scale);
    drawHeaders(draw.get(), theme_, sequence, layout, ImVec2(0, 0), scale);
    picture->lists.push_back(std::move(draw));
    return picture;
}
