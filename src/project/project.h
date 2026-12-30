#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/graph.h"
#include "core/marks.h"
#include "core/registry.h"
#include "project/settings.h"

inline constexpr float minZoom = 0.25f;
inline constexpr float maxZoom = 3.0f;

inline constexpr float maxNodeWidth = 900;

// Hình dạng node do người dùng chỉnh.
struct NodeShape {
    float width = 0;  // 0 = độ rộng mặc định
    bool collapsed = false;  // chỉ còn thanh tiêu đề
    bool flipped = false;    // input bên phải, output bên trái

    bool operator==(const NodeShape&) const = default;
};

struct ProjectNode {
    NodeId id;
    int type;  // chỉ số trong danh sách loại node
    float x;
    float y;
    NodeId group = 0;  // khung của nhóm chứa node, 0 = ngoài cùng
    NodeShape shape{};
};

// Phần settings đi theo project: cách hiện dây.
struct WireSettings {
    WireStyle style;
    FlowMode flow;

    bool operator==(const WireSettings&) const = default;
};

// Một output được ghim, theo node hiện trên canvas (khung nhóm cho output của nhóm).
struct WatchedPort {
    NodeId node;
    int port;
};

// Các đánh dấu trên dữ liệu của một port. input = true là giá trị tự gõ ở input chưa nối dây.
struct MarkedPort {
    NodeId node;
    bool input;
    int port;
    std::vector<Mark> marks;

    bool operator==(const MarkedPort&) const = default;
};

// Những gì được lưu vào file project. Thứ tự nodes là thứ tự vẽ.
struct Project {
    Graph graph;
    std::vector<ProjectNode> nodes;
    float panX = 0;
    float panY = 0;
    float zoom = 1;
    std::vector<WatchedPort> watched{};
    std::vector<MarkedPort> marked{};
    std::optional<WireSettings> wires;  // không có trong file lưu bởi bản cũ
};

std::string exportProject(const Project& project, const std::vector<NodeType>& types);

// Ném std::exception kèm lý do nếu nội dung không hợp lệ.
// Công tắc tự tác động ra ngoài app (Auto write) luôn tắt sau khi nạp.
Project importProject(const std::string& text, const std::vector<NodeType>& types);

// Có phải file project không, chỉ xem phần đầu; dùng khi file chưa chắc là project.
bool looksLikeProject(const std::filesystem::path& path);

// Ghi ra file tạm rồi mới thay file cũ: nếu lỗi giữa chừng thì file cũ còn nguyên.
bool replaceFile(const std::filesystem::path& path, const std::string& text);
