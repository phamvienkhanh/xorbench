#include "project/arrange.h"

#include <algorithm>
#include <cfloat>
#include <functional>
#include <numeric>

namespace {

constexpr float columnGap = 90;
constexpr float rowGap = 36;
constexpr float partGap = 80;  // giữa hai phần không nối với nhau
constexpr int sweeps = 12;

// Dây dài đi qua nhiều cột thì chiếm một ô mỏng ở từng cột, để không bị node đè lên.
struct Cell {
    float height;
    float y;
    int node;  // -1 = chỗ cho dây
};

struct Edge {
    int from;
    int to;
    float fromY;
    float toY;
};

// Vị trí gần mong muốn nhất (bình phương nhỏ nhất) mà các ô trong một cột vẫn đúng thứ tự và không chồng nhau.
void settle(const std::vector<int>& column, std::vector<Cell>& cells, const std::vector<float>& wanted)
{
    struct Block {
        double sum;
        int count;
        double at() const { return sum / count; }
    };
    std::vector<Block> blocks;
    std::vector<float> before;  // chiều cao của mọi ô phía trên
    float used = 0;
    for (const int i : column) {
        before.push_back(used);
        used += cells[static_cast<std::size_t>(i)].height + rowGap;
        blocks.push_back({wanted[static_cast<std::size_t>(i)] - before.back(), 1});
        while (blocks.size() > 1 && blocks[blocks.size() - 2].at() > blocks.back().at()) {
            const Block last = blocks.back();
            blocks.pop_back();
            blocks.back().sum += last.sum;
            blocks.back().count += last.count;
        }
    }
    std::size_t k = 0;
    for (const Block& block : blocks)
        for (int i = 0; i < block.count; ++i, ++k)
            cells[static_cast<std::size_t>(column[k])].y = static_cast<float>(block.at()) + before[k];
}

// Sắp xếp một phần liền nhau, đặt góc trên bên trái ở (0, 0). Trả về chiều cao.
float arrangePart(const std::vector<int>& part, std::vector<ArrangeNode>& nodes, const std::vector<ArrangeLink>& links)
{
    std::vector<int> local(nodes.size(), -1);
    std::vector<Cell> cells;
    for (const int i : part) {
        local[static_cast<std::size_t>(i)] = static_cast<int>(cells.size());
        cells.push_back({nodes[static_cast<std::size_t>(i)].height, nodes[static_cast<std::size_t>(i)].y, i});
    }
    std::vector<Edge> edges;
    for (const ArrangeLink& l : links)
        if (local[static_cast<std::size_t>(l.from)] >= 0 && l.from != l.to)
            edges.push_back({local[static_cast<std::size_t>(l.from)], local[static_cast<std::size_t>(l.to)], l.fromY, l.toY});

    // Nhóm có nhiều port có thể tạo vòng khi nhìn từ ngoài: bỏ qua những dây khép vòng.
    const std::size_t count = cells.size();
    std::vector<std::vector<std::size_t>> leaving(count);
    for (std::size_t e = 0; e < edges.size(); ++e)
        leaving[static_cast<std::size_t>(edges[e].from)].push_back(e);
    std::vector<int> state(count);  // 0 = chưa tới, 1 = đang đi, 2 = xong
    std::vector<bool> closing(edges.size());
    std::vector<int> order;
    const std::function<void(int)> visit = [&](int i) {
        state[static_cast<std::size_t>(i)] = 1;
        for (const std::size_t e : leaving[static_cast<std::size_t>(i)]) {
            const int to = edges[e].to;
            if (state[static_cast<std::size_t>(to)] == 1)
                closing[e] = true;
            else if (state[static_cast<std::size_t>(to)] == 0)
                visit(to);
        }
        state[static_cast<std::size_t>(i)] = 2;
        order.push_back(i);
    };
    for (std::size_t i = 0; i < count; ++i)
        if (state[i] == 0)
            visit(static_cast<int>(i));
    std::vector<Edge> kept;
    for (std::size_t e = 0; e < edges.size(); ++e)
        if (!closing[e])
            kept.push_back(edges[e]);

    // Cột: đứng sau mọi node mà nó nhận dữ liệu. Node không nhận gì thì đứng ngay trước node đầu tiên dùng nó.
    std::vector<int> column(count);
    std::vector<bool> fed(count);
    for (auto it = order.rbegin(); it != order.rend(); ++it)
        for (const Edge& e : kept)
            if (e.from == *it) {
                column[static_cast<std::size_t>(e.to)] = std::max(column[static_cast<std::size_t>(e.to)], column[static_cast<std::size_t>(*it)] + 1);
                fed[static_cast<std::size_t>(e.to)] = true;
            }
    for (std::size_t i = 0; i < count; ++i) {
        int next = 0;
        for (const Edge& e : kept)
            if (e.from == static_cast<int>(i))
                next = next == 0 ? column[static_cast<std::size_t>(e.to)] : std::min(next, column[static_cast<std::size_t>(e.to)]);
        if (!fed[i] && next > 0)
            column[i] = next - 1;
    }
    const int columns = *std::max_element(column.begin(), column.end()) + 1;

    // Chia dây dài thành từng đoạn giữa hai cột liền nhau.
    std::vector<std::vector<int>> grid(static_cast<std::size_t>(columns));
    for (std::size_t i = 0; i < count; ++i)
        grid[static_cast<std::size_t>(column[i])].push_back(static_cast<int>(i));
    std::vector<Edge> pieces;
    for (const Edge& e : kept) {
        int from = e.from;
        float fromY = e.fromY;
        const float start = cells[static_cast<std::size_t>(e.from)].y + e.fromY;
        const float end = cells[static_cast<std::size_t>(e.to)].y + e.toY;
        const int first = column[static_cast<std::size_t>(e.from)];
        const int last = column[static_cast<std::size_t>(e.to)];
        for (int c = first + 1; c < last; ++c) {
            const float t = static_cast<float>(c - first) / static_cast<float>(last - first);
            const int cell = static_cast<int>(cells.size());
            cells.push_back({0, start + (end - start) * t, -1});
            grid[static_cast<std::size_t>(c)].push_back(cell);
            pieces.push_back({from, cell, fromY, 0});
            from = cell;
            fromY = 0;
        }
        pieces.push_back({from, e.to, fromY, e.toY});
    }
    std::vector<std::vector<Edge>> left(cells.size());
    std::vector<std::vector<Edge>> right(cells.size());
    for (const Edge& e : pieces) {
        right[static_cast<std::size_t>(e.from)].push_back(e);
        left[static_cast<std::size_t>(e.to)].push_back(e);
    }

    // Mỗi lượt đưa từng ô tới gần các ô nối với nó, lần lượt nhìn sang cột trái rồi cột phải.
    for (std::vector<int>& cellsOf : grid)
        std::stable_sort(cellsOf.begin(), cellsOf.end(), [&](int a, int b) { return cells[static_cast<std::size_t>(a)].y < cells[static_cast<std::size_t>(b)].y; });
    std::vector<float> wanted(cells.size());
    for (int sweep = 0; sweep < sweeps; ++sweep) {
        const bool forward = sweep % 2 == 0;
        for (int k = 0; k < columns; ++k) {
            std::vector<int>& cellsOf = grid[static_cast<std::size_t>(forward ? k : columns - 1 - k)];
            for (const int i : cellsOf) {
                float sum = 0;
                int parts = 0;
                const auto add = [&](const std::vector<Edge>& near, bool input) {
                    for (const Edge& e : near) {
                        sum += input ? cells[static_cast<std::size_t>(e.from)].y + e.fromY - e.toY
                                     : cells[static_cast<std::size_t>(e.to)].y + e.toY - e.fromY;
                        ++parts;
                    }
                };
                // Mấy lượt cuối nhìn cả hai phía để dây thẳng hơn.
                if (forward || sweep >= sweeps - 4)
                    add(left[static_cast<std::size_t>(i)], true);
                if (!forward || sweep >= sweeps - 4)
                    add(right[static_cast<std::size_t>(i)], false);
                wanted[static_cast<std::size_t>(i)] = parts == 0 ? cells[static_cast<std::size_t>(i)].y : sum / static_cast<float>(parts);
            }
            if (sweep < sweeps - 4)
                std::stable_sort(cellsOf.begin(), cellsOf.end(),
                                 [&](int a, int b) { return wanted[static_cast<std::size_t>(a)] < wanted[static_cast<std::size_t>(b)]; });
            settle(cellsOf, cells, wanted);
        }
    }

    float top = FLT_MAX;
    float bottom = -FLT_MAX;
    for (std::size_t i = 0; i < count; ++i) {
        top = std::min(top, cells[i].y);
        bottom = std::max(bottom, cells[i].y + cells[i].height);
    }
    float x = 0;
    for (const std::vector<int>& cellsOf : grid) {
        float width = 0;
        for (const int i : cellsOf) {
            const Cell& cell = cells[static_cast<std::size_t>(i)];
            if (cell.node < 0)
                continue;
            ArrangeNode& node = nodes[static_cast<std::size_t>(cell.node)];
            node.x = x;
            node.y = cell.y - top;
            width = std::max(width, node.width);
        }
        x += width + columnGap;
    }
    return bottom - top;
}

}  // namespace

void arrange(std::vector<ArrangeNode>& nodes, const std::vector<ArrangeLink>& links)
{
    if (nodes.empty())
        return;
    float left = FLT_MAX;
    float top = FLT_MAX;
    for (const ArrangeNode& node : nodes) {
        left = std::min(left, node.x);
        top = std::min(top, node.y);
    }

    // Các phần không nối với nhau được sắp xếp riêng rồi xếp chồng theo thứ tự trên dưới ban đầu.
    std::vector<int> root(nodes.size());
    std::iota(root.begin(), root.end(), 0);
    const std::function<int(int)> find = [&](int i) {
        int& up = root[static_cast<std::size_t>(i)];
        return up == i ? i : up = find(up);
    };
    for (const ArrangeLink& l : links)
        root[static_cast<std::size_t>(find(l.from))] = find(l.to);
    std::vector<std::vector<int>> parts(nodes.size());
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
        parts[static_cast<std::size_t>(find(i))].push_back(i);
    std::erase_if(parts, [](const std::vector<int>& part) { return part.empty(); });
    const auto topOf = [&](const std::vector<int>& part) {
        float y = FLT_MAX;
        for (const int i : part)
            y = std::min(y, nodes[static_cast<std::size_t>(i)].y);
        return y;
    };
    std::stable_sort(parts.begin(), parts.end(), [&](const auto& a, const auto& b) { return topOf(a) < topOf(b); });

    float y = top;
    for (const std::vector<int>& part : parts) {
        const float height = arrangePart(part, nodes, links);
        for (const int i : part) {
            nodes[static_cast<std::size_t>(i)].x += left;
            nodes[static_cast<std::size_t>(i)].y += y;
        }
        y += height + partGap;
    }
}
