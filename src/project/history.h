#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/graph.h"
#include "core/registry.h"
#include "project/project.h"

// Undo/redo bằng cách so sánh trạng thái: nơi sửa graph không cần báo gì.
// Không gồm node đang chọn, thứ tự vẽ, pan và zoom.
class History {
public:
    // Thêm một bước nếu trạng thái khác bước hiện tại. Gọi sau evaluate(), khi người dùng không thao tác dở.
    void record(const Graph& graph, const std::vector<ProjectNode>& placed);

    // Bắt đầu lại từ một project vừa mở hoặc vừa tạo: không undo được qua điểm này.
    void reset(const Graph& graph, const std::vector<ProjectNode>& placed);

    // Trạng thái đã lưu ra file. isSaved() so với graph hiện tại, nên undo về đúng chỗ đó cũng tính là đã lưu.
    void markSaved(const Graph& graph, const std::vector<ProjectNode>& placed);
    // Project khôi phục từ bản nháp: chưa trạng thái nào được lưu.
    void markUnsaved() { saved_.reset(); }
    bool isSaved(const Graph& graph, const std::vector<ProjectNode>& placed) const;

    // Đổi mỗi khi trạng thái hiện tại đổi.
    unsigned version() const { return version_; }

    bool canUndo() const { return current_ > 0; }
    bool canRedo() const { return current_ + 1 < steps_.size(); }

    // Đưa graph và placed về bước liền trước hoặc liền sau. Node không đổi thì giữ nguyên đối tượng.
    void undo(Graph& graph, std::vector<ProjectNode>& placed, const std::vector<NodeType>& types);
    void redo(Graph& graph, std::vector<ProjectNode>& placed, const std::vector<NodeType>& types);

private:
    struct NodeState {
        int type;
        float x;
        float y;
        NodeId group;
        NodeShape shape;
        std::string name;
        std::vector<int> choices;
        std::vector<Bytes> locals;
        std::vector<bool> toggles;
        std::vector<std::optional<std::int64_t>> numbers;
        std::vector<std::string> inputLabels;  // tên người dùng đặt cho port
        std::vector<std::string> outputLabels;
        Bytes stored;
    };

    // Node không đổi giữa hai bước thì dùng chung NodeState, để không chép lại dữ liệu lớn.
    struct Step {
        std::map<NodeId, std::shared_ptr<const NodeState>> nodes;
        std::set<Link> links;
    };

    static bool same(const Step& step, const Graph& graph, const std::vector<ProjectNode>& placed);
    static bool matches(const NodeState& state, const Node& node, const ProjectNode& placed);
    static void apply(const Step& step, Graph& graph, std::vector<ProjectNode>& placed,
                      const std::vector<NodeType>& types);

    std::vector<Step> steps_{Step{}};  // bước đầu là canvas trống
    std::size_t current_ = 0;
    std::optional<Step> saved_{Step{}};
    unsigned version_ = 0;
};
