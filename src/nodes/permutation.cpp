#include <algorithm>
#include <charconv>

#include "core/state.h"
#include "nodes/cipher_tables.h"

namespace {

enum PermutationChoice { Moves, Reads, Counts, BitZero };

// Các vị trí, tính từ 0.
std::string readTable(const std::string& text, int first, std::size_t count, const char* what, std::vector<int>& table)
{
    constexpr const char* between = " \t\r\n,;[](){}";
    table.clear();
    for (std::size_t begin = text.find_first_not_of(between); begin != std::string::npos;) {
        const std::size_t end = std::min(text.find_first_of(between, begin), text.size());
        int position = 0;
        const auto [stop, error] = std::from_chars(text.data() + begin, text.data() + end, position);
        if (error == std::errc::invalid_argument || stop != text.data() + end)
            return "\"" + toUtf8(toBytes(text.substr(begin, std::min<std::size_t>(end - begin, 20)))) + "\" is not a position";
        if (error != std::errc() || position < first || static_cast<std::size_t>(position - first) >= count)
            return "Position " + text.substr(begin, std::min<std::size_t>(end - begin, 20)) + " is outside " + std::to_string(first) + " to "
                   + std::to_string(static_cast<std::int64_t>(count) - 1 + first);
        table.push_back(position - first);
        begin = text.find_first_not_of(between, end);
    }
    std::vector<int> seen(count);
    for (const int position : table)
        ++seen[static_cast<std::size_t>(position)];
    const auto list = [&](const char* title, const auto& wanted) {
        constexpr int most = 8;
        std::string names;
        int found = 0;
        for (std::size_t i = 0; i < count; ++i)
            if (wanted(seen[i]) && ++found <= most)
                names += (found > 1 ? ", " : "") + std::to_string(static_cast<int>(i) + first);
        return found == 0 ? "" : title + names + (found > most ? " and " + std::to_string(found - most) + " more" : "") + ". ";
    };
    const std::string wrong = list("Used more than once: ", [](int n) { return n > 1; }) + list("Missing: ", [](int n) { return n == 0; });
    if (table.size() != count)
        return "The table has " + std::to_string(table.size()) + " positions, but the state has " + std::to_string(count) + " " + what
               + (table.empty() ? "" : ". " + wrong.substr(0, wrong.size() - 1));
    return wrong.empty() ? "" : wrong.substr(0, wrong.size() - 2);
}

std::string presentTable()
{
    std::string text;
    for (int i = 0; i < 64; ++i)
        text += std::to_string(i == 63 ? 63 : 16 * i % 63) + (i % 16 == 15 ? "\n" : " ");
    return text;
}

}  // namespace

PermutationNode::PermutationNode()
    : TableNode("Permutation", BodyKind::Preview,
                {{"s", ValueType::State, InputKind::Data}, {"table", ValueType::Text, InputKind::Text, toBytes("0 5 10 15 4 9 14 3 8 13 2 7 12 1 6 11")}},
                {{"state", ValueType::State}}, {{"Inverse"}},
                {{"Moves", {"Elements", "Bits"}},
                 {"Table tells", {"Where each one comes from", "Where each one goes"}},
                 {"First position is", {"0", "1"}},
                 {"Bits are counted from", {"First element, highest bit", "Last element, lowest bit"}, 0, false}})
{
}

std::string PermutationNode::label() const
{
    return std::string(toggles()[0].on ? "Inverse " : "") + (choices()[Moves].selected == 1 ? (toggles()[0].on ? "bit permutation" : "Bit Permutation") : (toggles()[0].on ? "permutation" : "Permutation"));
}

void PermutationNode::choiceChanged()
{
    showChoice(BitZero, choices()[Moves].selected == 1);
}

const std::vector<std::string>& PermutationNode::presets() const
{
    static const std::vector<std::string> names = {"AES ShiftRows", "PRESENT bit layer"};
    return names;
}

void PermutationNode::usePreset(int i)
{
    const bool present = i == 1;
    setChoice(Moves, present ? 1 : 0);
    setChoice(Reads, present ? 1 : 0);
    setChoice(Counts, 0);
    setChoice(BitZero, present ? 1 : 0);
    setLocal(table, toBytes(present ? presentTable() : "0 5 10 15 4 9 14 3 8 13 2 7 12 1 6 11"));
}

std::string PermutationNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const std::optional<StateShape> shape = shapeOf(inputValue(0));
    if (!shape) {
        setOutputState(0, OutputState::Waiting);
        setStatus("Connect a State");
        return {};
    }
    const bool bits = choices()[Moves].selected == 1;
    const int count = bits ? shape->size() * shape->bits : shape->size();
    std::vector<int> positions;
    if (std::string error = readTable(toString(inputValue(table)), choices()[Counts].selected, static_cast<std::size_t>(count),
                                      bits ? "bits" : "elements", positions);
        !error.empty())
        return error;

    const Bytes from = stateData(inputValue(0));
    Bytes to = from;
    const bool goes = (choices()[Reads].selected == 1) != toggles()[0].on;
    const auto move = [&](int source, int target) {
        if (!bits) {
            setStateElement(*shape, to, target, stateElement(*shape, from, source));
            return;
        }
        const auto place = [&](int bit) {
            const int k = choices()[BitZero].selected == 1 ? count - 1 - bit : bit;
            return std::pair(k / shape->bits, shape->bits - 1 - k % shape->bits);
        };
        const auto [sourceElement, sourceBit] = place(source);
        const auto [targetElement, targetBit] = place(target);
        const std::uint64_t mask = std::uint64_t{1} << targetBit;
        const std::uint64_t value = stateElement(*shape, to, targetElement);
        const bool set = (stateElement(*shape, from, sourceElement) >> sourceBit & 1) != 0;
        setStateElement(*shape, to, targetElement, set ? value | mask : value & ~mask);
    };
    for (int i = 0; i < count; ++i)
        goes ? move(i, positions[static_cast<std::size_t>(i)]) : move(positions[static_cast<std::size_t>(i)], i);
    out[0] = makeState(*shape, to);
    return {};
}
