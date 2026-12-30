#pragma once

#include <string>
#include <vector>

#include "core/graph.h"
#include "project/project.h"
#include "project/protocol.h"

// Sơ đồ trình tự của một cấp: mỗi bên một cột, mỗi tin nhắn một mũi tên, theo thứ tự có thể xảy ra.
struct SequenceArrow {
    int number = 0;     // 0 = dữ liệu không được gửi hoặc nhận đúng cách
    std::string from;   // tên cột
    std::string to;     // "" = chưa có ai nhận
    std::string name;
    std::string via;    // các node trên đường truyền
    std::string fault;  // "" = không có gì sai
    NodeId source = 0;  // output mang dữ liệu mà bên nhận được
    int port = 0;
    NodeId node = 0;    // node để tới khi bấm vào mũi tên

    bool operator==(const SequenceArrow&) const = default;
};

struct Sequence {
    std::vector<std::string> columns;
    std::vector<SequenceArrow> arrows;

    bool operator==(const Sequence&) const = default;
};

Sequence makeSequence(const Graph& graph, const std::vector<ProjectNode>& placed, const Protocol& protocol, NodeId level);
