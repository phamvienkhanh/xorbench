#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/group_end.h"
#include "core/graph.h"
#include "core/registry.h"
#include "project/project.h"

// Chạy một nhóm nhiều vòng. Lựa chọn nằm trên node Outputs của nhóm. Node Previous Round bên trong giữ một giá trị
// cho vòng sau, node Round Number cho số thứ tự vòng; cả hai theo nhóm gần nhất đang bật Repeat.
// Output lấy của vòng cuối hoặc ghép lại từ mọi vòng. Riêng bool và number không ghép được nên luôn lấy của vòng cuối.

// Nhóm có khung `group` được lặp ra sao; on = false nếu không lặp.
RepeatPlan repeatPlan(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group);

// Các giá trị này nằm trong numbers() của node Outputs.
enum RepeatNumber { Rounds, BlockSize, Split, RoundsFrom, StopWhen };

// Input này dùng làm số vòng được. Port chỉ để nhận số vòng thì không nối vào đâu bên trong nên không có kiểu.
bool canCount(const Node& in, int port);
// Output này dùng làm điều kiện dừng được.
bool canStop(const Node& out, int port);
// Input này cắt thành khối hoặc dòng được, tức là có dữ liệu bytes hoặc text.
bool canSplit(const Node& in, int port);

// Lỗi của node này được bỏ qua, vì nó nằm trong một nhóm lặp (là `group` hoặc ở bên trong `group`) có bật bỏ qua vòng lỗi.
bool errorSkipped(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId id, NodeId group);

// Gọi một nhóm như gọi một hàm. Mọi lần chạy đều trên bản sao, nên gọi được từ nhiều luồng và sơ đồ không đổi.
class GroupCall {
public:
    GroupCall(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, NodeId group);

    const std::string& error() const { return error_; }  // khác rỗng = cách lặp của nhóm chưa đúng
    const std::string& key() const { return key_; }      // cùng key thì cùng input cho cùng kết quả
    bool splits() const { return splits_; }              // mỗi vòng một phần của dữ liệu

    // Mỗi port của nhóm một giá trị, theo kiểu của port; nullptr = không có. keep > 0: chỉ chạy tối đa
    // bấy nhiêu vòng, và giữ kết quả của từng vòng.
    RepeatResult run(const std::vector<SharedBytes>& inputs, RepeatProgress& progress, std::int64_t keep = 0) const;

private:
    std::string error_;
    std::string key_;
    bool splits_ = false;
    std::function<RepeatResult(const std::vector<SharedBytes>&, RepeatProgress&, std::int64_t)> run_;
};

// Chạy work(0), work(1)... trên các luồng còn rảnh. work(i) trả về false thì những việc sau i không cần nữa,
// còn những việc trước i vẫn chạy xong.
void inParallel(std::int64_t count, const RepeatProgress& progress, const std::function<bool(std::int64_t)>& work);

// Như evaluate(), và chạy các nhóm lặp ở nền. Gọi evaluate() thường thì nhóm lặp chờ tới lần gọi hàm này.
void evaluateGroups(Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types);
