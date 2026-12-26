#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/graph.h"
#include "core/registry.h"
#include "project/settings.h"

inline constexpr float minZoom = 0.25f;
inline constexpr float maxZoom = 3.0f;

struct ProjectNode {
    NodeId id;
    int type;  // chỉ số trong danh sách loại node
    float x;
    float y;
    NodeId group = 0;  // khung của nhóm chứa node, 0 = ngoài cùng
};

// Phần settings đi theo project: cách hiện dây.
struct WireSettings {
    WireStyle style;
    FlowMode flow;

    bool operator==(const WireSettings&) const = default;
};

// Những gì được lưu vào file project. Thứ tự nodes là thứ tự vẽ.
struct Project {
    Graph graph;
    std::vector<ProjectNode> nodes;
    float panX = 0;
    float panY = 0;
    float zoom = 1;
    std::optional<WireSettings> wires;  // không có trong file lưu bởi bản cũ
};

std::string exportProject(const Project& project, const std::vector<NodeType>& types);

// Ném std::exception kèm lý do nếu nội dung không hợp lệ.
// Công tắc tự tác động ra ngoài app (Auto write) luôn tắt sau khi nạp.
Project importProject(const std::string& text, const std::vector<NodeType>& types);

// Ghi ra file tạm rồi mới thay file cũ: nếu lỗi giữa chừng thì file cũ còn nguyên.
bool replaceFile(const std::filesystem::path& path, const std::string& text);
