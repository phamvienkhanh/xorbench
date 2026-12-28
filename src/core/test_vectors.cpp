#include "core/test_vectors.h"

#include <algorithm>
#include <sstream>

#include "core/inspect.h"
#include "core/parse.h"

namespace {

// Các ô của từng hàng, theo RFC 4180.
std::vector<std::vector<std::string>> csvRows(const std::string& csv)
{
    std::vector<std::vector<std::string>> rows{{""}};
    bool quoted = false;
    for (std::size_t i = csv.starts_with("\xEF\xBB\xBF") ? 3 : 0; i < csv.size(); ++i) {
        const char c = csv[i];
        std::string& cell = rows.back().back();
        if (quoted && c == '"' && i + 1 < csv.size() && csv[i + 1] == '"') {
            cell += '"';
            ++i;
        } else if (c == '"') {
            quoted = !quoted;
        } else if (quoted) {
            cell += c;
        } else if (c == ',') {
            rows.back().emplace_back();
        } else if (c == '\n') {
            rows.push_back({""});
        } else if (c != '\r') {
            cell += c;
        }
    }
    std::erase_if(rows, [](const auto& row) { return row.size() == 1 && row[0].empty(); });
    return rows;
}

std::string trimmed(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(" \t\r\n") + 1 - first);
}

}  // namespace

// Mỗi dòng một mục: "test <tên>", rồi "in <port> <giá trị>" và "out <port> <giá trị>", đều viết bằng hex.
Bytes saveTests(const std::vector<TestVector>& tests)
{
    std::string text;
    for (const TestVector& test : tests) {
        text += "test " + hexText(toBytes(test.name), "") + "\n";
        for (const auto& [slot, value] : test.inputs)
            text += "in " + std::to_string(slot) + " " + hexText(value, "") + "\n";
        for (const auto& [slot, value] : test.outputs)
            text += "out " + std::to_string(slot) + " " + hexText(value, "") + "\n";
    }
    return toBytes(text);
}

std::vector<TestVector> loadTests(const Bytes& stored)
{
    std::vector<TestVector> tests;
    std::istringstream lines(toString(stored));
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::string kind;
        std::string value;
        int slot = 0;
        words >> kind;
        if (kind == "test") {
            words >> value;
            tests.push_back({toString(parseHex(value).value_or(Bytes{}))});
        } else if ((kind == "in" || kind == "out") && words >> slot && !tests.empty()) {
            words >> value;
            (kind == "in" ? tests.back().inputs : tests.back().outputs)[slot] = parseHex(value).value_or(Bytes{});
        }
    }
    return tests;
}

std::string testCellText(ValueType type, const Bytes& value)
{
    if (type == ValueType::Bool)
        return boolText(value);
    if (type == ValueType::Text || type == ValueType::Number)
        return toUtf8(value);
    return hexText(type == ValueType::State && shapeOf(value) ? stateData(value) : value, "");
}

std::optional<Bytes> readTestCell(const TestPort& port, bool input, const std::string& text, std::string& error)
{
    error.clear();
    if (port.type == ValueType::Text)
        return text.empty() ? std::nullopt : std::optional(toBytes(text));
    const std::string word = trimmed(text);
    if (word.empty())
        return std::nullopt;
    if (port.type == ValueType::Bool) {
        if (word == "true" || word == "false")
            return boolBytes(word == "true");
        error = "\"" + port.name + "\" must be true or false";
        return std::nullopt;
    }
    if (port.type == ValueType::Number) {
        if (const auto value = parseNumber(toBytes(word)).value)
            return toBytes(std::to_string(*value));
        error = "\"" + port.name + "\" must be a whole number";
        return std::nullopt;
    }
    const std::optional<Bytes> bytes = parseHex(word);
    if (!bytes) {
        error = "\"" + port.name + "\" must be hex, two digits for each byte";
        return std::nullopt;
    }
    if (port.type != ValueType::State || !input)
        return bytes;
    if (!port.shape) {
        error = "Connect a State to \"" + port.name + "\" first, so its shape is known";
        return std::nullopt;
    }
    if (bytes->size() != port.shape->bytes()) {
        error = "\"" + port.name + "\" is " + port.shape->text() + " and needs " + byteCount(port.shape->bytes()) + ", got " + byteCount(bytes->size());
        return std::nullopt;
    }
    return makeState(*port.shape, *bytes);
}

std::string differenceText(ValueType type, const Bytes& expected, const Bytes& got)
{
    if (expected == got)
        return {};
    if (isShort(type))
        return "expected " + testCellText(type, expected) + ", got " + testCellText(type, got);
    if (expected.size() != got.size())
        return "expected " + byteCount(expected.size()) + ", got " + byteCount(got.size());
    std::size_t first = expected.size();
    std::size_t wrong = 0;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (expected[i] == got[i])
            continue;
        first = std::min(first, i);
        ++wrong;
    }
    return std::to_string(wrong) + " of " + byteCount(expected.size()) + " wrong, the first at offset " + std::to_string(first);
}

TestImport testsFromCsv(const std::string& csv, const std::vector<TestPort>& inputs, const std::vector<TestPort>& outputs)
{
    const std::vector<std::vector<std::string>> rows = csvRows(csv);
    if (rows.empty())
        return {{}, "The file is empty"};
    struct Column {
        const TestPort* port;
        bool input;
    };
    std::vector<Column> columns;
    std::vector<const TestPort*> used;
    int nameColumn = -1;
    for (std::size_t i = 0; i < rows[0].size(); ++i) {
        const std::string title = trimmed(rows[0][i]);
        const auto find = [&](const std::vector<TestPort>& ports) -> const TestPort* {
            const auto it = std::find_if(ports.begin(), ports.end(), [&](const TestPort& port) {
                return port.name == title && std::find(used.begin(), used.end(), &port) == used.end();
            });
            return it == ports.end() ? nullptr : &*it;
        };
        const TestPort* port = find(inputs);
        const bool input = port != nullptr;
        port = input ? port : find(outputs);
        if (port == nullptr && title == "name" && nameColumn < 0) {
            nameColumn = static_cast<int>(i);
        } else if (port == nullptr) {
            std::string names;
            for (const auto* ports : {&inputs, &outputs})
                for (const TestPort& p : *ports)
                    names += (names.empty() ? "" : ", ") + p.name;
            return {{}, "Column \"" + title + "\" is not a port of this group. Its ports are: " + names};
        }
        used.push_back(port);
        columns.push_back({port, input});
    }
    TestImport result;
    for (std::size_t r = 1; r < rows.size(); ++r) {
        TestVector test;
        if (rows[r].size() > columns.size())
            return {{}, "Row " + std::to_string(r) + " has more cells than the first line"};
        for (std::size_t i = 0; i < rows[r].size(); ++i) {
            if (static_cast<int>(i) == nameColumn) {
                test.name = trimmed(rows[r][i]);
                continue;
            }
            std::string error;
            std::optional<Bytes> value = readTestCell(*columns[i].port, columns[i].input, rows[r][i], error);
            if (!error.empty())
                return {{}, "Row " + std::to_string(r) + ": " + error};
            if (value)
                (columns[i].input ? test.inputs : test.outputs)[columns[i].port->slot] = std::move(*value);
        }
        result.tests.push_back(std::move(test));
    }
    return result;
}
