#include "core/round.h"

namespace {

constexpr const char* repeatOff = "Turn on Repeat in its group";

}  // namespace

void RoundNode::give(std::optional<Bytes> value)
{
    given_ = std::move(value);
    recompute();
}

void RoundNode::setOwner(int group)
{
    if (group == owner_)
        return;
    owner_ = group;
    given_.reset();  // giá trị cũ là của nhóm cũ
    recompute();
}

PreviousRoundNode::PreviousRoundNode()
    : RoundNode("Previous Round", BodyKind::Preview,
                {{"start", ValueType::Bytes, InputKind::Hex},
                 {.name = "next", .type = ValueType::Bytes, .kind = InputKind::Data, .nextRound = true}},
                {{"value", ValueType::Bytes}}, {}, {{"Type", {"Bytes", "Text", "Number", "State"}}})
{
}

void PreviousRoundNode::choiceChanged()
{
    constexpr ValueType types[] = {ValueType::Bytes, ValueType::Text, ValueType::Number, ValueType::State};
    constexpr InputKind kinds[] = {InputKind::Hex, InputKind::Text, InputKind::Line, InputKind::Data};
    const int selected = choices()[0].selected;
    if (isStrict(types[selected]) && outputs()[0].type != types[selected])
        setLocal(0, {});  // byte đã nhập không đọc được như một số hay một state
    setInputType(0, types[selected], kinds[selected]);
    setInputType(next, types[selected], InputKind::Data);
    setOutputType(0, types[selected]);
}

std::string PreviousRoundNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    out[0] = given_ ? *given_ : inputValue(0);
    if (out[0].empty() && outputs()[0].type == ValueType::Number)
        out[0] = toBytes("0");
    if (outputs()[0].type == ValueType::State && out[0].empty()) {
        setOutputState(0, OutputState::Waiting);  // không biết hình dạng nên không có giá trị mặc định
        setStatus("Connect start");
    } else if (!connected[next])
        setStatus("Connect next");
    else if (owner_ == 0)
        setStatus(repeatOff);
    return {};
}

RoundNumberNode::RoundNumberNode() : RoundNode("Round Number", BodyKind::Preview, {}, {{"round", ValueType::Number}}) {}

std::string RoundNumberNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    out[0] = given_ ? *given_ : toBytes("0");
    if (owner_ == 0)
        setStatus(repeatOff);
    return {};
}
