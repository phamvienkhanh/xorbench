#include "core/crib.h"

#include <algorithm>
#include <cmath>
#include <string_view>

// Byte >= 0x80 vẫn có thể gặp, vì text UTF-8 của tiếng khác.
const std::array<double, 256>& textModel()
{
    static const std::array<double, 256> model = [] {
        constexpr double letters[] = {8.2, 1.5, 2.8, 4.3, 12.7, 2.2, 2.0, 6.1, 7.0, 0.15, 0.77, 4.0, 2.4,
                                      6.7, 7.5, 1.9, 0.095, 6.0, 6.3, 9.1, 2.8, 0.98, 2.4, 0.15, 2.0, 0.074};
        std::array<double, 256> weight;
        for (int byte = 0; byte < 256; ++byte)
            weight[byte] = byte >= 0x80 ? 0.02 : byte >= 0x20 && byte < 0x7F ? 0.03 : 0.0001;
        for (int i = 0; i < 26; ++i) {
            weight['a' + i] = letters[i] * 0.75;
            weight['A' + i] = letters[i] * 0.04;
        }
        for (char digit = '0'; digit <= '9'; ++digit)
            weight[static_cast<int>(digit)] = 0.15;
        for (const char mark : std::string_view(".,'\"-!?;:()"))
            weight[static_cast<int>(mark)] = 0.3;
        weight[' '] = 17;
        weight['\n'] = 1;
        weight['\r'] = weight['\t'] = 0.1;
        double total = 0;
        for (const double w : weight)
            total += w;
        for (double& w : weight)
            w = std::log(w / total);
        return weight;
    }();
    return model;
}

CribHits dragCrib(const Bytes& xored, const Bytes& guess, std::size_t limit)
{
    CribHits found;
    if (guess.empty())
        return found;
    // Đứng đầu heap là chỗ kém nhất trong những chỗ đang giữ.
    struct Hit {
        double score;
        std::size_t at;
    };
    const auto better = [](const Hit& a, const Hit& b) { return a.score != b.score ? a.score > b.score : a.at < b.at; };
    const std::array<double, 256>& model = textModel();
    std::vector<Hit> hits;
    for (std::size_t at = 0; at + guess.size() <= xored.size(); ++at) {
        double score = 0;
        std::size_t i = 0;
        for (; i < guess.size(); ++i) {
            const auto byte = static_cast<std::uint8_t>(xored[at + i] ^ guess[i]);
            if ((byte < 0x20 && byte != '\n' && byte != '\r' && byte != '\t') || byte >= 0x7F)
                break;
            score += model[byte];
        }
        if (i < guess.size())
            continue;
        ++found.count;
        if (hits.size() == limit && !better({score, at}, hits.front()))
            continue;
        if (hits.size() == limit) {
            std::pop_heap(hits.begin(), hits.end(), better);
            hits.pop_back();
        }
        hits.push_back({score, at});
        std::push_heap(hits.begin(), hits.end(), better);
    }
    std::sort(hits.begin(), hits.end(), better);
    for (const Hit& hit : hits)
        found.at.push_back(hit.at);
    return found;
}

// Mỗi vị trí hai byte: 1 và giá trị, hoặc 0 và 0 nếu chưa biết.
CribNotes readCribNotes(const Bytes& stored)
{
    CribNotes notes(stored.size() / 2);
    for (std::size_t i = 0; i < notes.size(); ++i)
        if (stored[i * 2] != 0)
            notes[i] = stored[i * 2 + 1];
    while (!notes.empty() && !notes.back())
        notes.pop_back();
    return notes;
}

Bytes writeCribNotes(const CribNotes& notes)
{
    std::size_t size = notes.size();
    while (size > 0 && !notes[size - 1])
        --size;
    Bytes stored;
    for (std::size_t i = 0; i < size; ++i) {
        stored.push_back(notes[i] ? 1 : 0);
        stored.push_back(notes[i].value_or(0));
    }
    return stored;
}

std::optional<std::uint8_t> cribByte(const Bytes& xored, const CribNotes& notes, std::size_t at, bool second)
{
    if (at >= notes.size() || !notes[at])
        return std::nullopt;
    return second ? static_cast<std::uint8_t>(*notes[at] ^ xored[at]) : *notes[at];
}

void setCribByte(const Bytes& xored, CribNotes& notes, std::size_t at, bool second, std::optional<std::uint8_t> byte)
{
    if (at >= notes.size())
        notes.resize(at + 1);
    notes[at] = byte && second ? static_cast<std::uint8_t>(*byte ^ xored[at]) : byte;
}
