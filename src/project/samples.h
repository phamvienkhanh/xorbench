#pragma once

#include <string>
#include <vector>

// Project mẫu có sẵn trong app.
struct Sample {
    std::string name;
    std::string description;
    std::string project;  // nội dung file project
};

const std::vector<Sample>& samples();
