#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/registry.h"

// Tìm loại node theo tên, mô tả, nhóm, hoặc theo một lựa chọn của nó: "sha512" ra Hash, "gcm" ra AES.
class NodeSearch {
public:
    explicit NodeSearch(const std::vector<NodeType>& types);

    struct Option {
        int choice;
        int option;
        std::string name;
    };
    struct Hit {
        bool byName = true;           // mọi từ đều có trong tên
        std::vector<Option> options;  // những lựa chọn mà câu tìm nói tới, đặt sẵn khi thêm node
        std::string optionText() const;
    };
    // Không khớp thì rỗng. Các từ cách nhau bằng dấu cách, từ nào cũng phải khớp; không phân biệt hoa thường và dấu gạch.
    std::optional<Hit> find(int type, const std::string& query) const;
    // Các loại khớp, khớp theo tên đứng trước.
    std::vector<int> matches(const std::string& query) const;

    const Node& example(int type) const { return *types_[static_cast<std::size_t>(type)].node; }

private:
    struct Entry {
        std::unique_ptr<Node> node;
        std::string name;  // đã bỏ hoa thường và dấu gạch
        std::string about;
        std::vector<Option> options;
    };
    std::vector<Entry> types_;
};

void applyOptions(Node& node, const std::vector<NodeSearch::Option>& options);
