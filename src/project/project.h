#pragma once

#include <string>
#include <vector>

#include "core/graph.h"
#include "core/registry.h"

inline constexpr float minZoom = 0.25f;
inline constexpr float maxZoom = 3.0f;

struct ProjectNode {
    NodeId id;
    int type;  // chỉ số trong danh sách loại node
    float x;
    float y;
};

// Những gì được lưu vào file project. Thứ tự nodes là thứ tự vẽ.
struct Project {
    Graph graph;
    std::vector<ProjectNode> nodes;
    float panX = 0;
    float panY = 0;
    float zoom = 1;
};

std::string exportProject(const Project& project, const std::vector<NodeType>& types);

// Ném std::exception kèm lý do nếu nội dung không hợp lệ.
// Công tắc tự tác động ra ngoài app (Auto write) luôn tắt sau khi nạp.
Project importProject(const std::string& text, const std::vector<NodeType>& types);
