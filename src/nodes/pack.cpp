#include "nodes/nodes.h"

#include <algorithm>

#include "nodes/layout.h"

// Ghép các trường thành một dãy byte theo layout, ngược với Unpack.

namespace {

constexpr const char* defaultLayout = "size: u16be\nbody: size";

std::vector<InputPort> packInputs()
{
    std::vector<InputPort> inputs = {{"layout", ValueType::Text, InputKind::Text, toBytes(defaultLayout)}};
    for (int i = 0; i < maxFields; ++i)
        inputs.push_back({"field " + std::to_string(i + 1), ValueType::Bytes, InputKind::Hex, {}, false});
    return inputs;
}

// Trường số cho biết kích thước của trường khác thì tự tính, không cần port.
bool isComputed(const std::vector<LayoutField>& fields, std::size_t i)
{
    return std::any_of(fields.begin(), fields.end(), [i](const LayoutField& f) {
        return f.kind == LayoutField::Reference && f.source == i;
    });
}

}  // namespace

PackNode::PackNode() : Node("Pack", BodyKind::Preview, packInputs(), {{"data", ValueType::Bytes}})
{
    keepStored(toBytes(defaultLayout));
    storedChanged();
}

// Layout vừa đổi thì chỉ cần layout: đổi port trước, rồi evaluator tính lại với dây ở chỗ mới.
bool PackNode::needsInput(int i) const
{
    return i == 0 || inputValue(0) == stored();
}

// Port luôn theo layout hợp lệ gần nhất, được giữ trong stored() để lưu cùng project và undo.
void PackNode::storedChanged()
{
    std::vector<LayoutField> fields;
    if (!parseLayout(toString(stored()), fields).empty())
        fields.clear();
    for (int i = 0; i < maxFields; ++i) {
        const auto index = static_cast<std::size_t>(i);
        const bool used = index < fields.size();
        const bool number = used && fields[index].kind == LayoutField::Integer;
        showInput(i + 1, used && !isComputed(fields, index));
        setInputLabel(i + 1, used ? fields[index].name : "");
        setInputType(i + 1, number ? ValueType::Number : ValueType::Bytes, number ? InputKind::Line : InputKind::Hex);
    }
}

// Dây và giá trị đã nhập đi theo tên trường.
void PackNode::applyLayout(const Bytes& layout, const std::vector<LayoutField>& fields)
{
    std::vector<std::string> before;
    for (int i = 1; i <= maxFields && !inputs()[i].label.empty(); ++i)
        before.push_back(inputs()[i].label);
    const std::vector<InputPort> old = inputs();
    std::vector<int> moves = {0};
    for (const int move : fieldMoves(before, fields))
        moves.push_back(move < 0 ? -1 : move + 1);

    keepStored(layout);
    storedChanged();
    for (int i = 1; i <= maxFields; ++i)
        setLocal(i, {});
    for (std::size_t i = 1; i < moves.size(); ++i)
        if (moves[i] > 0 && inputs()[moves[i]].type == old[i].type)
            setLocal(moves[i], old[i].local);
    moveInputs(std::move(moves));
}

std::string PackNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& layout = inputValue(0);
    std::vector<LayoutField> fields;
    if (std::string error = parseLayout(toString(layout), fields); !error.empty())
        return error;
    const auto wait = [&](const std::string& status) {
        setOutputState(0, OutputState::Waiting);
        setStatus(status);
        return std::string{};
    };
    if (fields.empty())
        return wait("Enter a layout");
    if (layout != stored()) {
        applyLayout(layout, fields);
        return {};
    }

    const auto missing = [&](std::size_t i) { return !connected[i + 1] && inputValue(static_cast<int>(i) + 1).empty(); };
    bool any = false;
    for (std::size_t i = 0; i < fields.size(); ++i)
        any = any || !missing(i);
    if (!any)
        return wait("Enter data");
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const bool needed = fields[i].kind == LayoutField::Integer ? !isComputed(fields, i)
                                                                   : fields[i].kind == LayoutField::Fixed && fields[i].size > 0;
        if (needed && missing(i))
            return wait("Enter " + fields[i].name);
    }

    for (std::size_t i = 0; i < fields.size(); ++i) {
        const LayoutField& field = fields[i];
        const Bytes& value = inputValue(static_cast<int>(i) + 1);
        if (field.kind != LayoutField::Integer) {
            if (field.kind == LayoutField::Fixed && value.size() != field.size)
                return field.name + ": needs " + std::to_string(field.size) + " bytes, have " + std::to_string(value.size());
            out[0].insert(out[0].end(), value.begin(), value.end());
            continue;
        }
        std::string number = toString(value);
        const LayoutField* first = nullptr;
        for (std::size_t k = 0; k < fields.size(); ++k) {
            if (fields[k].kind != LayoutField::Reference || fields[k].source != i)
                continue;
            const std::string size = std::to_string(inputValue(static_cast<int>(k) + 1).size());
            if (first != nullptr && size != number)
                return field.name + " is the size of " + first->name + " (" + number + ") and " + fields[k].name + " ("
                       + size + "): they must be equal";
            first = &fields[k];
            number = size;
        }
        Bytes bytes;
        if (const std::string error = writeNumber(number, field.size, field.bigEndian, field.isSigned, bytes); !error.empty())
            return field.name + ": " + error;
        out[0].insert(out[0].end(), bytes.begin(), bytes.end());
    }
    return {};
}
