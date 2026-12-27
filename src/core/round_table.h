#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/value.h"

// Kết quả từng vòng của một nhóm lặp. Chỉ giữ những vòng đầu và phần đầu của giá trị dài, để không tốn quá nhiều bộ nhớ.
struct RoundTable {
    static constexpr std::int64_t maxRows = 100'000;
    static constexpr std::size_t maxCell = 1024;
    static constexpr std::size_t maxBytes = std::size_t{64} << 20;

    struct Column {
        std::string name;
        ValueType type;
    };
    struct Cell {
        Bytes value;           // tối đa maxCell byte
        std::size_t size = 0;  // độ dài thật
        bool present = false;  // false = vòng đó không có giá trị này
    };
    struct Row {
        std::int64_t round = 0;  // từ 0
        std::vector<Cell> cells{};
        std::string error{};  // khác rỗng = vòng lỗi
    };

    std::vector<Column> columns{};
    std::vector<Row> rows{};
    std::size_t bytes = 0;
    bool cut = false;  // còn những vòng không được giữ

    static Cell cell(const Bytes& value);
    void add(Row row);
};

// Chữ hiện trong ô: hex cho bytes, dài hơn `most` byte thì cắt bớt và ghi độ dài thật.
std::string cellText(const RoundTable& table, const RoundTable::Row& row, int column, std::size_t most);

// Cột đặc biệt khi sắp xếp.
enum SpecialColumn { RoundColumn = -1, ErrorColumn = -2 };

// Chỉ số các hàng có chứa `filter` (không phân biệt hoa thường) ở một ô nào đó, đã sắp xếp theo cột.
std::vector<int> pickRows(const RoundTable& table, const std::string& filter, bool hideFailed, int sortColumn, bool descending);

// CSV theo RFC 4180, dòng đầu là tên cột.
std::string toCsv(const RoundTable& table, const std::vector<int>& rows);
