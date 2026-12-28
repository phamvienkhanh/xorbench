#pragma once

#include <string>
#include <vector>

#include "core/node.h"
#include "core/sbox.h"

// Node biến đổi state theo một bảng do người dùng nhập, có sẵn vài bảng quen thuộc.
class TableNode : public Node {
public:
    struct Fact {
        std::string name;
        std::string value;
        std::string help;
    };

    virtual const std::vector<std::string>& presets() const = 0;
    virtual void usePreset(int i) = 0;
    virtual std::vector<Fact> facts() const { return {}; }  // tính chất của bảng đang dùng
    virtual bool sbox(Sbox&) const { return false; }        // bảng S-box đang dùng, nếu node là S-box và bảng đọc được

    static constexpr int table = 1;  // vị trí của input chứa bảng

protected:
    using Node::Node;
};
