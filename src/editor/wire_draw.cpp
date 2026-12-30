#include "editor/wire_draw.h"

#include <algorithm>
#include <cfloat>

#include "editor/node_view.h"
#include "editor/widgets.h"

void drawWire(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, ImU32 color, float scale, bool glow)
{
    std::vector<ImVec2> points;
    for (const WirePoint p : path)
        points.emplace_back(p.x, p.y);
    const float thickness = theme.wireThickness * scale;
    if (glow)
        draw->AddPolyline(points.data(), static_cast<int>(points.size()), withAlpha(color, 60), thickness * 3.5f);
    draw->AddPolyline(points.data(), static_cast<int>(points.size()), color, glow ? thickness * 1.3f : thickness);
}

// Dấu "!" gần đầu nhận của dây, để không nằm dưới nhãn giá trị ở giữa dây.
void drawWireWarning(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, float scale)
{
    const WirePoint at = wirePointAt(path, 0.8f);
    const float size = theme.textSize * scale;
    const ImVec2 mark = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, "!");
    draw->AddCircleFilled(ImVec2(at.x, at.y), 8.0f * scale, theme.error);
    draw->AddText(ImGui::GetFont(), size, ImVec2(at.x - mark.x * 0.5f, at.y - mark.y * 0.5f), theme.titleText, "!");
}

void drawFlowDot(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, float t, ImU32 color,
                 float scale, bool faded)
{
    const WirePoint at = wirePointAt(path, t);
    draw->AddCircleFilled(ImVec2(at.x, at.y), 7.0f * scale, withAlpha(color, faded ? 15 : 70));
    draw->AddCircleFilled(ImVec2(at.x, at.y), 3.0f * scale, withAlpha(theme.titleText, faded ? 60 : 255));
}

namespace {

constexpr float labelSize = 11.0f;

}  // namespace

void addWireLabel(std::vector<WireLabel>& labels, const Theme& theme, const std::vector<WirePoint>& path, const Bytes& data, ValueType type,
                  float scale, bool faded)
{
    const float font = labelSize * scale;
    const ImVec2 pad(5.0f * scale, 2.0f * scale);
    // Dây dốc nằm trong khoảng hẹp giữa hai node: chữ rộng hơn khoảng đó sẽ bị node che.
    const float across = path.back().x - path.front().x;
    float room = std::min(wireLength(path) * 0.7f, 110.0f * scale);
    if (across > 0)
        room = std::min(room, across - 14.0f * scale - pad.x * 2);
    if (font < 6.0f || room < 24.0f * scale)
        return;
    WireLabel label{{}, {}, ellipsizeEnd(lineText(data, type), font, room), isShort(type) ? shortColor(theme, type, data) : theme.titleText, faded ? 90 : 255};
    const ImVec2 size = ImGui::GetFont()->CalcTextSizeA(font, FLT_MAX, 0.0f, label.text.c_str());
    const auto place = [&](float t) {
        const WirePoint at = wirePointAt(path, t);
        label.min = ImVec2(at.x - size.x * 0.5f - pad.x, at.y - size.y * 0.5f - pad.y);
        label.max = offset(label.min, size.x + pad.x * 2, size.y + pad.y * 2);
    };
    const auto covered = [&] {
        return std::any_of(labels.begin(), labels.end(), [&](const WireLabel& other) {
            return Box{other.min, other.max}.touches({label.min, label.max}, 0);
        });
    };
    for (const float t : {0.5f, 0.38f, 0.62f, 0.26f, 0.74f}) {
        place(t);
        if (!covered())
            break;
    }
    if (covered())
        place(0.5f);
    labels.push_back(std::move(label));
}

void drawWireLabel(ImDrawList* draw, const Theme& theme, const WireLabel& label, float scale)
{
    draw->AddRectFilled(label.min, label.max, withAlpha(theme.panelBg, label.alpha), 4.0f * scale);
    draw->AddRect(label.min, label.max, withAlpha(theme.border, label.alpha), 4.0f * scale);
    draw->AddText(ImGui::GetFont(), labelSize * scale, offset(label.min, 5.0f * scale, 2.0f * scale), withAlpha(label.color, label.alpha), label.text.c_str());
}
