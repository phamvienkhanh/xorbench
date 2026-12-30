#pragma once

#include <vector>

#include "core/function.h"

// Các đoạn mẫu cho node Function, gồm cả port. Mỗi mẫu là một bước hay gặp khi dựng giao thức.
struct FunctionExample {
    const char* name;
    const char* about;
    FunctionSetup setup;
};

const std::vector<FunctionExample>& functionExamples();
