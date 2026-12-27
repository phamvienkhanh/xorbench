#include "core/state.h"

#include <algorithm>
#include <iterator>

namespace {

constexpr std::uint8_t magic[] = {'S', 't', 0xA7};
constexpr std::size_t headerSize = 9;  // magic, cờ, số bit, hàng, cột

// Phần tử nằm ở byte nào; với phần tử dưới 1 byte thì shift là vị trí của nó trong byte đó.
struct Place {
    std::size_t byte;
    int shift;
};

Place placeOf(const StateShape& shape, int element)
{
    if (shape.bits >= 8)
        return {static_cast<std::size_t>(element) * static_cast<std::size_t>(shape.bits / 8), 0};
    const int perByte = 8 / shape.bits;
    const int slot = element % perByte;
    return {static_cast<std::size_t>(element / perByte), (shape.little ? slot : perByte - 1 - slot) * shape.bits};
}

}  // namespace

std::string StateShape::text() const
{
    return std::to_string(rows) + (matrix ? "x" + std::to_string(cols) : "") + ", " + std::to_string(bits) + " bit";
}

std::string shapeError(const StateShape& shape)
{
    const auto outside = [](int n, int most) { return n < 1 || n > most; };
    if (shape.matrix && (outside(shape.rows, maxStateSide) || outside(shape.cols, maxStateSide)))
        return "Rows and columns must be 1 to " + std::to_string(maxStateSide);
    if (!shape.matrix && outside(shape.rows, maxStateElements))
        return "Length must be 1 to " + std::to_string(maxStateElements);
    if (shape.size() > maxStateElements)
        return "A state has at most " + std::to_string(maxStateElements) + " elements";
    if (shape.size() * shape.bits % 8 != 0)
        return std::to_string(shape.size()) + " elements of " + std::to_string(shape.bits) + " bit do not fill whole bytes";
    return {};
}

Bytes makeState(const StateShape& shape, const Bytes& data)
{
    Bytes value(std::begin(magic), std::end(magic));
    value.push_back(static_cast<std::uint8_t>((shape.matrix ? 1 : 0) | (shape.little ? 2 : 0) | (shape.byColumns ? 4 : 0)));
    value.push_back(static_cast<std::uint8_t>(shape.bits));
    for (const int side : {shape.rows, shape.cols}) {
        value.push_back(static_cast<std::uint8_t>(side >> 8));
        value.push_back(static_cast<std::uint8_t>(side & 0xFF));
    }
    value.insert(value.end(), data.begin(), data.end());
    return value;
}

std::optional<StateShape> shapeOf(const Bytes& value)
{
    if (value.size() < headerSize || !std::equal(std::begin(magic), std::end(magic), value.begin()) || value[3] > 7)
        return std::nullopt;
    const StateShape shape{(value[3] & 1) != 0, value[5] << 8 | value[6], value[7] << 8 | value[8], value[4],
                           (value[3] & 2) != 0, (value[3] & 4) != 0};
    const bool knownBits = shape.bits == 1 || shape.bits == 4 || shape.bits == 8 || shape.bits == 16 || shape.bits == 32 || shape.bits == 64;
    if (!knownBits || (!shape.matrix && (shape.cols != 1 || shape.byColumns)) || !shapeError(shape).empty()
        || value.size() != headerSize + shape.bytes())
        return std::nullopt;
    return shape;
}

Bytes stateData(const Bytes& value)
{
    return shapeOf(value) ? Bytes(value.begin() + static_cast<std::ptrdiff_t>(headerSize), value.end()) : Bytes{};
}

std::uint64_t stateElement(const StateShape& shape, const Bytes& data, int element)
{
    const Place place = placeOf(shape, element);
    if (shape.bits < 8)
        return static_cast<std::uint64_t>(data[place.byte] >> place.shift) & ((1U << shape.bits) - 1);
    std::uint64_t value = 0;
    const int count = shape.bits / 8;
    for (int i = 0; i < count; ++i)
        value = value << 8 | data[place.byte + static_cast<std::size_t>(shape.little ? count - 1 - i : i)];
    return value;
}

void setStateElement(const StateShape& shape, Bytes& data, int element, std::uint64_t value)
{
    const Place place = placeOf(shape, element);
    if (shape.bits < 8) {
        const unsigned mask = ((1U << shape.bits) - 1) << place.shift;
        const unsigned moved = static_cast<unsigned>(value << place.shift) & mask;
        data[place.byte] = static_cast<std::uint8_t>((data[place.byte] & ~mask) | moved);
        return;
    }
    const int count = shape.bits / 8;
    for (int i = 0; i < count; ++i, value >>= 8)
        data[place.byte + static_cast<std::size_t>(shape.little ? i : count - 1 - i)] = static_cast<std::uint8_t>(value);
}

std::string elementText(const StateShape& shape, const Bytes& data, int element)
{
    constexpr char digits[] = "0123456789ABCDEF";
    std::uint64_t value = stateElement(shape, data, element);
    std::string text(static_cast<std::size_t>(shape.digits()), '0');
    for (auto it = text.rbegin(); it != text.rend(); ++it, value >>= 4)
        *it = digits[value & 15];
    return text;
}
