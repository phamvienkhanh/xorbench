#pragma once

#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/test_vectors.h"
#include "project/repeat.h"

// Các cột của bảng test: những port đang dùng của nhóm.
std::vector<TestPort> testPorts(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group, bool inputs);

// Input và output hiện tại của nhóm thành một hàng. Port chưa có giá trị thì để trống.
TestVector currentTest(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group);

// Chạy bảng test của các nhóm ở nền, chạy lại khi nội dung nhóm hoặc bảng đổi.
class TestRunner {
public:
    struct Results {
        std::vector<TestOutcome> outcomes;
        int passed = 0;
    };

    TestRunner() = default;
    ~TestRunner();
    TestRunner(const TestRunner&) = delete;
    TestRunner& operator=(const TestRunner&) = delete;

    // Gọi sau mỗi lần evaluateGroups().
    void update(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types);

    // Kết quả của bảng hiện tại; nullptr nếu nhóm không có bảng hoặc chưa chạy xong.
    const Results* results(NodeId group) const;
    bool busy() const;

private:
    struct Job {
        std::string key;
        std::shared_ptr<RepeatProgress> progress;
        std::future<Results> results;
    };
    struct Group {
        std::uint64_t computed = 0;  // mốc tính mới nhất lúc xem lần trước
        std::string key;             // của nội dung hiện tại
        std::string doneKey;
        Results done;
        std::optional<Job> job;
    };
    static bool finished(const Job& job);

    std::map<NodeId, Group> groups_;
    std::vector<Job> left_;  // đã hủy, chờ kết thúc
};
