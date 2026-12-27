#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/graph.h"

// Một port có chứa thứ đang tìm.
struct DataMatch {
    NodeId node;
    bool input;  // giá trị tự gõ ở input chưa nối dây
    int port;
    bool asText;  // khớp với chữ người dùng gõ; nếu không thì khớp với các byte mà chữ đó mô tả (hex)
    std::vector<std::size_t> at;  // tối đa maxDataMatches chỗ
    std::size_t size;             // số byte của mỗi chỗ
};
inline constexpr std::size_t maxDataMatches = 1000;

// Tìm chữ này, và nếu nó là hex thì cả các byte đó, trong dữ liệu của mọi node.
std::vector<DataMatch> findData(const Graph& graph, const std::string& wanted);
