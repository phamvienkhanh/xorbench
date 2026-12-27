#include "nodes/layout.h"

#include <algorithm>
#include <cctype>

#include "core/parse.h"

namespace {

std::string trimmed(const std::string& text)
{
    const auto first = text.find_first_not_of(" \t\r");
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

// Đọc spec dạng u8, i16le, u32be... Trả về false nếu không phải.
bool parseInteger(std::string spec, LayoutField& field)
{
    std::transform(spec.begin(), spec.end(), spec.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const char sign : {'u', 'i'})
        for (const std::size_t size : {1, 2, 4, 8})
            for (const char* order : {"le", "be"}) {
                const std::string base = sign + std::to_string(size * 8);
                if (spec != base + order && !(size == 1 && spec == base))
                    continue;
                field.kind = LayoutField::Integer;
                field.size = size;
                field.bigEndian = order[0] == 'b';
                field.isSigned = sign == 'i';
                return true;
            }
    return false;
}

}  // namespace

std::string parseLayout(const std::string& layout, std::vector<LayoutField>& fields)
{
    // Tên trường thành tên port và được lưu trong file project, là JSON.
    if (!isUtf8(toBytes(layout)))
        return "Layout is not valid UTF-8 text";
    bool afterRest = false;
    std::size_t rest = 0;
    int number = 0;
    for (std::size_t begin = 0; begin <= layout.size();) {
        const std::size_t end = std::min(layout.find('\n', begin), layout.size());
        const std::string line = trimmed(layout.substr(begin, end - begin));
        begin = end + 1;
        ++number;
        if (line.empty())
            continue;
        const std::string where = "Layout line " + std::to_string(number) + ": ";
        const std::size_t colon = line.rfind(':');
        if (colon == std::string::npos)
            return where + "expected name: size";
        LayoutField field;
        field.name = trimmed(line.substr(0, colon));
        const std::string spec = trimmed(line.substr(colon + 1));
        if (field.name.empty())
            return where + "missing name";
        if (spec.empty())
            return where + "missing size";
        const auto named = [&](const std::string& name) {
            return std::find_if(fields.begin(), fields.end(), [&](const LayoutField& f) { return f.name == name; });
        };
        if (named(field.name) != fields.end())
            return where + "\"" + field.name + "\" is used twice";
        if (fields.size() == maxFields)
            return where + "at most " + std::to_string(maxFields) + " fields";

        if (const NumberInput size = parseNumber(toBytes(spec)); size.value) {
            if (*size.value < 0)
                return where + "size must be 0 or more";
            field.size = static_cast<std::size_t>(*size.value);
        } else if (spec == "*") {
            if (afterRest)
                return where + "only one field can use *";
            field.kind = LayoutField::Rest;
            afterRest = true;
            rest = fields.size();
        } else if (!parseInteger(spec, field)) {
            const auto source = named(spec);
            if (source == fields.end())
                return where + "unknown size \"" + spec + "\"";
            if (source->kind != LayoutField::Integer)
                return where + "\"" + spec + "\" is not a number field";
            field.source = static_cast<std::size_t>(source - fields.begin());
            // Trường sau * được đặt từ cuối dữ liệu, nên kích thước của nó phải biết trước đó.
            if (afterRest && field.source > rest)
                return where + "\"" + spec + "\" must come before *";
            field.kind = LayoutField::Reference;
        }
        fields.push_back(field);
    }
    return {};
}

std::vector<int> fieldMoves(const std::vector<std::string>& before, const std::vector<LayoutField>& fields)
{
    const auto has = [&](const std::string& name) { return std::find(before.begin(), before.end(), name) != before.end(); };
    std::vector<int> moves(maxFields, -1);
    for (std::size_t i = 0; i < before.size(); ++i) {
        const auto same = std::find_if(fields.begin(), fields.end(), [&](const LayoutField& f) { return f.name == before[i]; });
        if (same != fields.end())
            moves[i] = static_cast<int>(same - fields.begin());
        else if (before.size() == fields.size() && !has(fields[i].name))
            moves[i] = static_cast<int>(i);
    }
    return moves;
}
