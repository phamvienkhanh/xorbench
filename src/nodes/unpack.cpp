#include "nodes/nodes.h"

#include <algorithm>
#include <cctype>

#include "core/parse.h"

// Tách data thành các trường theo một layout dạng text, mỗi dòng "tên: kích thước".

namespace {

constexpr int maxFields = 16;
constexpr const char* defaultLayout = "first: 16\nrest: *";

std::vector<OutputPort> unpackOutputs()
{
    std::vector<OutputPort> outputs;
    for (int i = 0; i < maxFields; ++i)
        outputs.push_back({"field " + std::to_string(i + 1), ValueType::Bytes, false});
    return outputs;
}

std::string trimmed(const std::string& text)
{
    const auto first = text.find_first_not_of(" \t\r");
    return first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

std::string counted(std::size_t bytes)
{
    return std::to_string(bytes) + (bytes == 1 ? " byte" : " bytes");
}

}  // namespace

// Một dòng của layout.
struct UnpackNode::Field {
    enum Kind { Fixed, Rest, Integer, Reference };

    std::string name;
    Kind kind = Fixed;
    std::size_t size = 0;  // Fixed và Integer
    bool bigEndian = false;
    bool isSigned = false;
    std::size_t source = 0;  // Reference: vị trí của trường số cho biết kích thước
};

// Đọc spec dạng u8, i16le, u32be... Trả về false nếu không phải.
bool UnpackNode::parseInteger(std::string spec, Field& field)
{
    std::transform(spec.begin(), spec.end(), spec.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const char sign : {'u', 'i'})
        for (const std::size_t size : {1, 2, 4, 8})
            for (const char* order : {"le", "be"}) {
                const std::string base = sign + std::to_string(size * 8);
                if (spec != base + order && !(size == 1 && spec == base))
                    continue;
                field.kind = Field::Integer;
                field.size = size;
                field.bigEndian = order[0] == 'b';
                field.isSigned = sign == 'i';
                return true;
            }
    return false;
}

// Trả về thông báo lỗi, rỗng nếu layout hợp lệ.
std::string UnpackNode::parseLayout(const std::string& layout, std::vector<Field>& fields)
{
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
        Field field;
        field.name = trimmed(line.substr(0, colon));
        const std::string spec = trimmed(line.substr(colon + 1));
        if (field.name.empty())
            return where + "missing name";
        if (spec.empty())
            return where + "missing size";
        const auto named = [&](const std::string& name) {
            return std::find_if(fields.begin(), fields.end(), [&](const Field& f) { return f.name == name; });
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
            field.kind = Field::Rest;
            afterRest = true;
            rest = fields.size();
        } else if (!parseInteger(spec, field)) {
            const auto source = named(spec);
            if (source == fields.end())
                return where + "unknown size \"" + spec + "\"";
            if (source->kind != Field::Integer)
                return where + "\"" + spec + "\" is not a number field";
            field.source = static_cast<std::size_t>(source - fields.begin());
            // Trường sau * được đặt từ cuối dữ liệu, nên kích thước của nó phải biết trước đó.
            if (afterRest && field.source > rest)
                return where + "\"" + spec + "\" must come before *";
            field.kind = Field::Reference;
        }
        fields.push_back(field);
    }
    return {};
}

UnpackNode::UnpackNode()
    : Node("Unpack", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex}, {"layout", ValueType::Text, InputKind::Text, toBytes(defaultLayout)}},
           unpackOutputs())
{
    keepStored(toBytes(defaultLayout));
    storedChanged();
}

// Port luôn theo layout hợp lệ gần nhất, được giữ trong stored() để lưu cùng project và undo.
void UnpackNode::storedChanged()
{
    std::vector<Field> fields;
    if (!parseLayout(toString(stored()), fields).empty())
        fields.clear();
    for (int i = 0; i < maxFields; ++i) {
        const auto index = static_cast<std::size_t>(i);
        const bool used = index < fields.size();
        showOutput(i, used);
        setOutputLabel(i, used ? fields[index].name : "");
        setOutputType(i, used && fields[index].kind == Field::Integer ? ValueType::Number : ValueType::Bytes);
    }
}

// Đổi port sang layout mới. Dây đi theo tên trường; trường chỉ đổi tên tại chỗ thì giữ dây.
void UnpackNode::applyLayout(const Bytes& layout, const std::vector<Field>& fields)
{
    std::vector<std::string> before;
    for (const OutputPort& output : outputs())
        if (output.visible)
            before.push_back(output.label);
    const auto has = [&](const std::string& name) {
        return std::find(before.begin(), before.end(), name) != before.end();
    };
    std::vector<int> moves(maxFields, -1);
    for (std::size_t i = 0; i < before.size(); ++i) {
        const auto same = std::find_if(fields.begin(), fields.end(), [&](const Field& f) { return f.name == before[i]; });
        if (same != fields.end())
            moves[i] = static_cast<int>(same - fields.begin());
        else if (before.size() == fields.size() && !has(fields[i].name))
            moves[i] = static_cast<int>(i);
    }
    keepStored(layout);
    storedChanged();
    moveOutputs(std::move(moves));
}

std::string UnpackNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& layout = inputValue(1);
    std::vector<Field> fields;
    if (const std::string error = parseLayout(toString(layout), fields); !error.empty())
        return error;
    const auto wait = [&](const char* status) {
        for (int i = 0; i < maxFields; ++i)
            setOutputState(i, OutputState::Waiting);
        setStatus(status);
        return std::string{};
    };
    if (fields.empty())
        return wait("Enter a layout");
    if (layout != stored())
        applyLayout(layout, fields);

    const Bytes& data = inputValue(0);
    if (data.empty() && !connected[0])
        return wait("Enter data");

    const auto rest = static_cast<std::size_t>(
        std::find_if(fields.begin(), fields.end(), [](const Field& f) { return f.kind == Field::Rest; }) - fields.begin());
    std::size_t position = 0;
    std::string error;
    const auto sizeOf = [&](const Field& field) -> std::size_t {
        if (field.kind != Field::Reference)
            return field.size;
        const std::string& name = fields[field.source].name;
        const NumberInput size = parseNumber(out[field.source]);
        // Số lớn hơn int64 thì chắc chắn dài hơn dữ liệu.
        if (size.value && *size.value >= 0 && static_cast<std::size_t>(*size.value) <= data.size())
            return static_cast<std::size_t>(*size.value);
        error = field.name + ": " + name + " is " + toString(out[field.source]) + ", data has " + counted(data.size());
        return 0;
    };
    const auto take = [&](std::size_t i, std::size_t size) {
        if (!error.empty())
            return;
        if (size > data.size() - position) {
            error = fields[i].name + ": needs " + counted(size) + ", only " + std::to_string(data.size() - position) + " left";
            return;
        }
        const auto begin = data.begin() + static_cast<std::ptrdiff_t>(position);
        out[i].assign(begin, begin + static_cast<std::ptrdiff_t>(size));
        position += size;
        if (fields[i].kind == Field::Integer)
            out[i] = toBytes(readNumber(out[i], fields[i].bigEndian, fields[i].isSigned));
    };

    for (std::size_t i = 0; i < rest && error.empty(); ++i)
        take(i, sizeOf(fields[i]));
    if (error.empty() && rest < fields.size()) {
        const std::size_t left = data.size() - position;
        std::size_t tail = 0;
        for (std::size_t i = rest + 1; i < fields.size() && error.empty(); ++i) {
            const std::size_t size = sizeOf(fields[i]);
            if (error.empty() && size > left - tail)
                error = fields[i].name + ": needs " + counted(size) + ", only " + std::to_string(left - tail) + " left";
            else
                tail += size;
        }
        take(rest, left - tail);
        for (std::size_t i = rest + 1; i < fields.size(); ++i)
            take(i, sizeOf(fields[i]));
    }
    if (error.empty() && position < data.size())
        error = counted(data.size() - position) + " left over; add a field with *";
    return error;
}
