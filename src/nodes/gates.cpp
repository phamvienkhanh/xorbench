#include "nodes/nodes.h"

#include <algorithm>

#include "core/state.h"
#include "nodes/wide.h"

// Cổng logic: tính trên từng bit của bytes, text và number, hoặc trên một giá trị bool.

namespace {

constexpr ValueType types[] = {ValueType::Bytes, ValueType::Text, ValueType::Bool, ValueType::Number, ValueType::State};
constexpr InputKind kinds[] = {InputKind::Hex, InputKind::Text, InputKind::Data, InputKind::Line, InputKind::Hex};
constexpr const char* names[] = {"AND", "OR", "XOR", "NOT"};

template <class T>
T combine(Gate gate, T a, T b)
{
    return static_cast<T>(gate == Gate::And ? a & b : gate == Gate::Or ? a | b : a ^ b);
}

std::vector<InputPort> gateInputs(Gate gate)
{
    std::vector<InputPort> inputs{{"a", ValueType::Bytes, InputKind::Hex}};
    if (gate != Gate::Not)
        inputs.push_back({"b", ValueType::Bytes, InputKind::Hex});
    return inputs;
}

std::vector<Toggle> gateToggles(Gate gate)
{
    std::vector<Toggle> toggles;
    if (gate != Gate::Not)
        toggles.push_back({"Allow different lengths"});
    return toggles;
}

std::vector<Choice> gateChoices(Gate gate)
{
    std::vector<Choice> choices{{"Type", {"Bytes", "Text", "Bool", "Number", "State"}}};
    if (gate == Gate::Not)
        choices.push_back(bitsChoice(false));
    return choices;
}

}  // namespace

Choice bitsChoice(bool visible)
{
    return {"Bits", {"8 bits", "16 bits", "32 bits", "64 bits"}, 2, visible};
}

int bitsOf(const Choice& choice)
{
    return 8 << choice.selected;
}

std::string outsideBits(const std::string& name, int bits)
{
    return name + " must be 0 to " + wideText((Wide{1} << bits) - 1) + " for " + std::to_string(bits) + " bits";
}

GateNode::GateNode(Gate gate)
    : Node(names[static_cast<int>(gate)], BodyKind::Preview, gateInputs(gate), {{"result", ValueType::Bytes}},
           gateToggles(gate), gateChoices(gate)),
      gate_(gate)
{
}

void GateNode::adoptType(ValueType type, bool fixed)
{
    const auto index = static_cast<int>(std::find(std::begin(types), std::end(types), type) - std::begin(types));
    if (choices()[0].selected != index)
        setChoice(0, index);
    showChoice(0, !fixed);
}

void GateNode::choiceChanged()
{
    const int selected = choices()[0].selected;
    const ValueType type = types[selected];
    const bool keep = sameFamily(type, outputs()[0].type);
    for (int i = 0; i < static_cast<int>(inputs().size()); ++i) {
        // Với state, input nào nhận state là do dây quyết định, xem Graph::updateAdaptedTypes().
        setInputType(i, type == ValueType::State ? ValueType::Bytes : type, kinds[selected]);
        if (!keep)
            setLocal(i, {});  // byte đã nhập không đọc được như một số, và ngược lại
    }
    setOutputType(0, type);
    if (gate_ == Gate::Not)
        showChoice(1, type == ValueType::Number);
    else
        showToggle(0, !isStrict(type));
}

std::string GateNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const bool two = gate_ != Gate::Not;
    if (outputs()[0].type == ValueType::Bool)
        return computeBool(connected, out[0]);
    if (outputs()[0].type == ValueType::Number)
        return computeNumber(out[0]);
    if (outputs()[0].type == ValueType::State)
        return computeState(out[0]);

    const Bytes& a = inputValue(0);
    if (!two) {
        out[0] = a;
        for (std::uint8_t& byte : out[0])
            byte = static_cast<std::uint8_t>(~byte);
        return {};
    }
    const Bytes& b = inputValue(1);
    if (a.size() != b.size() && !toggles()[0].on)
        return "Lengths differ: a = " + byteCount(a.size()) + ", b = " + byteCount(b.size());
    out[0].resize(std::min(a.size(), b.size()));
    for (std::size_t i = 0; i < out[0].size(); ++i)
        out[0][i] = combine(gate_, a[i], b[i]);
    return {};
}

std::string GateNode::computeBool(const std::vector<bool>& connected, Bytes& result)
{
    const bool two = gate_ != Gate::Not;
    const Bytes yes = boolBytes(true);
    if (!connected[0] || (two && !connected[1])) {
        setStatus(two ? "Connect a and b" : "Connect a");
        return {};
    }
    if (inputValue(0).empty() || (two && inputValue(1).empty())) {
        setStatus("Input has no result yet");
        return {};
    }
    const bool a = inputValue(0) == yes;
    result = boolBytes(two ? combine(gate_, a, inputValue(1) == yes) : !a);
    return {};
}

// Input không phải state thì là bytes dài bằng state.
std::string GateNode::computeState(Bytes& result)
{
    const int count = static_cast<int>(inputs().size());
    std::optional<StateShape> shape;
    std::vector<Bytes> data;
    for (int i = 0; i < count; ++i) {
        const bool state = inputs()[i].type == ValueType::State;
        data.push_back(state ? stateData(inputValue(i)) : inputValue(i));
        if (!state)
            continue;
        const std::optional<StateShape> own = shapeOf(inputValue(i));
        if (!own) {
            setStatus("Input has no result yet");
            setOutputState(0, OutputState::Waiting);
            return {};
        }
        if (shape && *shape != *own)
            return "Shapes differ: a = " + shape->text() + ", b = " + own->text()
                   + (shape->text() == own->text() ? " in another order" : "");
        shape = own;
    }
    if (!shape) {
        setStatus(count > 1 ? "Connect a state to a or b" : "Connect a state");
        setOutputState(0, OutputState::Waiting);
        return {};
    }
    if (count > 1 && data[0].size() != data[1].size())
        return "Lengths differ: a = " + byteCount(data[0].size()) + ", b = " + byteCount(data[1].size());
    for (std::size_t i = 0; i < data[0].size(); ++i)
        data[0][i] = count > 1 ? combine(gate_, data[0][i], data[1][i]) : static_cast<std::uint8_t>(~data[0][i]);
    result = makeState(*shape, data[0]);
    return {};
}

std::string GateNode::computeNumber(Bytes& result)
{
    const bool two = gate_ != Gate::Not;
    const WideInput a = parseWide(inputValue(0));
    const WideInput b = two ? parseWide(inputValue(1)) : WideInput{false, 0};
    if (a.empty || b.empty) {
        setStatus(two ? "Enter a and b" : "Enter a");
        return {};
    }
    if (!a.value || !b.value)
        return std::string(a.value ? "b" : "a") + " must be a whole number that fits in 64 bits";
    if (!two) {
        const int bits = bitsOf(choices()[1]);
        const Wide mask = (Wide{1} << bits) - 1;
        if (*a.value < 0 || *a.value > mask)
            return outsideBits("a", bits);
        result = toBytes(wideText(*a.value ^ mask));
        return {};
    }
    const Wide value = combine(gate_, *a.value, *b.value);
    if (!fitsNumber(value))
        return "The result does not fit in 64 bits";
    result = toBytes(wideText(value));
    return {};
}
