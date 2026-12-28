#include "core/sbox.h"

#include <algorithm>
#include <bit>
#include <cstdlib>

#include "core/inspect.h"

namespace {

std::string hexByte(std::size_t value)
{
    return "0x" + hexText({static_cast<std::uint8_t>(value)});
}

}  // namespace

std::string readSbox(const Bytes& data, Sbox& table)
{
    table = data;
    if (data.size() == 8 && std::any_of(data.begin(), data.end(), [](std::uint8_t value) { return value > 7; })) {
        table.clear();
        for (const std::uint8_t byte : data) {
            table.push_back(byte >> 4);
            table.push_back(byte & 15);
        }
    }
    const std::size_t size = table.size();
    if (size < 8 || size > 256 || !std::has_single_bit(size))
        return "An S-box has 8, 16, 32, 64, 128 or 256 entries, got " + std::to_string(size);
    for (std::size_t i = 0; i < size; ++i)
        if (table[i] >= size)
            return "Entry " + hexByte(i) + " is " + hexByte(table[i]) + ", but with " + std::to_string(size) + " entries the largest value is "
                   + hexByte(size - 1);
    return {};
}

int sboxBits(const Sbox& table)
{
    return std::countr_zero(table.size());
}

std::string invertSbox(const Sbox& table, Sbox& inverse)
{
    std::vector<int> from(table.size(), -1);
    for (std::size_t i = 0; i < table.size(); ++i) {
        int& place = from[table[i]];
        if (place >= 0)
            return "This S-box has no inverse: entries " + hexByte(static_cast<std::size_t>(place)) + " and " + hexByte(i) + " are both " + hexByte(table[i]);
        place = static_cast<int>(i);
    }
    inverse.assign(from.begin(), from.end());
    return {};
}

SboxFacts studySbox(const Sbox& table)
{
    SboxFacts facts;
    const std::size_t size = table.size();
    Sbox inverse;
    facts.invertible = invertSbox(table, inverse).empty();

    std::vector<int> counts(size);
    for (std::size_t change = 1; change < size; ++change) {
        std::fill(counts.begin(), counts.end(), 0);
        for (std::size_t x = 0; x < size; ++x)
            facts.uniformity = std::max(facts.uniformity, ++counts[table[x] ^ table[x ^ change]]);
    }

    // Biến đổi Walsh của từng tổ hợp bit ra.
    int strongest = 0;
    std::vector<int> walsh(size);
    for (std::size_t mask = 1; mask < size; ++mask) {
        for (std::size_t x = 0; x < size; ++x)
            walsh[x] = std::popcount(table[x] & mask) % 2 == 0 ? 1 : -1;
        for (std::size_t step = 1; step < size; step *= 2)
            for (std::size_t x = 0; x < size; ++x)
                if ((x & step) == 0) {
                    const int a = walsh[x];
                    const int b = walsh[x | step];
                    walsh[x] = a + b;
                    walsh[x | step] = a - b;
                }
        for (const int value : walsh)
            strongest = std::max(strongest, std::abs(value));
    }
    facts.nonlinearity = (static_cast<int>(size) - strongest) / 2;

    // Dạng đại số của mọi bit ra cùng lúc: hệ số của tích các bit trong x.
    Sbox terms = table;
    for (std::size_t step = 1; step < size; step *= 2)
        for (std::size_t x = 0; x < size; ++x)
            if ((x & step) != 0)
                terms[x] ^= terms[x ^ step];
    for (std::size_t x = 0; x < size; ++x)
        if (terms[x] != 0)
            facts.degree = std::max(facts.degree, std::popcount(x));
    return facts;
}

Bytes aesSbox()
{
    // Đi qua mọi phần tử khác 0 của trường: p nhân 3 mỗi bước, q chia 3 nên luôn là nghịch đảo của p.
    Bytes table(256);
    std::uint8_t p = 1;
    std::uint8_t q = 1;
    do {
        p = static_cast<std::uint8_t>(p ^ p << 1 ^ ((p & 0x80) != 0 ? 0x1B : 0));
        q = static_cast<std::uint8_t>(q ^ q << 1);
        q = static_cast<std::uint8_t>(q ^ q << 2);
        q = static_cast<std::uint8_t>(q ^ q << 4);
        if ((q & 0x80) != 0)
            q ^= 0x09;
        table[p] = static_cast<std::uint8_t>(q ^ std::rotl(q, 1) ^ std::rotl(q, 2) ^ std::rotl(q, 3) ^ std::rotl(q, 4) ^ 0x63);
    } while (p != 1);
    table[0] = 0x63;
    return table;
}
