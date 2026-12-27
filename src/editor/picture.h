#pragma once

#include <memory>
#include <vector>

#include "imgui.h"

// Sơ đồ đã vẽ sẵn để xuất ra ảnh, tọa độ là pixel của ảnh. Mỗi node một danh sách, vì một danh sách có giới hạn số đỉnh.
struct Picture {
    std::vector<std::unique_ptr<ImDrawList>> lists;
    int width = 0;
    int height = 0;
    ImU32 background = 0;
};
