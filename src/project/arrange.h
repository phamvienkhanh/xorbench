#pragma once

#include <vector>

// Tự sắp xếp node thành các cột theo chiều dữ liệu đi, từ trái sang phải. Không phụ thuộc giao diện.

struct ArrangeNode {
    float x;  // vị trí hiện tại, để giữ thứ tự trên dưới khi có thể
    float y;
    float width;
    float height;
};

struct ArrangeLink {
    int from;  // chỉ số trong danh sách node
    int to;
    float fromY;  // vị trí port so với mép trên của node
    float toY;
};

// Đổi x và y của các node. Góc trên bên trái của cả sơ đồ giữ nguyên chỗ.
void arrange(std::vector<ArrangeNode>& nodes, const std::vector<ArrangeLink>& links);
