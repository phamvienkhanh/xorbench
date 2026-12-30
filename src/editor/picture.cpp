#include "editor/picture.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "core/png.h"
#include "editor/editor.h"
#include "editor/node_view.h"
#include "editor/wire_draw.h"

// Vẽ nhóm đang mở thành ảnh: nét gấp đôi cỡ 100%, không có node nào đang chọn, không phụ thuộc zoom.
std::unique_ptr<Picture> Editor::makePicture() const
{
    constexpr float margin = 40.0f;
    constexpr float mostPixels = 40e6f;
    constexpr float mostSide = 16000.0f;
    constexpr float leastScale = 0.05f;  // nhỏ hơn thì cả node chỉ còn vài điểm
    float scale = 2.0f;
    ImVec2 origin(0, 0);
    ImVec2 size(0, 0);
    std::map<NodeId, NodeView> views;
    for (const Placed& p : placed_)
        if (shown(p))
            views.emplace(p.id, viewOf(p));
    if (views.empty())
        return nullptr;

    std::map<NodeId, NodeLayout> layouts;
    LinkEnds ends;
    const auto place = [&] {
        layouts.clear();
        for (const Placed& p : placed_)
            if (shown(p))
                layouts.emplace(p.id, layoutNode(views.at(p.id), theme_, offset(origin, p.pos.x * scale, p.pos.y * scale), scale));
        ends = linkEnds(layouts);
    };
    const auto measure = [&] {
        Box box{ImVec2(FLT_MAX, FLT_MAX), ImVec2(-FLT_MAX, -FLT_MAX)};
        const auto include = [&](ImVec2 p) {
            box.min = ImVec2(std::min(box.min.x, p.x), std::min(box.min.y, p.y));
            box.max = ImVec2(std::max(box.max.x, p.x), std::max(box.max.y, p.y));
        };
        for (const auto& [id, layout] : layouts) {
            include(layout.frame.min);
            include(layout.frame.max);
        }
        for (const auto& [key, end] : ends)
            for (const WirePoint p : wirePath(settings_.wire, end, scale))
                include(ImVec2(p.x, p.y));
        origin = offset(origin, margin * scale - box.min.x, margin * scale - box.min.y);
        size = ImVec2(std::ceil(box.max.x - box.min.x + margin * 2 * scale), std::ceil(box.max.y - box.min.y + margin * 2 * scale));
    };
    place();
    measure();
    // Sơ đồ quá lớn thì giảm độ nét.
    const float shrink = std::min({1.0f, mostSide / std::max(size.x, size.y), std::sqrt(mostPixels / (size.x * size.y))});
    if (shrink < 1.0f) {
        scale *= shrink;
        if (scale < leastScale)
            return nullptr;
        origin = ImVec2(0, 0);
        place();
        measure();
    }
    place();

    auto picture = std::make_unique<Picture>();
    picture->width = static_cast<int>(size.x);
    picture->height = static_cast<int>(size.y);
    picture->background = theme_.canvasBg;
    const auto list = [&] {
        auto draw = std::make_unique<ImDrawList>(ImGui::GetDrawListSharedData());
        draw->_ResetForNewFrame();
        draw->_SetPixelDensity(1.0f);
        draw->PushTexture(ImGui::GetIO().Fonts->TexRef);
        draw->PushClipRect(ImVec2(0, 0), size);
        picture->lists.push_back(std::move(draw));
        return picture->lists.back().get();
    };
    // Thứ tự như trên canvas: ghi chú, dây, rồi node.
    for (const Placed& p : placed_)
        if (shown(p) && isNote(p.id))
            drawNote(list(), theme_, views.at(p.id).node, layouts.at(p.id), false, scale);
    std::vector<WireLabel> labels;
    for (const Link& link : graph_.links()) {
        const auto end = ends.find({link.to, link.toPort});
        if (end == ends.end())
            continue;
        const Node& source = *graph_.nodes().at(link.from);
        const ValueType type = source.outputs()[link.fromPort].type;
        const bool blocked = source.outputState(link.fromPort) != OutputState::Ready;
        const std::vector<WirePoint> path = wirePath(settings_.wire, end->second, scale);
        drawWire(list(), theme_, path, withAlpha(protocol_.warningOf(link) != nullptr ? theme_.error : theme_.portColor(type), blocked ? 70 : 255), scale);
        if (protocol_.warningOf(link) != nullptr)
            drawWireWarning(list(), theme_, path, scale);
        const Bytes& data = source.outputValue(link.fromPort);
        if (settings_.wireValues && !blocked && !data.empty())
            addWireLabel(labels, theme_, path, data, type, scale, false);
    }
    for (const WireLabel& label : labels)
        drawWireLabel(list(), theme_, label, scale);
    for (const Placed& p : placed_)
        if (shown(p) && !isNote(p.id))
            drawNode(list(), theme_, graph_, views.at(p.id), layouts.at(p.id),
                     {theme_.accent(p.type), types_[p.type].icon, false, false, false, nullptr}, scale);
    return picture;
}

void Editor::savePicture(const Bytes& rgb, int width, int height)
{
    const Bytes png = encodePng(rgb, width, height);
    saveExport(wantReport_ ? DialogPurpose::SaveReport : DialogPurpose::SavePicture, std::string(png.begin(), png.end()));
}
