#pragma once

#include <random>
#include <string>
#include <vector>

#include "core/group_test.h"
#include "core/state.h"
#include "project/repeat.h"

// Chạy thử các nhóm cho những node GroupTestNode.

// Port được chọn ở number `i` của node: port đầu tiên của nhóm nếu để trống, -1 nếu nhóm không có port đó.
int testedPort(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group, bool input, const Number& number);

// Các nhóm mà node này thử được: mọi nhóm, trừ những nhóm chứa chính nó.
std::vector<NodeId> testableGroups(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId node);

// Tạo dữ liệu cho một input của nhóm. Độ dài và hình dạng theo giá trị đang nối vào, chưa có thì dùng 16 byte.
class TestData {
public:
    enum class Fill { Zeros, Ones, Random };

    TestData(const Node& inputs, int port);
    const std::string& error() const { return error_; }
    std::string key() const;
    std::size_t size() const { return size_; }  // số byte dữ liệu
    SharedBytes make(Fill fill, std::mt19937_64& random) const;

private:
    std::string error_;
    ValueType type_;
    std::size_t size_ = 16;
    std::optional<StateShape> shape_;
    SharedBytes fixed_;  // number giữ nguyên giá trị
};
std::mt19937_64 testRandom(std::int64_t seed, std::int64_t test);  // cùng số thì cùng dữ liệu, trên mọi máy

GroupTestRun prepareTest(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, NodeId id,
                         const GroupTestNode& node);
