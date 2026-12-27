#include "nodes/nodes.h"

#include "core/parse.h"

namespace {

enum PatchKind { Overwrite, Insert, Remove };

}  // namespace

PatchNode::PatchNode()
    : Node("Patch", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex},
            {"offset", ValueType::Number, InputKind::Line, toBytes("0")},
            {"new bytes", ValueType::Bytes, InputKind::Hex},
            {"length", ValueType::Number, InputKind::Line, toBytes("1"), false}},
           {{"result", ValueType::Bytes}}, {}, {{"Change", {"Overwrite", "Insert", "Remove"}}})
{
}

void PatchNode::choiceChanged()
{
    showInput(2, choices()[0].selected != Remove);
    showInput(3, choices()[0].selected == Remove);
}

std::string PatchNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const int kind = choices()[0].selected;
    const Bytes& data = inputValue(0);
    // Chèn vào dữ liệu rỗng thì được, còn ghi đè và xóa thì không có gì để sửa.
    if (data.empty() && !(kind == Insert && connected[0])) {
        setStatus(connected[0] ? "No data" : "Enter data");
        return {};
    }
    const NumberInput offset = parseNumber(inputValue(1));
    if (!offset.value)
        return "offset must be a whole number";
    const auto size = static_cast<std::int64_t>(data.size());
    const std::int64_t begin = *offset.value < 0 ? *offset.value + size : *offset.value;  // số âm đếm từ cuối
    if (begin < 0 || begin > size)
        return "Offset " + std::to_string(*offset.value) + " is outside the data (" + byteCount(data.size()) + ")";

    std::int64_t removed = 0;
    if (kind == Remove) {
        const NumberInput length = parseNumber(inputValue(3));
        if (!length.value || *length.value < 0)
            return "length must be 0 or more";
        removed = *length.value;
    } else if (kind == Overwrite) {
        removed = static_cast<std::int64_t>(inputValue(2).size());
    }
    if (removed > size - begin)
        return "Cannot change " + byteCount(static_cast<std::size_t>(removed)) + " from offset " + std::to_string(begin)
               + ", the data ends at " + std::to_string(size);

    static const Bytes none;
    const Bytes& added = kind == Remove ? none : inputValue(2);
    out[0].reserve(data.size() - static_cast<std::size_t>(removed) + added.size());
    out[0].assign(data.begin(), data.begin() + begin);
    out[0].insert(out[0].end(), added.begin(), added.end());
    out[0].insert(out[0].end(), data.begin() + begin + removed, data.end());
    if (kind != Remove && added.empty())
        setStatus("Enter the new bytes");
    else
        setStatus((kind == Overwrite ? "Overwrote " : kind == Insert ? "Inserted " : "Removed ")
                  + byteCount(kind == Remove ? static_cast<std::size_t>(removed) : added.size()) + " at " + std::to_string(begin));
    return {};
}
