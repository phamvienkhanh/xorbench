#pragma once

#include <cstdint>
#include <optional>

#include "core/node.h"

// Node chỉ có nghĩa bên trong một nhóm được lặp, xem project/repeat.h. Bình thường nó đưa ra giá trị của vòng đầu;
// khi chạy các vòng thì mỗi vòng được đưa cho một giá trị mới.
class RoundNode : public Node {
public:
    void give(Bytes value);
    void setRepeated(bool repeated);  // nằm trong một nhóm đang bật Repeat

protected:
    using Node::Node;

    std::optional<Bytes> given_;
    bool repeated_ = false;
};

// Nhớ một giá trị qua các vòng: giá trị vào next ở vòng này là output của vòng sau.
class PreviousRoundNode : public RoundNode {
public:
    static constexpr int next = 1;

    PreviousRoundNode();

private:
    bool needsInput(int i) const override { return i != next && !given_; }
    void choiceChanged() override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Số thứ tự vòng, từ 0.
class RoundNumberNode : public RoundNode {
public:
    RoundNumberNode();

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};
