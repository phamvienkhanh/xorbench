#include "core/inspect.h"
#include "core/state.h"
#include "nodes/cipher_tables.h"

namespace {

const std::vector<std::pair<std::string, Bytes>>& tables()
{
    static const std::vector<std::pair<std::string, Bytes>> all = {
        {"AES", aesSbox()},
        {"PRESENT", {0xC, 5, 6, 0xB, 9, 0, 0xA, 0xD, 3, 0xE, 0xF, 8, 4, 7, 1, 2}},
        {"Ascon", {0x04, 0x0B, 0x1F, 0x14, 0x1A, 0x15, 0x09, 0x02, 0x1B, 0x05, 0x08, 0x12, 0x1D, 0x03, 0x06, 0x1C,
                   0x1E, 0x13, 0x07, 0x0E, 0x00, 0x0D, 0x11, 0x18, 0x10, 0x0C, 0x01, 0x19, 0x16, 0x0A, 0x0F, 0x17}},
        {"Heys tutorial", {0xE, 4, 0xD, 1, 2, 0xF, 0xB, 8, 3, 0xA, 6, 0xC, 5, 9, 0, 7}},
    };
    return all;
}

}  // namespace

SboxNode::SboxNode()
    : TableNode("S-box", BodyKind::Preview, {{"s", ValueType::State, InputKind::Data}, {"table", ValueType::Bytes, InputKind::Hex, aesSbox()}},
                {{"state", ValueType::State}}, {{"Inverse"}})
{
}

std::string SboxNode::label() const
{
    return toggles()[0].on ? "Inverse S-box" : "S-box";
}

const std::vector<std::string>& SboxNode::presets() const
{
    static const std::vector<std::string> names = [] {
        std::vector<std::string> list;
        for (const auto& [name, bytes] : tables())
            list.push_back(name);
        return list;
    }();
    return names;
}

void SboxNode::usePreset(int i)
{
    setLocal(table, tables()[static_cast<std::size_t>(i)].second);
}

std::string SboxNode::used(Sbox& box) const
{
    std::string error = readSbox(inputValue(table), box);
    if (error.empty() && toggles()[0].on)
        error = invertSbox(Sbox(box), box);
    return error;
}

std::vector<TableNode::Fact> SboxNode::facts() const
{
    Sbox box;
    if (!used(box).empty())
        return {};
    const SboxFacts facts = studySbox(box);
    const int bits = sboxBits(box);
    const std::string size = std::to_string(bits) + " bits";
    return {
        {"Size", size, "Each lookup replaces " + size + " with " + size},
        {"Invertible", facts.invertible ? "yes" : "no", "Every value appears exactly once, so decryption can undo it"},
        {"Differential uniformity", std::to_string(facts.uniformity),
         "How many inputs, out of " + std::to_string(box.size()) + ", turn one input difference into the same output difference. Lower resists differential attacks better; 2 is the lowest possible"},
        {"Nonlinearity", std::to_string(facts.nonlinearity),
         "How many outputs must change before some output bits become a linear function. Higher resists linear attacks better; 0 means part of it is linear"},
        {"Algebraic degree", std::to_string(facts.degree),
         "Degree of the output bits as polynomials of the input bits. At most " + std::to_string(facts.invertible ? bits - 1 : bits) + " here"},
        {"Largest linear bias", std::to_string(facts.linearity) + "/" + std::to_string(box.size()),
         "The strongest linear approximation: how far from half of the inputs it holds for. Lower resists linear attacks better"},
        {"Differential branch number", std::to_string(facts.differentialBranch),
         "The fewest bits that differ in the input and output together, for a difference that can happen. 3 or more means a one-bit input difference never gives a one-bit output difference"},
        {"Linear branch number", std::to_string(facts.linearBranch),
         "The same for an input mask and an output mask that are correlated"},
        {"Fixed points", std::to_string(facts.fixedPoints), "Inputs that the S-box leaves unchanged"},
    };
}

std::string SboxNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    Sbox box;
    if (std::string error = used(box); !error.empty())
        return error;
    const int bits = sboxBits(box);
    const std::optional<StateShape> shape = shapeOf(inputValue(0));
    if (!shape) {
        setOutputState(0, OutputState::Waiting);
        setStatus("Connect a State");
        return {};
    }
    Bytes data = stateData(inputValue(0));
    if (shape->bits == 1) {
        if (shape->size() % bits != 0)
            return std::to_string(shape->size()) + " elements of 1 bit cannot be cut into groups of " + std::to_string(bits);
        for (int first = 0; first < shape->size(); first += bits) {
            // Phần tử đứng trước là bit cao, trừ khi state là little endian.
            const auto place = [&](int bit) { return first + (shape->little ? bit : bits - 1 - bit); };
            unsigned value = 0;
            for (int bit = 0; bit < bits; ++bit)
                value |= static_cast<unsigned>(stateElement(*shape, data, place(bit))) << bit;
            for (int bit = 0; bit < bits; ++bit)
                setStateElement(*shape, data, place(bit), box[value] >> bit & 1U);
        }
    } else if (shape->bits % bits == 0) {
        for (int i = 0; i < shape->size(); ++i) {
            const std::uint64_t value = stateElement(*shape, data, i);
            std::uint64_t changed = 0;
            for (int bit = 0; bit < shape->bits; bit += bits)
                changed |= static_cast<std::uint64_t>(box[value >> bit & (box.size() - 1)]) << bit;
            setStateElement(*shape, data, i, changed);
        }
    } else {
        return "A " + std::to_string(bits) + "-bit S-box does not fit elements of " + std::to_string(shape->bits) + " bits. Use elements of 1 bit"
               + (bits == 4 || bits == 8 ? ", " + std::to_string(bits) + " bits or a multiple" : "");
    }
    out[0] = makeState(*shape, data);
    return {};
}
