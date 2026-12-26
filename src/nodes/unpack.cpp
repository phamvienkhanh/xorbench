#include "nodes/nodes.h"

#include <algorithm>

#include "core/parse.h"
#include "nodes/layout.h"

// Tách data thành các trường theo một layout dạng text, mỗi dòng "tên: kích thước".

namespace {

constexpr const char* defaultLayout = "first: 16\nrest: *";

std::vector<OutputPort> unpackOutputs()
{
    std::vector<OutputPort> outputs;
    for (int i = 0; i < maxFields; ++i)
        outputs.push_back({"field " + std::to_string(i + 1), ValueType::Bytes, false});
    return outputs;
}

std::string counted(std::size_t bytes)
{
    return std::to_string(bytes) + (bytes == 1 ? " byte" : " bytes");
}

}  // namespace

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
    std::vector<LayoutField> fields;
    if (!parseLayout(toString(stored()), fields).empty())
        fields.clear();
    for (int i = 0; i < maxFields; ++i) {
        const auto index = static_cast<std::size_t>(i);
        const bool used = index < fields.size();
        showOutput(i, used);
        setOutputLabel(i, used ? fields[index].name : "");
        setOutputType(i, used && fields[index].kind == LayoutField::Integer ? ValueType::Number : ValueType::Bytes);
    }
}

// Đổi port sang layout mới. Dây đi theo tên trường; trường chỉ đổi tên tại chỗ thì giữ dây.
void UnpackNode::applyLayout(const Bytes& layout, const std::vector<LayoutField>& fields)
{
    std::vector<std::string> before;
    for (const OutputPort& output : outputs())
        if (output.visible)
            before.push_back(output.label);
    std::vector<int> moves = fieldMoves(before, fields);
    keepStored(layout);
    storedChanged();
    moveOutputs(std::move(moves));
}

std::string UnpackNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& layout = inputValue(1);
    std::vector<LayoutField> fields;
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
        std::find_if(fields.begin(), fields.end(), [](const LayoutField& f) { return f.kind == LayoutField::Rest; }) - fields.begin());
    std::size_t position = 0;
    std::string error;
    const auto sizeOf = [&](const LayoutField& field) -> std::size_t {
        if (field.kind != LayoutField::Reference)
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
        if (fields[i].kind == LayoutField::Integer)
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
