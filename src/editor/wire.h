#pragma once

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "project/settings.h"

// Hình dạng của dây, tách khỏi phần vẽ để test được mà không cần ImGui.

struct WirePoint {
    float x;
    float y;
};

struct WireEnds {
    WirePoint from;  // port output
    WirePoint to;    // port input
    // Khoảng dọc của hai node, để dây đi ngược biết chỗ vòng qua.
    float fromTop;
    float fromBottom;
    float toTop;
    float toBottom;
    float lane = 0;  // làm lệch đoạn dọc để các dây không trùng nhau; 1 = một làn
    bool fromFlipped = false;  // output nằm ở mép trái của node
    bool toFlipped = false;    // input nằm ở mép phải của node
};

inline float wireDistance(WirePoint a, WirePoint b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

inline float wireLength(const std::vector<WirePoint>& path)
{
    float length = 0;
    for (std::size_t i = 1; i < path.size(); ++i)
        length += wireDistance(path[i - 1], path[i]);
    return length;
}

// Khoảng cách từ một điểm tới dây.
inline float wireGap(const std::vector<WirePoint>& path, WirePoint p)
{
    float gap = wireDistance(path[0], p);
    for (std::size_t i = 1; i < path.size(); ++i) {
        const WirePoint a = path[i - 1];
        const WirePoint d{path[i].x - a.x, path[i].y - a.y};
        const float square = d.x * d.x + d.y * d.y;
        const float t = square == 0 ? 0 : std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / square, 0.0f, 1.0f);
        gap = std::min(gap, wireDistance({a.x + d.x * t, a.y + d.y * t}, p));
    }
    return gap;
}

// Điểm cách đầu dây một đoạn bằng t (0..1) chiều dài dây.
inline WirePoint wirePointAt(const std::vector<WirePoint>& path, float t)
{
    float rest = t * wireLength(path);
    for (std::size_t i = 1; i < path.size(); ++i) {
        const WirePoint a = path[i - 1];
        const WirePoint b = path[i];
        const float length = wireDistance(a, b);
        if (length > 0 && rest <= length)
            return {a.x + (b.x - a.x) * rest / length, a.y + (b.y - a.y) * rest / length};
        rest -= length;
    }
    return path.back();
}

// Thay mỗi góc của đường gấp khúc bằng một cung nhỏ.
inline std::vector<WirePoint> roundCorners(const std::vector<WirePoint>& points, float radius)
{
    std::vector<WirePoint> path = {points.front()};
    for (std::size_t i = 1; i + 1 < points.size(); ++i) {
        const WirePoint corner = points[i];
        const float before = wireDistance(points[i - 1], corner);
        const float after = wireDistance(corner, points[i + 1]);
        const float r = std::min({radius, before * 0.5f, after * 0.5f});
        if (r < 0.01f) {
            path.push_back(corner);
            continue;
        }
        const auto towards = [&](WirePoint p, float length) {
            return WirePoint{corner.x + (p.x - corner.x) * r / length, corner.y + (p.y - corner.y) * r / length};
        };
        const WirePoint a = towards(points[i - 1], before);
        const WirePoint b = towards(points[i + 1], after);
        constexpr int steps = 6;
        for (int s = 0; s <= steps; ++s) {
            const float t = static_cast<float>(s) / steps;
            const float u = 1.0f - t;
            path.push_back({u * u * a.x + 2 * u * t * corner.x + t * t * b.x,
                            u * u * a.y + 2 * u * t * corner.y + t * t * b.y});
        }
    }
    path.push_back(points.back());
    return path;
}

// Khung chắc chắn chứa cả dây ở mọi kiểu, không cần tính đường đi. Trả về góc trên trái và dưới phải.
inline std::pair<WirePoint, WirePoint> wireBounds(const WireEnds& ends, float scale)
{
    const float turn = (20.0f + ends.lane * 10.0f) * scale;
    const float side = std::max({std::fabs(ends.to.x - ends.from.x) * 0.5f, 50.0f * scale, turn});
    return {{std::min(ends.from.x, ends.to.x) - side, std::min({ends.from.y, ends.to.y, ends.fromTop, ends.toTop})},
            {std::max(ends.from.x, ends.to.x) + side, std::max({ends.from.y, ends.to.y, ends.fromBottom, ends.toBottom}) + turn}};
}

// Đường đi của dây từ output tới input. scale: số pixel trên một đơn vị world.
inline std::vector<WirePoint> wirePath(WireStyle style, const WireEnds& ends, float scale)
{
    if (ends.fromFlipped) {  // đối xứng qua trục dọc với dây ra từ mép phải
        WireEnds mirror = ends;
        mirror.from.x = -ends.from.x;
        mirror.to.x = -ends.to.x;
        mirror.fromFlipped = false;
        mirror.toFlipped = !ends.toFlipped;
        std::vector<WirePoint> path = wirePath(style, mirror, scale);
        for (WirePoint& p : path)
            p.x = -p.x;
        return path;
    }
    const WirePoint from = ends.from;
    const WirePoint to = ends.to;
    const float dx = to.x - from.x;

    if (style == WireStyle::Straight)
        return {from, to};

    if (style == WireStyle::Curved) {
        const float bend = std::max(std::fabs(dx) * 0.5f, 50.0f * scale);
        const int steps = std::clamp(static_cast<int>((wireDistance(from, to) + bend) / 6.0f), 24, 160);
        std::vector<WirePoint> path;
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float u = 1.0f - t;
            const float a = u * u * u;
            const float b = 3 * u * u * t;
            const float c = 3 * u * t * t;
            const float d = t * t * t;
            path.push_back({a * from.x + b * (from.x + bend) + c * (to.x + (ends.toFlipped ? bend : -bend)) + d * to.x,
                            (a + b) * from.y + (c + d) * to.y});
        }
        return path;
    }

    const float stub = 20.0f * scale;  // đoạn ngang tối thiểu ở mỗi port
    const float radius = 8.0f * scale;
    const float lane = ends.lane * 10.0f * scale;

    if (ends.toFlipped) {
        // Hai port cùng ở mép phải: vòng ra bên phải cả hai. Node này chắn đường ngang của node kia thì vòng xuống dưới nó.
        const float out = stub + lane;
        const float right = std::max(from.x, to.x) + out;
        if (dx > 0 && from.y > ends.toTop && from.y < ends.toBottom) {
            const float y = ends.toBottom + out;
            return roundCorners({from, {from.x + out, from.y}, {from.x + out, y}, {right, y}, {right, to.y}, to}, radius);
        }
        if (dx < 0 && to.y > ends.fromTop && to.y < ends.fromBottom) {
            const float y = ends.fromBottom + out;
            return roundCorners({from, {right, from.y}, {right, y}, {to.x + out, y}, {to.x + out, to.y}, to}, radius);
        }
        return roundCorners({from, {right, from.y}, {right, to.y}, to}, radius);
    }

    if (dx < stub) {
        // Đi ngược: vòng qua khoảng trống giữa hai node, hoặc bên dưới nếu chúng ngang hàng.
        const float y = ends.fromBottom < ends.toTop ? (ends.fromBottom + ends.toTop) * 0.5f
                        : ends.toBottom < ends.fromTop
                            ? (ends.toBottom + ends.fromTop) * 0.5f
                            : std::max(ends.fromBottom, ends.toBottom) + stub + lane;
        const float right = from.x + stub + lane;
        const float left = to.x - stub - lane;
        return roundCorners({from, {right, from.y}, {right, y}, {left, y}, {left, to.y}, to}, radius);
    }

    const float lead = std::min(stub, dx * 0.5f);
    if (style == WireStyle::Angled)
        return roundCorners({from, {from.x + lead, from.y}, {to.x - lead, to.y}, to}, radius);

    // Dây đi xuống thì làn sau rẽ sớm hơn, đi lên thì rẽ muộn hơn, để các dây song song không cắt nhau.
    const float room = dx * 0.5f - lead;
    const float shift = std::min(lane, room);
    const float x = (from.x + to.x) * 0.5f + (to.y > from.y ? -shift : shift);
    return roundCorners({from, {x, from.y}, {x, to.y}, to}, radius);
}
