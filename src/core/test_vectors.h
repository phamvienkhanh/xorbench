#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/state.h"
#include "core/value.h"

// Bảng test của một nhóm: mỗi hàng là input cho trước và output mong đợi. Nằm trong stored() của khung nhóm.

struct TestVector {
    std::string name{};
    // Theo vị trí của port. Port không có trong này là để trống.
    std::map<int, Bytes> inputs{};
    std::map<int, Bytes> outputs{};  // state thì chỉ có dữ liệu, không có hình dạng

    bool operator==(const TestVector&) const = default;
};

Bytes saveTests(const std::vector<TestVector>& tests);
std::vector<TestVector> loadTests(const Bytes& stored);

// Một cột của bảng.
struct TestPort {
    int slot;
    std::string name;
    ValueType type;
    std::optional<StateShape> shape{};  // của input kiểu state, vì hex không cho biết hình dạng
};

// Giá trị viết ra để sửa: hex, chữ, số, hoặc true và false. Hai hàm này ngược nhau.
std::string testCellText(ValueType type, const Bytes& value);
// Chữ trống = để trống ô. Không đọc được thì error khác rỗng.
std::optional<Bytes> readTestCell(const TestPort& port, bool input, const std::string& text, std::string& error);

struct TestOutcome {
    std::string error{};  // rỗng = đạt
    std::map<int, Bytes> got{};
};

// Hai giá trị khác nhau ra sao, rỗng = giống nhau.
std::string differenceText(ValueType type, const Bytes& expected, const Bytes& got);

struct TestImport {
    std::vector<TestVector> tests{};
    std::string error{};
};
// Dòng đầu là tên port. Tên có ở cả input và output thì cột đầu là input, cột sau là output.
TestImport testsFromCsv(const std::string& csv, const std::vector<TestPort>& inputs, const std::vector<TestPort>& outputs);
