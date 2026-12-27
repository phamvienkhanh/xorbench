#pragma once

#include <string>
#include <vector>

#include "core/code_trust.h"
#include "core/registry.h"
#include "project/project.h"

// Project mẫu có sẵn trong app.
struct Sample {
    std::string name;
    std::string description;
    std::string project;  // nội dung file project
};

const std::vector<Sample>& samples();

// Mở một mẫu. Code trong mẫu đi kèm app nên được phép chạy.
inline Project openSample(const Sample& sample, const std::vector<NodeType>& types)
{
    Project project = importProject(sample.project, types);
    for (const auto& [id, node] : project.graph.nodes())
        if (node->codeRun() != nullptr)
            trustCode(node->codeKey());
    return project;
}
