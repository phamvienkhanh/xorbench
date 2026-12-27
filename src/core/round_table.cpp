#include "core/round_table.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <numeric>
#include <optional>
#include <utility>

#include "core/parse.h"

namespace {

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Âm nếu a đứng trước b. Ô không có giá trị đứng đầu; số so theo giá trị, còn lại so từng byte.
int compare(const RoundTable::Cell& a, const RoundTable::Cell& b, ValueType type)
{
    if (!a.present || !b.present)
        return static_cast<int>(a.present) - static_cast<int>(b.present);
    if (type == ValueType::Number) {
        const auto x = parseNumber(a.value).value;
        const auto y = parseNumber(b.value).value;
        if (x && y)
            return *x < *y ? -1 : *x > *y ? 1 : 0;
    }
    const auto order = a.value <=> b.value;
    return order < 0 ? -1 : order > 0 ? 1 : a.size < b.size ? -1 : a.size > b.size ? 1 : 0;
}

std::string quoted(const std::string& text)
{
    if (text.find_first_of("\",\r\n") == std::string::npos)
        return text;
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"')
            out += '"';
        out += c;
    }
    return out + "\"";
}

}  // namespace

RoundTable::Cell RoundTable::cell(const Bytes& value)
{
    const auto kept = static_cast<std::ptrdiff_t>(std::min(value.size(), maxCell));
    return {Bytes(value.begin(), value.begin() + kept), value.size(), true};
}

void RoundTable::add(Row row)
{
    if (cut || row.round >= maxRows || bytes >= maxBytes) {
        cut = true;
        return;
    }
    for (const Cell& cell : row.cells)
        bytes += cell.value.size();
    rows.push_back(std::move(row));
}

std::string cellText(const RoundTable& table, const RoundTable::Row& row, int column, std::size_t most)
{
    const RoundTable::Cell& cell = row.cells[static_cast<std::size_t>(column)];
    if (!cell.present)
        return "";
    const ValueType type = table.columns[static_cast<std::size_t>(column)].type;
    if (type == ValueType::Bool)
        return boolText(cell.value);
    if (type == ValueType::Number)
        return toString(cell.value);
    const Bytes head(cell.value.begin(), cell.value.begin() + static_cast<std::ptrdiff_t>(std::min(cell.value.size(), most)));
    std::string text;
    if (type == ValueType::Text) {
        text = toUtf8(head);
    } else {
        constexpr char digits[] = "0123456789abcdef";
        for (const std::uint8_t byte : head) {
            text += digits[byte >> 4];
            text += digits[byte & 15];
        }
    }
    return head.size() < cell.size ? text + "... (" + std::to_string(cell.size) + " bytes)" : text;
}

std::vector<int> pickRows(const RoundTable& table, const std::string& filter, bool hideFailed, int sortColumn, bool descending)
{
    const std::string wanted = lower(filter);
    std::vector<int> picked(table.rows.size());
    std::iota(picked.begin(), picked.end(), 0);
    std::erase_if(picked, [&](int index) {
        const RoundTable::Row& row = table.rows[static_cast<std::size_t>(index)];
        if (hideFailed && !row.error.empty())
            return true;
        if (wanted.empty() || lower(row.error).find(wanted) != std::string::npos)
            return false;
        for (int i = 0; i < static_cast<int>(row.cells.size()); ++i)
            if (lower(cellText(table, row, i, RoundTable::maxCell)).find(wanted) != std::string::npos)
                return false;
        return true;
    });
    const auto order = [&](int a, int b) {
        const RoundTable::Row& x = table.rows[static_cast<std::size_t>(a)];
        const RoundTable::Row& y = table.rows[static_cast<std::size_t>(b)];
        if (sortColumn == RoundColumn)
            return a - b;
        if (sortColumn == ErrorColumn)
            return x.error.compare(y.error);
        const auto column = static_cast<std::size_t>(sortColumn);
        return compare(x.cells[column], y.cells[column], table.columns[column].type);
    };
    std::stable_sort(picked.begin(), picked.end(), [&](int a, int b) { return descending ? order(b, a) < 0 : order(a, b) < 0; });
    return picked;
}

std::string toCsv(const RoundTable& table, const std::vector<int>& rows)
{
    std::string csv = "round";
    for (const RoundTable::Column& column : table.columns)
        csv += "," + quoted(column.name);
    csv += ",error\r\n";
    for (const int index : rows) {
        const RoundTable::Row& row = table.rows[static_cast<std::size_t>(index)];
        csv += std::to_string(row.round + 1);
        for (int i = 0; i < static_cast<int>(row.cells.size()); ++i)
            csv += "," + quoted(cellText(table, row, i, RoundTable::maxCell));
        csv += "," + quoted(row.error) + "\r\n";
    }
    return csv;
}

RoundSeries seriesOf(const RoundTable& table, std::vector<int> rows, int column)
{
    std::sort(rows.begin(), rows.end());  // các hàng của bảng nằm theo thứ tự vòng
    const ValueType type = table.columns[static_cast<std::size_t>(column)].type;
    const auto numberIn = [type](const RoundTable::Cell& cell) -> std::optional<double> {
        if (type == ValueType::Bool)
            return cell.value.empty() ? std::nullopt : std::optional(cell.value[0] != 0 ? 1.0 : 0.0);
        const std::string text = toString(cell.value);
        double value = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
        const bool whole = parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && std::isfinite(value);
        return whole ? std::optional(value) : std::nullopt;
    };
    RoundSeries series;
    const auto fill = [&] {
        for (const int row : rows) {
            const RoundTable::Cell& cell = table.rows[static_cast<std::size_t>(row)].cells[static_cast<std::size_t>(column)];
            if (!cell.present || !table.rows[static_cast<std::size_t>(row)].error.empty())
                continue;
            const std::optional<double> value = series.lengths ? static_cast<double>(cell.size) : numberIn(cell);
            if (value)
                series.points.push_back({table.rows[static_cast<std::size_t>(row)].round, *value, row});
            else if (type == ValueType::Text)
                return false;
        }
        return true;
    };
    series.lengths = type == ValueType::Bytes || type == ValueType::None;
    if (!fill()) {
        series.points.clear();
        series.lengths = true;
        fill();
    }
    return series;
}
