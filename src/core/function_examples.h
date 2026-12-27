#pragma once

#include <vector>

#include "core/function.h"

// Các đoạn mẫu cho node Function, gồm cả port. Mỗi mẫu là một lớp hay gặp của mật mã đối xứng.
struct FunctionExample {
    const char* name;
    const char* about;
    FunctionSetup setup;
};

const std::vector<FunctionExample>& functionExamples();
