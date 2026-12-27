#pragma once

#include <chrono>
#include <functional>
#include <string>
#include <vector>

#include "core/value.h"

// Chạy code của node Function bằng Python ở tiến trình riêng. Tiến trình được dùng lại cho các lần gọi sau.
// Gọi được từ nhiều luồng cùng lúc, mỗi lần gọi dùng riêng một tiến trình.

struct CodePort {
    std::string name;
    ValueType type;
};

struct CodeResult {
    std::string error;    // rỗng = chạy xong
    int line = 0;         // dòng gây lỗi trong code, 0 = không rõ
    std::string printed;  // những gì code in ra, 64 KB đầu
    std::vector<Bytes> values{};  // theo thứ tự của outputs
    bool stopped = false;  // stop() là true trước khi xong
};

// Gọi transform() trong code. Quá limit hoặc stop() là true thì tắt hẳn tiến trình.
CodeResult runCode(const std::string& code, const std::vector<CodePort>& inputs, const std::vector<SharedBytes>& values,
                   const std::vector<CodePort>& outputs, std::chrono::milliseconds limit, const std::function<bool()>& stop);

// Chương trình Python để dùng, rỗng = python3.
void setPythonPath(const std::string& path);
// Mở thử chương trình này: trả về phiên bản, hoặc error.
std::string pythonVersion(const std::string& path, std::string& error);
