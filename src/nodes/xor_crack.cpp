#include "nodes/nodes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "core/crib.h"
#include "core/parse.h"

namespace {

constexpr std::size_t maxKey = 256;
constexpr std::size_t maxSample = 64 * 1024;  // chừng này byte đầu là đủ để đoán khóa
constexpr std::size_t maxCandidates = 5;

struct Candidate {
    Bytes key;
    double score;
};

// Điểm của 256 giá trị cho byte khóa thứ `column`, khi khóa dài `length`.
std::array<double, 256> scoreColumn(const Bytes& data, std::size_t column, std::size_t length)
{
    const std::array<double, 256>& model = textModel();
    std::array<int, 256> counts{};
    for (std::size_t i = column; i < data.size(); i += length)
        ++counts[data[i]];
    std::array<double, 256> scores{};
    for (int byte = 0; byte < 256; ++byte) {
        if (counts[byte] == 0)
            continue;
        for (int key = 0; key < 256; ++key)
            scores[key] += counts[byte] * model[byte ^ key];
    }
    return scores;
}

// Khóa "abab" cũng là khóa "ab".
void shorten(Bytes& key)
{
    for (std::size_t length = 1; length < key.size(); ++length)
        if (key.size() % length == 0 && std::equal(key.begin() + static_cast<std::ptrdiff_t>(length), key.end(), key.begin())) {
            key.resize(length);
            return;
        }
}

Bytes applyKey(const Bytes& data, const Bytes& key)
{
    Bytes out(data);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] ^= key[i % key.size()];
    return out;
}

// Phần trăm byte đọc được như text.
int readable(const Bytes& text)
{
    const bool utf8 = toUtf8(text) == toString(text);
    const auto good = std::count_if(text.begin(), text.end(), [&](std::uint8_t byte) {
        return byte >= 0x80 ? utf8 : (byte >= 0x20 && byte != 0x7F) || byte == '\n' || byte == '\r' || byte == '\t';
    });
    return static_cast<int>(static_cast<std::size_t>(good) * 100 / text.size());
}

std::string toHex(const Bytes& bytes)
{
    std::string hex;
    for (const std::uint8_t byte : bytes) {
        hex += "0123456789abcdef"[byte >> 4];
        hex += "0123456789abcdef"[byte & 15];
    }
    return hex;
}

// Đoạn đầu của data trên một dòng.
std::string excerpt(const Bytes& data, std::size_t length)
{
    std::size_t end = std::min(data.size(), length);
    while (end > 0 && end < data.size() && (data[end] & 0xC0) == 0x80)  // không cắt đôi một ký tự
        --end;
    Bytes part(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(end));
    for (std::uint8_t& byte : part)
        if (byte < 0x20 || byte == 0x7F)
            byte = '.';
    return toUtf8(part) + (end < data.size() ? "..." : "");
}

}  // namespace

struct XorCrackNode::Job {
    Bytes data;
    std::size_t longest;  // 0 = chỉ khóa một byte, xếp hạng cả 256 giá trị

    bool operator==(const Job&) const = default;

    // Các khóa tốt nhất, mỗi khóa đứng sau một byte ghi độ dài trừ 1.
    JobResult run(const std::stop_token& stop) const
    {
        std::vector<Candidate> found;
        if (longest == 0) {
            const std::array<double, 256> scores = scoreColumn(data, 0, 1);
            for (int key = 0; key < 256; ++key)
                found.push_back({{static_cast<std::uint8_t>(key)}, scores[key]});
        }
        for (std::size_t length = 1; length <= std::min(longest, data.size()); ++length) {
            Candidate best{Bytes(length), 0};
            for (std::size_t column = 0; column < length; ++column) {
                if (stop.stop_requested())
                    return {};
                const std::array<double, 256> scores = scoreColumn(data, column, length);
                const auto top = std::max_element(scores.begin(), scores.end());
                best.key[column] = static_cast<std::uint8_t>(top - scores.begin());
                best.score += *top;
            }
            shorten(best.key);
            // Khóa dài luôn khớp hơn khóa ngắn, nên mỗi byte khóa phải bù lại lượng thông tin của chính nó.
            best.score -= static_cast<double>(best.key.size()) * std::log(256.0);
            if (std::none_of(found.begin(), found.end(), [&](const Candidate& c) { return c.key == best.key; }))
                found.push_back(std::move(best));
        }
        std::stable_sort(found.begin(), found.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
        found.resize(std::min(found.size(), maxCandidates));
        JobResult result;
        for (const Candidate& candidate : found) {
            result.value.push_back(static_cast<std::uint8_t>(candidate.key.size() - 1));
            result.value.insert(result.value.end(), candidate.key.begin(), candidate.key.end());
        }
        return result;
    }
};

XorCrackNode::XorCrackNode()
    : Node("XOR Crack", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex},
            {"max key length", ValueType::Number, InputKind::Line, toBytes("32")}},
           {{"result", ValueType::Text}, {"key", ValueType::Bytes}, {"candidates", ValueType::Text}}, {},
           {{"Key", {"Repeating", "Single byte"}}, {"Use candidate", {"1", "2", "3", "4", "5"}}})
{
}

XorCrackNode::~XorCrackNode() = default;

void XorCrackNode::choiceChanged()
{
    showInput(1, choices()[0].selected == 0);
}

std::string XorCrackNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    if (data.empty()) {
        setStatus(connected[0] ? "No data" : "Enter data");
        return {};
    }
    Job job{Bytes(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(std::min(data.size(), maxSample))), 0};
    if (choices()[0].selected == 0) {
        const NumberInput longest = parseNumber(inputValue(1));
        if (!longest.value || *longest.value < 1 || *longest.value > static_cast<std::int64_t>(maxKey))
            return "max key length must be 1 to " + std::to_string(maxKey);
        job.longest = static_cast<std::size_t>(*longest.value);
    }

    if (!done_ || *done_ != job) {
        if (!busy()) {
            running_ = std::make_unique<Job>(job);
            startJob([job](const std::stop_token& stop) { return job.run(stop); });
        }
        // Đang dò dữ liệu cũ thì chờ xong rồi dò lại, xem jobDone().
        setStatus("Searching...");
        for (int i = 0; i < static_cast<int>(outputs().size()); ++i)
            setOutputState(i, OutputState::Waiting);
        return {};
    }

    std::vector<Bytes> keys;
    for (auto at = found_.begin(); at != found_.end();) {
        const auto end = at + 2 + *at;
        keys.emplace_back(at + 1, end);
        at = end;
    }
    std::string list;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const Bytes text = applyKey(job.data, keys[i]);
        list += std::to_string(i + 1) + ". " + toHex(keys[i]) + "  \"" + excerpt(keys[i], maxKey) + "\"\n   "
                + std::to_string(readable(text)) + "% readable: " + excerpt(text, 60) + "\n";
    }
    out[2] = toBytes(list);
    const auto chosen = static_cast<std::size_t>(choices()[1].selected);
    if (chosen >= keys.size())
        return "Only " + std::to_string(keys.size()) + (keys.size() == 1 ? " candidate" : " candidates") + " found";
    const int percent = readable(applyKey(job.data, keys[chosen]));
    out[0] = applyKey(data, keys[chosen]);
    out[1] = keys[chosen];
    setStatus("Key of " + std::to_string(keys[chosen].size()) + (keys[chosen].size() == 1 ? " byte, " : " bytes, ")
              + std::to_string(percent) + "% readable" + (percent < 90 ? "\nThis does not look like text" : ""));
    return {};
}

void XorCrackNode::jobDone(JobResult result)
{
    done_ = std::move(running_);
    found_ = std::move(result.value);
    recompute();
}

CribDragNode::CribDragNode()
    : Node("Crib Drag", BodyKind::Preview,
           {{"xored", ValueType::Bytes, InputKind::Hex}, {"guess", ValueType::Text, InputKind::Line, toBytes(" the ")}},
           {{"matches", ValueType::Text}, {"other text", ValueType::Text}, {"position", ValueType::Number},
            {"text 1", ValueType::Text}, {"text 2", ValueType::Text}})
{
}

std::string CribDragNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    constexpr std::size_t maxShown = 200;
    const Bytes& data = inputValue(0);
    const Bytes& guess = inputValue(1);
    // Hai tin ghép từ những từ đã đoán, chỗ chưa biết là dấu _.
    const CribNotes notes = readCribNotes(stored());
    for (const bool second : {false, true}) {
        Bytes& text = out[second ? 4 : 3];
        if (notes.empty())
            setOutputState(second ? 4 : 3, OutputState::Waiting);
        else
            text.assign(data.size(), '_');
        for (std::size_t at = 0; at < std::min(notes.size(), data.size()); ++at)
            text[at] = cribByte(data, notes, at, second).value_or('_');
    }
    if (data.empty() || guess.empty()) {
        for (int i = 0; i < 3; ++i)
            setOutputState(i, OutputState::Waiting);
        setStatus(data.empty() ? "Enter two ciphertexts XORed together" : "Enter a guess");
        return {};
    }
    if (guess.size() > data.size())
        return "The guess is longer than the data";

    const CribHits hits = dragCrib(data, guess, maxShown);
    if (hits.at.empty()) {
        setOutputState(1, OutputState::Inactive);
        setOutputState(2, OutputState::Inactive);
        setStatus("The guess gives no text at any position");
        return {};
    }
    const auto textAt = [&](std::size_t at) {
        Bytes text(guess);
        for (std::size_t i = 0; i < text.size(); ++i)
            text[i] ^= data[at + i];
        return text;
    };
    std::string list;
    for (const std::size_t at : hits.at)
        list += std::to_string(at) + ": " + excerpt(textAt(at), guess.size()) + "\n";
    out[0] = toBytes(list);
    out[1] = textAt(hits.at.front());
    out[2] = toBytes(std::to_string(hits.at.front()));
    setStatus(std::to_string(hits.count) + " of " + std::to_string(data.size() - guess.size() + 1) + " positions give text"
              + (hits.count > maxShown ? "\nOnly the best " + std::to_string(maxShown) + " are listed" : ""));
    return {};
}
