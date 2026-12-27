#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/value.h"

// Port và code của node Function. Tất cả nằm trong stored() để lưu cùng project và undo.

inline constexpr int maxFunctionPorts = 16;  // cho input, và cho output

struct FunctionPort {
    int slot;  // vị trí của port trong node, không đổi khi thêm bớt port khác nên dây giữ nguyên chỗ
    std::string name;  // tên trong Python
    ValueType type;

    bool operator==(const FunctionPort&) const = default;
};

struct FunctionSetup {
    std::vector<FunctionPort> inputs;  // theo thứ tự slot
    std::vector<FunctionPort> outputs;
    std::string code;

    bool operator==(const FunctionSetup&) const = default;
};

Bytes writeFunction(const FunctionSetup& setup);
// Không có nếu không đọc được.
std::optional<FunctionSetup> readFunction(const Bytes& stored);

// Vì sao tên này không dùng được cho ports[own], rỗng = được.
std::string portNameError(const std::string& name, const std::vector<FunctionPort>& ports, int own);
// Port mới ở slot trống đầu tiên, tên là base, base2, base3...; đã đủ port thì không đổi gì.
void addPort(std::vector<FunctionPort>& ports, const std::string& base);

// Những gì lần chạy gần nhất để lại ngoài output.
struct CodeRun {
    std::string printed;
    int line = 0;  // dòng gây lỗi, 0 = không rõ
};
