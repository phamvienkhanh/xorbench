#pragma once

#include <string>
#include <vector>

#include "core/matrix.h"
#include "core/sbox.h"
#include "core/table_node.h"

// Các bước quen thuộc của mã khối, làm trên state theo một bảng.

class SboxNode : public TableNode {
public:
    SboxNode();
    std::string label() const override;
    const std::vector<std::string>& presets() const override;
    void usePreset(int i) override;
    std::vector<Fact> facts() const override;
    bool sbox(Sbox& box) const override { return used(box).empty(); }

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string used(Sbox& box) const;  // bảng đang dùng, đã đảo nếu cần
};

class PermutationNode : public TableNode {
public:
    PermutationNode();
    std::string label() const override;
    const std::vector<std::string>& presets() const override;
    void usePreset(int i) override;

private:
    void choiceChanged() override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class MatrixNode : public TableNode {
public:
    enum { State, Table, Polynomial };  // input

    MatrixNode();
    std::string label() const override;
    const std::vector<std::string>& presets() const override;
    void usePreset(int i) override;
    std::vector<Fact> facts() const override;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string used(int bits, GfMatrix& matrix) const;  // ma trận đang dùng, đã đảo nếu cần
};
