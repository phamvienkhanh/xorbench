#include "project/group_test.h"

#include <algorithm>
#include <functional>
#include <set>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

#include "core/bit_trails.h"
#include "core/evaluator.h"
#include "core/inspect.h"
#include "core/round.h"
#include "core/table_node.h"
#include "core/state.h"
#include "project/group.h"

namespace {

constexpr std::int64_t maxTests = 100'000;
constexpr std::int64_t maxSamples = 1000;
constexpr std::int64_t maxMeasuredRounds = 64;
constexpr std::size_t maxMeasuredBytes = 64;
constexpr std::size_t shownBytes = 4096;  // dài hơn thì failure chỉ ghi phần đầu

std::string nameOf(const Graph& graph, NodeId group)
{
    const Node& shell = *graph.nodes().at(group);
    return shell.name().empty() ? shell.title() : shell.name();
}

std::string valueText(ValueType type, const Bytes& value)
{
    if (type == ValueType::Bool)
        return boolText(value);
    if (type == ValueType::Number)
        return toString(value);
    Bytes data = type == ValueType::State ? stateData(value) : value;
    const std::size_t size = data.size();
    data.resize(std::min(size, shownBytes));
    return size == 0 ? "empty" : hexText(data) + (size > shownBytes ? "... (" + byteCount(size) + ")" : "");
}

Bytes plain(ValueType type, const SharedBytes& value)
{
    return type == ValueType::State ? stateData(*value) : *value;
}

// Input của nhóm giải mã lấy giá trị từ đâu.
struct Source {
    int target;
    int input = -1;   // input cùng tên của nhóm mã hóa
    int output = -1;  // output cùng tên của nhóm mã hóa
    ValueType from;
    ValueType to;
};

GroupTestRun checkDecryption(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
                             const GroupTestNode& node)
{
    using D = DecryptionTestNode;
    const auto number = [&](int i) -> const Number& { return node.numbers()[i]; };
    const NodeId first = static_cast<NodeId>(*number(D::EncryptGroup).value);
    const NodeId second = static_cast<NodeId>(*number(D::DecryptGroup).value);
    const std::int64_t tests = number(D::Tests).value.value_or(100);
    if (tests < 1 || tests > maxTests)
        return {"Tests must be 1 to " + std::to_string(maxTests)};

    const int plaintext = testedPort(graph, placed, first, true, number(D::Plaintext));
    const int encrypted = testedPort(graph, placed, first, false, number(D::Encrypted));
    const int ciphertext = testedPort(graph, placed, second, true, number(D::Ciphertext));
    const int decrypted = testedPort(graph, placed, second, false, number(D::Decrypted));
    if (plaintext < 0 || encrypted < 0)
        return {"\"" + nameOf(graph, first) + "\" needs an input and an output"};
    if (ciphertext < 0 || decrypted < 0)
        return {"\"" + nameOf(graph, second) + "\" needs an input and an output"};

    const Node& in = *graph.nodes().at(endOf(graph, placed, first, GroupRole::Inputs));
    const Node& out = *graph.nodes().at(endOf(graph, placed, first, GroupRole::Outputs));
    const Node& in2 = *graph.nodes().at(endOf(graph, placed, second, GroupRole::Inputs));
    const Node& out2 = *graph.nodes().at(endOf(graph, placed, second, GroupRole::Outputs));

    std::vector<Source> sources = {{ciphertext, -1, encrypted, out.outputs()[encrypted].type, in2.inputs()[ciphertext].type}};
    for (int i = 0; i < maxGroupPorts; ++i) {
        const InputPort& port = in2.inputs()[i];
        if (!port.visible || port.type == ValueType::None || i == ciphertext)
            continue;
        Source source{i, -1, -1, port.type, port.type};
        for (int j = maxGroupPorts - 1; j >= 0; --j)
            if (in.inputs()[j].visible && j != plaintext && in.inputs()[j].shownName() == port.shownName())
                source.input = j;
        for (int j = maxGroupPorts - 1; j >= 0 && source.input < 0; --j)
            if (out.outputs()[j].visible && j != encrypted && out.outputs()[j].shownName() == port.shownName())
                source.output = j;
        if (source.input < 0 && source.output < 0)
            return {"\"" + nameOf(graph, second) + "\" needs \"" + port.shownName() + "\", but \"" + nameOf(graph, first)
                    + "\" has no other port with that name"};
        source.from = source.input >= 0 ? in.inputs()[source.input].type : out.outputs()[source.output].type;
        sources.push_back(source);
    }
    // Hình dạng cho input kiểu state của nhóm giải mã khi nhóm mã hóa đưa ra bytes.
    std::map<int, StateShape> shapes;
    for (const Source& source : sources) {
        if (source.from == ValueType::None || canConvert(source.from, source.to))
            continue;
        const auto shape = source.to == ValueType::State && !isShort(source.from) ? shapeOf(in2.inputValue(source.target)) : std::nullopt;
        if (!shape)
            return {"\"" + in2.inputs()[source.target].shownName() + "\" of \"" + nameOf(graph, second)
                    + (source.to == ValueType::State && !isShort(source.from) ? "\" is a state: connect one, so its shape is known"
                                                                             : "\" has another type than in \"" + nameOf(graph, first) + "\"")};
        shapes[source.target] = *shape;
    }

    std::map<int, TestData> made;
    std::string key = std::to_string(tests) + " " + std::to_string(number(D::Seed).value.value_or(1));
    for (const int port : {plaintext, encrypted, ciphertext, decrypted})
        key += " " + std::to_string(port);
    for (int i = 0; i < maxGroupPorts; ++i) {
        const InputPort& port = in.inputs()[i];
        if (!port.visible || (port.type == ValueType::None && i != plaintext))
            continue;
        const TestData data(in, i);
        if (!data.error().empty())
            return {data.error()};
        key += "\n" + std::to_string(i) + port.shownName() + " " + data.key();
        made.emplace(i, data);
    }
    for (const Source& source : sources)
        key += "\n" + std::to_string(source.target) + " " + std::to_string(source.input) + " " + std::to_string(source.output);
    for (const auto& [port, shape] : shapes)
        key += "\n" + std::to_string(port) + " " + shape.text() + (shape.little ? "l" : "") + (shape.byColumns ? "c" : "");
    const auto encrypt = std::make_shared<const GroupCall>(graph, placed, types, first);
    const auto decrypt = std::make_shared<const GroupCall>(graph, placed, types, second);
    for (const auto& [call, group] : {std::pair(encrypt, first), std::pair(decrypt, second)})
        if (!call->error().empty())
            return {"\"" + nameOf(graph, group) + "\": " + call->error()};
    key += "\n" + encrypt->key() + "\n" + decrypt->key();

    std::map<int, std::string> names;
    for (const auto& [port, data] : made)
        names[port] = in.inputs()[port].shownName();
    const ValueType plainType = in.inputs()[plaintext].type;
    const ValueType cipherType = out.outputs()[encrypted].type;
    const ValueType resultType = out2.outputs()[decrypted].type;
    std::map<int, ValueType> kinds;
    for (const auto& [port, data] : made)
        kinds[port] = in.inputs()[port].type;
    const std::string encryptName = nameOf(graph, first);

    const auto run = [=, seed = number(D::Seed).value.value_or(1)](GroupTestProgress& progress) {
        struct Failure {
            std::int64_t test;
            std::string error;    // nhóm mã hóa không chạy được
            std::string details;
        };
        std::mutex guard;
        std::optional<Failure> failed;
        inParallel(tests, progress.repeat, [&](std::int64_t test) {
            std::mt19937_64 random = testRandom(seed, test);
            const TestData::Fill fill = test == 0 ? TestData::Fill::Zeros : test == 1 ? TestData::Fill::Ones : TestData::Fill::Random;
            std::vector<SharedBytes> given(maxGroupPorts);
            for (const auto& [port, data] : made)
                given[static_cast<std::size_t>(port)] = data.make(fill, random);
            const RepeatResult hidden = encrypt->run(given, progress.repeat);
            const auto fail = [&](std::string error, const std::string& got) {
                std::string details = "Test " + std::to_string(test + 1) + " of " + std::to_string(tests) + "\n";
                for (const auto& [port, name] : names)
                    details += name + ": " + valueText(kinds.at(port), *given[static_cast<std::size_t>(port)]) + "\n";
                if (error.empty())
                    details += "encrypted: " + valueText(cipherType, hidden.values[static_cast<std::size_t>(encrypted)]) + "\ndecrypted: " + got + "\n";
                const std::lock_guard lock(guard);
                if (!failed || test < failed->test)
                    failed = {test, std::move(error), std::move(details)};
                return false;
            };
            const auto ready = [](const RepeatResult& result, int port) {
                return result.error.empty() && result.states[static_cast<std::size_t>(port)] == OutputState::Ready;
            };
            if (!ready(hidden, encrypted))
                return progress.repeat.cancel || fail("\"" + encryptName + "\" failed in test " + std::to_string(test + 1) + ": "
                                                          + (hidden.error.empty() ? "no result" : hidden.error), "");
            std::vector<SharedBytes> back(maxGroupPorts);
            for (const Source& source : sources) {
                SharedBytes& value = back[static_cast<std::size_t>(source.target)];
                if (source.input >= 0)
                    value = given[static_cast<std::size_t>(source.input)];
                else if (hidden.states[static_cast<std::size_t>(source.output)] == OutputState::Ready)
                    value = share(hidden.values[static_cast<std::size_t>(source.output)]);
                if (value == nullptr)
                    continue;
                if (const auto shape = shapes.find(source.target); shape != shapes.end()) {
                    if (value->size() != shape->second.bytes())
                        return fail("", "a state of " + shape->second.text() + " needs " + byteCount(shape->second.bytes()) + ", got " + byteCount(value->size()));
                    value = share(makeState(shape->second, *value));
                } else {
                    value = convert(value, source.from, source.to);
                }
            }
            const RepeatResult result = decrypt->run(back, progress.repeat);
            if (progress.repeat.cancel)
                return false;
            if (!ready(result, decrypted))
                return fail("", result.error.empty() ? "no result" : result.error);
            const Bytes& got = result.values[static_cast<std::size_t>(decrypted)];
            ++progress.done;
            return plain(plainType, given[static_cast<std::size_t>(plaintext)]) == plain(resultType, share(got)) || fail("", valueText(resultType, got));
        });
        if (failed && !failed->error.empty())
            return GroupTestResult{failed->error};
        if (failed)
            return GroupTestResult{"", "Test " + std::to_string(failed->test + 1) + " fails", {boolBytes(false), toBytes(failed->details)}};
        return GroupTestResult{"", std::to_string(tests) + (tests == 1 ? " test passes" : " tests pass"), {boolBytes(true), {}}};
    };
    return {"", std::move(key), tests, run};
}

// Output đang theo dõi sau từng vòng. Trả về thông báo lỗi, rỗng = đọc được.
std::string readRounds(const RepeatResult& result, std::size_t column, std::vector<Bytes>& values)
{
    if (!result.error.empty())
        return result.error;
    for (const RoundTable::Row& row : result.table.rows) {
        const RoundTable::Cell& cell = row.cells[column];
        if (!row.error.empty() || !cell.present)
            return "Round " + std::to_string(row.round + 1) + ": " + (row.error.empty() ? "no result" : row.error);
        if (cell.size == 0 || cell.size > maxMeasuredBytes)
            return "The output has " + byteCount(cell.size) + ", this test needs 1 to " + std::to_string(maxMeasuredBytes);
        values.push_back(cell.value);
    }
    return values.empty() ? "No result" : "";
}

void summarize(Diffusion& diffusion)
{
    const auto inputs = static_cast<std::size_t>(diffusion.inputs);
    const auto outputs = static_cast<std::size_t>(diffusion.outputs);
    for (Diffusion::Round& round : diffusion.rounds) {
        std::size_t total = 0;
        std::size_t linked = 0;
        std::size_t least = 0;
        for (std::size_t in = 0; in < inputs; ++in) {
            std::size_t sum = 0;
            for (std::size_t out = 0; out < outputs; ++out) {
                sum += round.changed[in * outputs + out];
                linked += round.changed[in * outputs + out] > 0 ? 1 : 0;
            }
            if (in == 0 || sum < least) {
                least = sum;
                round.weakest = static_cast<int>(in);
            }
            total += sum;
        }
        const double each = static_cast<double>(outputs) * diffusion.samples;
        round.average = static_cast<double>(total) / (each * diffusion.inputs);
        round.weakestShare = static_cast<double>(least) / each;
        round.linked = static_cast<double>(linked) / static_cast<double>(inputs * outputs);
    }
}

// Phần chung của các phép đo trên một input và một output của nhóm, sau từng vòng.
struct Measure {
    std::string error;
    int input = -1;
    int output = -1;
    std::string inputName{};
    std::string outputName{};
    std::shared_ptr<const GroupCall> call{};
    std::map<int, TestData> made{};  // dữ liệu cho mọi input của nhóm
    std::size_t size = 0;            // số byte của input được đo
    std::size_t column = 0;          // của output trong bảng các vòng
    std::string key{};
    std::vector<SharedBytes> now{};  // giá trị đang nối vào từng input của nhóm
};

Measure measure(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, NodeId group, const Number& inputNumber,
                const Number& outputNumber)
{
    const int flipped = testedPort(graph, placed, group, true, inputNumber);
    const int watched = testedPort(graph, placed, group, false, outputNumber);
    if (flipped < 0 || watched < 0)
        return {"\"" + nameOf(graph, group) + "\" needs an input and an output"};
    const Node& in = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Inputs));
    const Node& out = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Outputs));
    Measure m{"", flipped, watched, in.inputs()[flipped].shownName(), out.outputs()[watched].shownName()};
    if (isShort(in.inputs()[flipped].type) || in.inputs()[flipped].type == ValueType::None)
        return {"Choose an input with bytes, text or a state. \"" + m.inputName + "\" is not one"};
    if (isShort(out.outputs()[watched].type) || out.outputs()[watched].type == ValueType::None)
        return {"Choose an output with bytes, text or a state. \"" + m.outputName + "\" is not one"};

    m.call = std::make_shared<const GroupCall>(graph, placed, types, group);
    if (!m.call->error().empty())
        return {"\"" + nameOf(graph, group) + "\": " + m.call->error()};
    if (m.call->splits())
        return {"\"" + nameOf(graph, group) + "\" works on one piece of its input per round, so rounds cannot be compared"};
    m.key = std::to_string(flipped) + " " + std::to_string(watched);
    for (int i = 0; i < maxGroupPorts; ++i) {
        if (!in.inputs()[i].visible || in.inputs()[i].type == ValueType::None)
            continue;
        const TestData data(in, i);
        if (!data.error().empty())
            return {data.error()};
        m.key += "\n" + std::to_string(i) + " " + data.key();
        m.made.emplace(i, data);
    }
    for (int i = 0; i < maxGroupPorts; ++i)
        m.now.push_back(in.sharedInput(i));
    m.size = m.made.at(flipped).size();
    if (m.size > maxMeasuredBytes)
        return {"\"" + m.inputName + "\" has " + byteCount(m.size) + ", this test needs at most " + std::to_string(maxMeasuredBytes)};
    m.key += "\n" + m.inputName + "\n" + m.outputName + "\n" + m.call->key();
    for (int i = 0; i < watched; ++i)
        m.column += out.outputs()[i].visible ? 1 : 0;
    return m;
}

GroupTestRun testDiffusion(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
                           const GroupTestNode& node)
{
    using D = DiffusionTestNode;
    const auto number = [&](int i) -> const Number& { return node.numbers()[i]; };
    const auto group = static_cast<NodeId>(*number(D::Group).value);
    const std::int64_t samples = number(D::Samples).value.value_or(100);
    if (samples < 1 || samples > maxSamples)
        return {"Samples must be 1 to " + std::to_string(maxSamples)};
    const Measure m = measure(graph, placed, types, group, number(D::Input), number(D::Output));
    if (!m.error.empty())
        return {m.error};
    const std::int64_t seed = number(D::Seed).value.value_or(1);
    const std::string key = std::to_string(samples) + " " + std::to_string(seed) + "\n" + m.key;
    const int flipped = m.input;
    const std::size_t size = m.size;
    const auto call = m.call;
    const auto made = m.made;
    const std::size_t column = m.column;
    const std::string input = m.inputName;
    const std::string output = m.outputName;
    const int bits = static_cast<int>(size) * 8;
    const auto run = [=](GroupTestProgress& progress) {
        std::mutex guard;
        std::string error;
        const auto fail = [&](const std::string& reason) {
            const std::lock_guard lock(guard);
            if (error.empty())
                error = reason;
            return false;
        };
        // Dữ liệu của mỗi mẫu, và kết quả khi chưa đổi bit nào.
        std::vector<std::vector<SharedBytes>> given(static_cast<std::size_t>(samples), std::vector<SharedBytes>(maxGroupPorts));
        std::vector<std::vector<Bytes>> plain(static_cast<std::size_t>(samples));
        inParallel(samples, progress.repeat, [&](std::int64_t sample) {
            const auto s = static_cast<std::size_t>(sample);
            std::mt19937_64 random = testRandom(seed, sample);
            for (const auto& [port, data] : made)
                given[s][static_cast<std::size_t>(port)] = data.make(TestData::Fill::Random, random);
            const std::string reason = readRounds(call->run(given[s], progress.repeat, maxMeasuredRounds), column, plain[s]);
            ++progress.done;
            return reason.empty() || progress.repeat.cancel || fail(reason);
        });
        if (!error.empty() || progress.repeat.cancel)
            return GroupTestResult{error};
        std::size_t rounds = plain[0].size();
        const std::size_t outputs = plain[0][0].size() * 8;
        for (const std::vector<Bytes>& values : plain) {
            rounds = std::min(rounds, values.size());
            for (const Bytes& value : values)
                if (value.size() * 8 != outputs)
                    return GroupTestResult{"\"" + output + "\" does not always have the same length"};
        }

        const auto diffusion = std::make_shared<Diffusion>(Diffusion{bits, static_cast<int>(outputs), static_cast<int>(samples)});
        diffusion->rounds.resize(rounds);
        for (Diffusion::Round& round : diffusion->rounds)
            round.changed.resize(static_cast<std::size_t>(bits) * outputs);
        std::vector<std::mutex> rows(static_cast<std::size_t>(bits));
        inParallel(samples * bits, progress.repeat, [&](std::int64_t i) {
            const auto bit = static_cast<std::size_t>(i % bits);
            const auto s = static_cast<std::size_t>(i / bits);
            std::vector<SharedBytes> changed = given[s];
            // Dữ liệu của state nằm ở cuối, sau phần ghi hình dạng.
            Bytes data = *changed[static_cast<std::size_t>(flipped)];
            data[data.size() - size + bit / 8] ^= static_cast<std::uint8_t>(0x80 >> bit % 8);
            changed[static_cast<std::size_t>(flipped)] = share(std::move(data));
            std::vector<Bytes> values;
            const std::string reason = readRounds(call->run(changed, progress.repeat, static_cast<std::int64_t>(rounds)), column, values);
            ++progress.done;
            if (progress.repeat.cancel)
                return false;
            if (!reason.empty())
                return fail(reason);
            if (values.size() < rounds)
                return fail("Flipping a bit changes how many rounds run");
            const std::lock_guard lock(rows[bit]);
            for (std::size_t r = 0; r < rounds; ++r) {
                if (values[r].size() * 8 != outputs)
                    return fail("\"" + output + "\" does not always have the same length");
                std::uint16_t* const row = diffusion->rounds[r].changed.data() + bit * outputs;
                for (std::size_t byte = 0; byte < values[r].size(); ++byte)
                    for (unsigned left = values[r][byte] ^ plain[s][r][byte]; left != 0; left &= left - 1)
                        ++row[byte * 8 + 7 - static_cast<std::size_t>(std::countr_zero(left))];
            }
            return true;
        });
        if (!error.empty() || progress.repeat.cancel)
            return GroupTestResult{error};
        summarize(*diffusion);

        std::string report = "Flipping each bit of \"" + input + "\" and watching \"" + output + "\", " + std::to_string(samples)
                             + (samples == 1 ? " random input\n" : " random inputs\n") + "round  changed  weakest input bit  linked pairs\n";
        for (std::size_t r = 0; r < rounds; ++r) {
            const Diffusion::Round& round = diffusion->rounds[r];
            char line[96];
            std::snprintf(line, sizeof line, "%5zu  %7s  %8d (%s)  %s\n", r + 1, shareText(round.average).c_str(), round.weakest,
                          shareText(round.weakestShare).c_str(), shareText(round.linked).c_str());
            report += line;
        }
        const int full = diffusion->full();
        // Một cặp bit đổi với xác suất q thì không đổi lần nào trong N mẫu với xác suất (1 - q)^N, dưới 5% khi q >= 3/N (quy tắc số 3).
        if (full != 1)
            report += "A linked pair that changes less than " + shareText(3.0 / static_cast<double>(samples)) + " of the time (3 in "
                      + std::to_string(samples) + ") can go unseen, so with more samples full diffusion may show up a round or more earlier.\n";
        const std::string status = full > 0 && rounds > 1 ? "Full diffusion after " + std::to_string(full) + (full == 1 ? " round" : " rounds")
                                   : full > 0             ? "Full diffusion"
                                                          : "No full diffusion seen in " + std::to_string(samples) + " samples, "
                                                                + shareText(diffusion->rounds.back().linked) + " of bit pairs linked";
        return GroupTestResult{"", status, {toBytes(report)}, diffusion};
    };
    return {"", std::move(key), samples * (bits + 1), run};
}


constexpr std::int64_t maxPairs = 1'000'000;
constexpr std::size_t shownDifferences = 10;

// Một hiệu ra gặp count lần trong total cặp có thể chỉ là tình cờ không. Với hàm ngẫu nhiên, mỗi hiệu ra có xác suất 2^-bits,
// nên số lần gặp theo phân phối Poisson. tried là log2 số hiệu được xem cùng lúc: xem mọi hiệu để chọn hiệu hay gặp nhất thì
// cơ hội tình cờ nhân lên bấy nhiêu lần (hiệu chỉnh Bonferroni). Coi là tình cờ khi xác suất đó trên 1/1000.
bool chance(std::int64_t count, std::int64_t total, double bits, double tried)
{
    const double logMean = std::log(static_cast<double>(total)) - bits * std::log(2.0);
    if (count <= std::exp(logMean))
        return true;
    // log P(X >= count) = log của số hạng đầu + log của tổng các số hạng sau, tính so với số hạng đầu.
    const double first = -std::exp(logMean) + static_cast<double>(count) * logMean - std::lgamma(static_cast<double>(count) + 1);
    double sum = 1;
    double term = 1;
    for (std::int64_t k = count + 1; k < count + 10'000 && term > 1e-12 * sum; ++k) {
        term *= std::exp(logMean) / static_cast<double>(k);
        sum += term;
    }
    return (first + std::log(sum)) / std::log(2.0) + tried > std::log2(0.001);
}

std::string countText(std::int64_t count, std::int64_t total, double bits, double tried)
{
    return probabilityText(count, total, "pairs") + (chance(count, total, bits, tried) ? ", within noise" : "");
}

GroupTestRun testDifferential(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
                              const GroupTestNode& node)
{
    using D = DifferentialTestNode;
    const auto number = [&](int i) -> const Number& { return node.numbers()[i]; };
    const auto group = static_cast<NodeId>(*number(D::Group).value);
    const bool every = node.toggles()[D::everyInput].on;
    const Measure m = measure(graph, placed, types, group, number(D::Input), number(D::Output));
    if (!m.error.empty())
        return {m.error};
    const Bytes difference = node.inputValue(D::Difference);
    const Bytes expected = node.inputValue(D::Expected);
    if (difference.size() != m.size)
        return {"Type a difference of " + byteCount(m.size) + " for \"" + m.inputName + "\", now it has " + byteCount(difference.size())};
    if (std::all_of(difference.begin(), difference.end(), [](std::uint8_t byte) { return byte == 0; }))
        return {"The difference is all zeros, so both inputs of a pair are the same"};
    const std::size_t bits = m.size * 8;
    if (every && bits > 16)
        return {"\"Every input\" works with inputs of at most 16 bits. \"" + m.inputName + "\" has " + std::to_string(bits)};
    const std::int64_t pairs = every ? std::int64_t{1} << bits : number(D::Pairs).value.value_or(10000);
    if (pairs < 1 || pairs > maxPairs)
        return {"Pairs must be 1 to " + std::to_string(maxPairs)};
    const std::int64_t seed = number(D::Seed).value.value_or(1);
    const std::string key = std::to_string(pairs) + " " + std::to_string(seed) + " " + std::to_string(every) + " " + hexText(difference) + " "
                            + hexText(expected) + "\n" + m.key;

    const auto run = [=](GroupTestProgress& progress) {
        std::mutex guard;
        std::string error;
        std::vector<std::map<std::string, std::int64_t>> counts;  // hiệu ra viết thành chuỗi byte
        std::size_t rounds = 0;
        std::size_t outputSize = 0;
        const auto fail = [&](const std::string& reason) {
            if (error.empty())
                error = reason;
            return false;
        };
        inParallel(pairs, progress.repeat, [&](std::int64_t pair) {
            std::mt19937_64 random = testRandom(seed, pair);
            std::vector<SharedBytes> given(maxGroupPorts);
            for (const auto& [port, data] : m.made)
                given[static_cast<std::size_t>(port)] = data.make(TestData::Fill::Random, random);
            // Dữ liệu của state nằm ở cuối, sau phần ghi hình dạng.
            Bytes first = *given[static_cast<std::size_t>(m.input)];
            const std::size_t at = first.size() - m.size;
            if (every)
                for (std::size_t i = 0; i < m.size; ++i)
                    first[at + i] = static_cast<std::uint8_t>(pair >> (8 * (m.size - 1 - i)));
            Bytes second = first;
            for (std::size_t i = 0; i < m.size; ++i)
                second[at + i] ^= difference[i];
            std::vector<Bytes> a;
            std::vector<Bytes> b;
            given[static_cast<std::size_t>(m.input)] = share(std::move(first));
            std::string reason = readRounds(m.call->run(given, progress.repeat, maxMeasuredRounds), m.column, a);
            given[static_cast<std::size_t>(m.input)] = share(std::move(second));
            if (reason.empty())
                reason = readRounds(m.call->run(given, progress.repeat, maxMeasuredRounds), m.column, b);
            progress.done += 2;
            const std::lock_guard lock(guard);
            if (progress.repeat.cancel)
                return false;
            if (!reason.empty())
                return fail(reason);
            if (a.size() != b.size())
                return fail("The two inputs of a pair run a different number of rounds");
            if (counts.empty()) {
                counts.resize(a.size());
                rounds = a.size();
                outputSize = a[0].size();
            }
            rounds = std::min(rounds, a.size());
            for (std::size_t r = 0; r < rounds; ++r) {
                if (a[r].size() != outputSize || b[r].size() != outputSize)
                    return fail("\"" + m.outputName + "\" does not always have the same length");
                for (std::size_t i = 0; i < outputSize; ++i)
                    a[r][i] ^= b[r][i];
                ++counts[r][std::string(a[r].begin(), a[r].end())];
            }
            return true;
        });
        if (!error.empty() || progress.repeat.cancel)
            return GroupTestResult{error};
        if (!expected.empty() && expected.size() != outputSize)
            return GroupTestResult{"Type an expected difference of " + byteCount(outputSize) + " for \"" + m.outputName + "\", now it has "
                                   + byteCount(expected.size())};

        const double outBits = static_cast<double>(outputSize) * 8;
        const auto found = std::make_shared<OutputDifferences>(OutputDifferences{pairs});
        found->rounds.resize(rounds);
        std::string report = "Difference " + hexText(difference) + " in \"" + m.inputName + "\", watching \"" + m.outputName + "\", "
                             + std::to_string(pairs) + (every ? " pairs, every input\n" : " random pairs\n");
        for (std::size_t r = 0; r < rounds; ++r) {
            OutputDifferences::Round& round = found->rounds[r];
            if (const auto hit = counts[r].find(std::string(expected.begin(), expected.end())); !expected.empty() && hit != counts[r].end())
                round.expected = hit->second;
            std::vector<std::pair<Bytes, std::int64_t>> all;
            for (const auto& [value, count] : counts[r])
                all.emplace_back(Bytes(value.begin(), value.end()), count);
            const std::size_t shown = std::min(all.size(), shownDifferences);
            std::partial_sort(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(shown), all.end(),
                              [](const auto& x, const auto& y) { return x.second != y.second ? x.second > y.second : x.first < y.first; });
            all.resize(shown);
            round.common = std::move(all);
            report += "\nRound " + std::to_string(r + 1) + (expected.empty() ? "" : ", expected " + hexText(expected) + ": " + countText(round.expected, pairs, outBits, 0)) + "\n";
            for (const auto& [value, count] : round.common)
                report += "  " + hexText(value) + "  " + countText(count, pairs, outBits, outBits) + "\n";
        }
        const OutputDifferences::Round& last = found->rounds.back();
        const std::string after = rounds > 1 ? " after round " + std::to_string(rounds) : "";
        const std::int64_t shown = expected.empty() ? last.common[0].second : last.expected;
        const std::string status = expected.empty() ? "Most common" + after + ": " + hexText(last.common[0].first) + ", " + countText(shown, pairs, outBits, outBits)
                                                    : "Expected difference" + after + ": " + countText(shown, pairs, outBits, 0);
        char p[32];
        std::snprintf(p, sizeof p, "%.6g", static_cast<double>(shown) / static_cast<double>(pairs));
        return GroupTestResult{"", status, {toBytes(p), last.common[0].first, toBytes(report)}, nullptr, found};
    };
    return {"", key, pairs * 2, run};
}


int parity(const Bytes& data, std::size_t at, const Bytes& mask)
{
    int ones = 0;
    for (std::size_t i = 0; i < mask.size(); ++i)
        ones += std::popcount(static_cast<unsigned>(data[at + i] & mask[i]));
    return ones % 2;
}

std::string biasText(double bias, std::int64_t samples)
{
    char text[64];
    std::snprintf(text, sizeof text, "%+.4f (correlation %+.4f", bias, 2 * bias);
    std::string result = text;
    if (bias != 0) {
        std::snprintf(text, sizeof text, ", |bias| = 2^%.2f", std::log2(std::abs(bias)));
        result += text;
    }
    return result + ")" + (std::abs(bias) * std::sqrt(static_cast<double>(samples)) < 1 ? ", within noise" : "");
}

// Nhiều khóa: căn của trung bình bình phương độ lệch, tức nửa căn của thế tuyến tính kỳ vọng ELP (Nyberg 1994).
// Với hàm ngẫu nhiên, 4 * samples * bias^2 của mỗi khóa theo phân phối chi bình phương 1 bậc, nên tổng trên K khóa theo chi bình phương
// K bậc. Ngưỡng nhiễu cùng mức với một khóa (|bias| * sqrt(samples) < 1, khoảng 2 sigma), tính bằng xấp xỉ Wilson-Hilferty.
std::string elpText(double meanSquare, std::int64_t samples, std::int64_t keys)
{
    const double elp = 4 * meanSquare;
    char text[96];
    std::snprintf(text, sizeof text, "%.4f (ELP %.4g", std::sqrt(meanSquare), elp);
    std::string result = text;
    if (elp > 0) {
        std::snprintf(text, sizeof text, " = 2^%.2f", std::log2(elp));
        result += text;
    }
    const auto k = static_cast<double>(keys);
    const double spread = 2 / (9 * k);
    const double limit = k * std::pow(1 - spread + 1.69 * std::sqrt(spread), 3);
    return result + ")" + (4 * static_cast<double>(samples) * meanSquare * k < limit ? ", within noise" : "");
}

GroupTestRun testLinear(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, const GroupTestNode& node)
{
    using L = LinearTestNode;
    const auto number = [&](int i) -> const Number& { return node.numbers()[i]; };
    const auto group = static_cast<NodeId>(*number(L::Group).value);
    const bool every = node.toggles()[L::everyInput].on;
    const Measure m = measure(graph, placed, types, group, number(L::Input), number(L::Output));
    if (!m.error.empty())
        return {m.error};
    const Bytes inMask = node.inputValue(L::InputMask);
    const Bytes outMask = node.inputValue(L::OutputMask);
    if (inMask.size() != m.size)
        return {"Type an input mask of " + byteCount(m.size) + " for \"" + m.inputName + "\", now it has " + byteCount(inMask.size())};
    const std::size_t bits = m.size * 8;
    if (every && bits > 16)
        return {"\"Every input\" works with inputs of at most 16 bits. \"" + m.inputName + "\" has " + std::to_string(bits)};
    const std::int64_t samples = every ? std::int64_t{1} << bits : number(L::Samples).value.value_or(10000);
    if (samples < 1 || samples > maxPairs)
        return {"Samples must be 1 to " + std::to_string(maxPairs)};
    const std::int64_t keys = number(L::Keys).value.value_or(1);
    if (keys < 1 || keys > 100)
        return {"Keys must be 1 to 100"};
    std::string key = std::to_string(samples) + " " + std::to_string(keys) + " " + std::to_string(number(L::Seed).value.value_or(1)) + " "
                      + std::to_string(every) + " " + hexText(inMask) + " " + hexText(outMask) + "\n" + m.key;
    // Một khóa: các input khác giữ giá trị đang nối.
    if (keys == 1)
        for (const auto& [port, data] : m.made) {
            if (port == m.input)
                continue;
            const SharedBytes& value = m.now[static_cast<std::size_t>(port)];
            if (value->empty())
                return {"Connect a value to \"" + graph.nodes().at(endOf(graph, placed, group, GroupRole::Inputs))->inputs()[port].shownName()
                        + "\" of the group, or test more than one key"};
            key += "\n" + hexText(*value);
        }
    const std::int64_t seed = number(L::Seed).value.value_or(1);

    const auto run = [=](GroupTestProgress& progress) {
        std::mutex guard;
        std::string error;
        std::size_t rounds = 0;
        std::size_t outputSize = 0;
        std::vector<std::vector<std::int64_t>> holds;
        const auto fail = [&](const std::string& reason) {
            if (error.empty())
                error = reason;
            return false;
        };
        inParallel(samples * keys, progress.repeat, [&](std::int64_t i) {
            const std::int64_t k = i / samples;
            const std::int64_t sample = i % samples;
            std::mt19937_64 keyRandom = testRandom(seed, -1 - k);
            std::mt19937_64 random = testRandom(seed, i);
            std::vector<SharedBytes> given(maxGroupPorts);
            for (const auto& [port, data] : m.made)
                given[static_cast<std::size_t>(port)] = port == m.input ? data.make(TestData::Fill::Random, random)
                                                        : keys == 1     ? m.now[static_cast<std::size_t>(port)]
                                                                        : data.make(TestData::Fill::Random, keyRandom);
            Bytes data = *given[static_cast<std::size_t>(m.input)];
            const std::size_t at = data.size() - m.size;
            if (every)
                for (std::size_t b = 0; b < m.size; ++b)
                    data[at + b] = static_cast<std::uint8_t>(sample >> (8 * (m.size - 1 - b)));
            const int left = parity(data, at, inMask);
            given[static_cast<std::size_t>(m.input)] = share(std::move(data));
            std::vector<Bytes> values;
            const std::string reason = readRounds(m.call->run(given, progress.repeat, maxMeasuredRounds), m.column, values);
            ++progress.done;
            const std::lock_guard lock(guard);
            if (progress.repeat.cancel)
                return false;
            if (!reason.empty())
                return fail(reason);
            if (holds.empty()) {
                rounds = values.size();
                outputSize = values[0].size();
                if (outMask.size() != outputSize)
                    return fail("Type an output mask of " + byteCount(outputSize) + " for \"" + m.outputName + "\", now it has "
                                + byteCount(outMask.size()));
                holds.assign(rounds, std::vector<std::int64_t>(static_cast<std::size_t>(keys)));
            }
            rounds = std::min(rounds, values.size());
            for (std::size_t r = 0; r < rounds; ++r) {
                if (values[r].size() != outputSize)
                    return fail("\"" + m.outputName + "\" does not always have the same length");
                holds[r][static_cast<std::size_t>(k)] += parity(values[r], 0, outMask) == left ? 1 : 0;
            }
            return true;
        });
        if (!error.empty() || progress.repeat.cancel)
            return GroupTestResult{error};
        holds.resize(rounds);
        const auto counts = std::make_shared<LinearCounts>(LinearCounts{samples, static_cast<int>(keys), holds});
        std::string report = "Input mask " + hexText(inMask) + " on \"" + m.inputName + "\", output mask " + hexText(outMask) + " on \"" + m.outputName
                             + "\", " + std::to_string(samples) + (every ? " inputs (every input)" : " random inputs")
                             + (keys == 1 ? ", the key now connected\n" : " for each of " + std::to_string(keys) + " random keys\n");
        double meanSquare = 0;
        for (std::size_t r = 0; r < rounds; ++r) {
            report += "\nRound " + std::to_string(r + 1) + "\n";
            meanSquare = 0;
            for (std::size_t k = 0; k < static_cast<std::size_t>(keys); ++k) {
                report += (keys == 1 ? "  bias " : "  key " + std::to_string(k + 1) + ": bias ") + biasText(counts->bias(r, k), samples) + "\n";
                meanSquare += counts->bias(r, k) * counts->bias(r, k) / static_cast<double>(keys);
            }
            if (keys > 1)
                report += "  RMS bias " + elpText(meanSquare, samples, keys) + "\n";
        }
        const double shown = keys == 1 ? counts->bias(rounds - 1, 0) : std::sqrt(meanSquare);
        const std::string after = rounds > 1 ? " after round " + std::to_string(rounds) : "";
        const std::string status = keys == 1 ? "Bias" + after + ": " + biasText(shown, samples) : "RMS bias" + after + ": " + elpText(meanSquare, samples, keys);
        char text[32];
        std::snprintf(text, sizeof text, "%.6g", shown);
        return GroupTestResult{"", status, {toBytes(text), toBytes(report)}, nullptr, nullptr, counts};
    };
    return {"", key, samples * keys, run};
}


constexpr int maxKeyBits = 16;

// Cách đưa bytes vào một input của nhóm: port kiểu state lấy hình dạng của giá trị đang nối.
struct Fit {
    std::string name;
    std::optional<StateShape> shape{};

    std::string make(Bytes value, SharedBytes& out) const
    {
        if (!shape) {
            out = share(std::move(value));
            return {};
        }
        if (shape->bytes() != value.size())
            return "\"" + name + "\" needs " + byteCount(shape->bytes()) + ", got " + byteCount(value.size());
        out = share(makeState(*shape, value));
        return {};
    }
};

std::optional<Fit> fitOf(const Node& inputs, int port)
{
    const InputPort& in = inputs.inputs()[port];
    if (in.type != ValueType::State)
        return Fit{in.shownName()};
    const auto shape = shapeOf(inputs.inputValue(port));
    if (!shape)
        return std::nullopt;
    return Fit{in.shownName(), shape};
}

GroupTestRun testLastRound(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
                           const GroupTestNode& node)
{
    using A = LastRoundAttackNode;
    const auto number = [&](int i) -> const Number& { return node.numbers()[i]; };
    const bool linear = node.choices()[0].selected == A::Linear;
    const auto cipher = static_cast<NodeId>(*number(A::EncryptGroup).value);
    const auto undo = static_cast<NodeId>(*number(A::UndoGroup).value);
    const int plaintext = testedPort(graph, placed, cipher, true, number(A::Plaintext));
    const int ciphertext = testedPort(graph, placed, cipher, false, number(A::Ciphertext));
    const int undoInput = testedPort(graph, placed, undo, true, number(A::UndoInput));
    const int undoKey = testedPort(graph, placed, undo, true, number(A::UndoKey));
    const int undoOutput = testedPort(graph, placed, undo, false, number(A::UndoOutput));
    if (plaintext < 0 || ciphertext < 0)
        return {"\"" + nameOf(graph, cipher) + "\" needs an input and an output"};
    if (undoInput < 0 || undoKey < 0 || undoOutput < 0)
        return {"\"" + nameOf(graph, undo) + "\" needs two inputs, for the ciphertext and the guessed key, and an output"};
    if (undoInput == undoKey)
        return {"Choose different inputs of \"" + nameOf(graph, undo) + "\" for the ciphertext and the guessed key"};
    const Node& in = *graph.nodes().at(endOf(graph, placed, cipher, GroupRole::Inputs));
    const Node& out = *graph.nodes().at(endOf(graph, placed, cipher, GroupRole::Outputs));
    const Node& in2 = *graph.nodes().at(endOf(graph, placed, undo, GroupRole::Inputs));
    const Node& out2 = *graph.nodes().at(endOf(graph, placed, undo, GroupRole::Outputs));
    for (const auto& [type, name] : {std::pair(in.inputs()[plaintext].type, in.inputs()[plaintext].shownName()),
                                     std::pair(out.outputs()[ciphertext].type, out.outputs()[ciphertext].shownName()),
                                     std::pair(in2.inputs()[undoInput].type, in2.inputs()[undoInput].shownName()),
                                     std::pair(in2.inputs()[undoKey].type, in2.inputs()[undoKey].shownName()),
                                     std::pair(out2.outputs()[undoOutput].type, out2.outputs()[undoOutput].shownName())})
        if (type != ValueType::Bytes && type != ValueType::State)
            return {"Choose ports with bytes or a state. \"" + name + "\" is not one"};

    // Các input khác của hai nhóm giữ giá trị đang nối: khóa thật là bí mật mà node phải tìm.
    std::vector<SharedBytes> fixed(maxGroupPorts);
    std::vector<SharedBytes> fixed2(maxGroupPorts);
    std::string key;
    for (const auto& [ends, values, skip] : {std::tuple(&in, &fixed, plaintext), std::tuple(&in2, &fixed2, -1)})
        for (int i = 0; i < maxGroupPorts; ++i) {
            const InputPort& port = ends->inputs()[i];
            if (!port.visible || port.type == ValueType::None || i == skip || (ends == &in2 && (i == undoInput || i == undoKey)))
                continue;
            (*values)[static_cast<std::size_t>(i)] = ends->sharedInput(i);
            if (ends->inputValue(i).empty())
                return {"Connect a value to \"" + port.shownName() + "\" of \"" + nameOf(graph, ends == &in ? cipher : undo) + "\""};
            key += "\n" + std::to_string(i) + " " + hexText(ends->inputValue(i));
        }
    const TestData texts(in, plaintext);
    const std::size_t size = texts.size();

    // Các bit của khóa cần đoán, theo thứ tự từ bit cao của byte đầu.
    const Bytes mask = node.inputValue(A::KeyBits);
    const Bytes now = plain(in2.inputs()[undoKey].type, in2.sharedInput(undoKey));
    if (mask.empty())
        return {"Type \"key bits\" in hex: the bits of \"" + in2.inputs()[undoKey].shownName() + "\" to guess"};
    std::vector<std::size_t> bits;
    for (std::size_t i = 0; i < mask.size() * 8; ++i)
        if ((mask[i / 8] & (0x80 >> i % 8)) != 0)
            bits.push_back(i);
    if (bits.empty() || bits.size() > maxKeyBits)
        return {"\"key bits\" must pick 1 to " + std::to_string(maxKeyBits) + " bits, it picks " + std::to_string(bits.size())};
    const Bytes inBits = node.inputValue(linear ? A::InputMask : A::Difference);
    const Bytes outBits = node.inputValue(linear ? A::OutputMask : A::Expected);
    Bytes check = linear ? Bytes{} : node.inputValue(A::CheckMask);
    const char* const inName = linear ? "input mask" : "difference";
    const char* const outName = linear ? "output mask" : "expected";
    if (inBits.size() != size)
        return {"Type a " + std::string(inName) + " of " + byteCount(size) + " for \"" + in.inputs()[plaintext].shownName() + "\", now it has "
                + byteCount(inBits.size())};
    if (outBits.empty())
        return {"Type \"" + std::string(outName) + "\" in hex, as long as \"" + out2.outputs()[undoOutput].shownName() + "\""};
    if (check.empty())
        check.assign(outBits.size(), 0xFF);
    if (check.size() != outBits.size())
        return {"\"check mask\" must be as long as \"expected\""};
    const std::int64_t pairs = number(A::Pairs).value.value_or(5000);
    if (pairs < 1 || pairs > maxPairs)
        return {"Pairs must be 1 to " + std::to_string(maxPairs)};

    const auto encrypt = std::make_shared<const GroupCall>(graph, placed, types, cipher);
    const auto back = std::make_shared<const GroupCall>(graph, placed, types, undo);
    for (const auto& [call, group] : {std::pair(encrypt, cipher), std::pair(back, undo)})
        if (!call->error().empty())
            return {"\"" + nameOf(graph, group) + "\": " + call->error()};
    const std::int64_t seed = number(A::Seed).value.value_or(1);
    key = std::to_string(linear) + " " + std::to_string(pairs) + " " + std::to_string(seed) + " " + std::to_string(plaintext) + " "
          + std::to_string(ciphertext) + " " + std::to_string(undoInput) + " " + std::to_string(undoKey) + " " + std::to_string(undoOutput) + "\n"
          + hexText(mask) + " " + hexText(inBits) + " " + hexText(outBits) + " " + hexText(check) + " " + hexText(now) + "\n" + texts.key() + key
          + "\n" + encrypt->key() + "\n" + back->key();
    const std::optional<Fit> keyFit = fitOf(in2, undoKey);
    const std::optional<Fit> inputFit = fitOf(in2, undoInput);
    for (const int port : {undoKey, undoInput})
        if (!(port == undoKey ? keyFit : inputFit))
            return {"\"" + in2.inputs()[port].shownName() + "\" of \"" + nameOf(graph, undo) + "\" is a state: connect one, so its shape is known"};
    const ValueType plainType = in.inputs()[plaintext].type;
    const std::string cipherName = nameOf(graph, cipher);
    const std::string undoName = nameOf(graph, undo);
    const std::string undoOutputName = out2.outputs()[undoOutput].shownName();
    const ValueType cipherType = out.outputs()[ciphertext].type;
    const ValueType resultType = out2.outputs()[undoOutput].type;
    const std::int64_t texts2 = linear ? pairs : pairs * 2;  // số bản rõ cần mã hóa
    const std::int64_t candidates = std::int64_t{1} << bits.size();
    std::vector<std::size_t> hidden;  // các bit khóa không đoán
    for (std::size_t i = 0; i < mask.size() * 8; ++i)
        if ((mask[i / 8] & (0x80 >> i % 8)) == 0)
            hidden.push_back(i);

    const auto run = [=](GroupTestProgress& progress) {
        std::mutex guard;
        std::string error;
        const auto fail = [&](const std::string& reason) {
            const std::lock_guard lock(guard);
            if (error.empty())
                error = reason;
            return false;
        };
        // Mã hóa: bản rõ ngẫu nhiên, với vi sai thì cặp thứ hai XOR thêm hiệu.
        std::vector<Bytes> plains(static_cast<std::size_t>(texts2));
        std::vector<SharedBytes> ciphers(static_cast<std::size_t>(texts2));
        inParallel(texts2, progress.repeat, [&](std::int64_t i) {
            std::mt19937_64 random = testRandom(seed, linear ? i : i / 2);
            std::vector<SharedBytes> given = fixed;
            given[static_cast<std::size_t>(plaintext)] = texts.make(TestData::Fill::Random, random);
            if (!linear && i % 2 == 1) {
                Bytes data = *given[static_cast<std::size_t>(plaintext)];
                for (std::size_t b = 0; b < size; ++b)
                    data[data.size() - size + b] ^= inBits[b];
                given[static_cast<std::size_t>(plaintext)] = share(std::move(data));
            }
            plains[static_cast<std::size_t>(i)] = plain(plainType, given[static_cast<std::size_t>(plaintext)]);
            const RepeatResult result = encrypt->run(given, progress.repeat);
            ++progress.done;
            if (progress.repeat.cancel)
                return false;
            if (!result.error.empty() || result.states[static_cast<std::size_t>(ciphertext)] != OutputState::Ready)
                return fail("\"" + cipherName + "\" failed: " + (result.error.empty() ? "no result" : result.error));
            ciphers[static_cast<std::size_t>(i)] = share(result.values[static_cast<std::size_t>(ciphertext)]);
            return true;
        });
        if (!error.empty() || progress.repeat.cancel)
            return GroupTestResult{error};

        // Giả thiết của phương pháp: phần được kiểm chỉ phụ thuộc vào các bit khóa được đoán. Đổi các bit không đoán
        // trên vài bản mã (hoặc cặp) thì kết quả kiểm của từng bản mã phải giữ nguyên.
        if (!hidden.empty()) {
            const std::int64_t probes = std::min<std::int64_t>(texts2, 128);
            std::mt19937_64 random = testRandom(seed, -1);
            std::vector<int> first;
            for (int fill = 0; fill < 3; ++fill) {
                Bytes guess(mask.size(), 0);
                if (fill > 0)
                    for (const std::size_t at : hidden)
                        if ((random() & 1) != 0)
                            guess[at / 8] = static_cast<std::uint8_t>(guess[at / 8] | (0x80 >> at % 8));
                std::vector<SharedBytes> given = fixed2;
                if (std::string reason = keyFit->make(guess, given[static_cast<std::size_t>(undoKey)]); !reason.empty())
                    return GroupTestResult{reason};
                std::vector<int> outcome;
                Bytes before;
                for (std::int64_t i = 0; i < probes; ++i) {
                    if (std::string reason = inputFit->make(plain(cipherType, ciphers[static_cast<std::size_t>(i)]), given[static_cast<std::size_t>(undoInput)]);
                        !reason.empty())
                        return GroupTestResult{reason};
                    const RepeatResult result = back->run(given, progress.repeat);
                    if (progress.repeat.cancel)
                        return GroupTestResult{};
                    if (!result.error.empty() || result.states[static_cast<std::size_t>(undoOutput)] != OutputState::Ready)
                        return GroupTestResult{"\"" + undoName + "\" failed: " + (result.error.empty() ? "no result" : result.error)};
                    const Bytes value = plain(resultType, share(result.values[static_cast<std::size_t>(undoOutput)]));
                    if (value.size() != outBits.size())
                        return GroupTestResult{"Type \"" + std::string(outName) + "\" of " + byteCount(value.size()) + ", as long as \"" + undoOutputName + "\""};
                    if (linear) {
                        outcome.push_back(parity(value, 0, outBits));
                    } else if (i % 2 == 0) {
                        before = value;
                    } else {
                        bool same = true;
                        for (std::size_t b = 0; b < value.size(); ++b)
                            same = same && ((before[b] ^ value[b]) & check[b]) == (outBits[b] & check[b]);
                        outcome.push_back(same ? 1 : 0);
                    }
                }
                if (fill == 0)
                    first = std::move(outcome);
                else if (outcome != first)
                    return GroupTestResult{"The checked bits of \"" + undoOutputName + "\" also depend on key bits that \"key bits\" does not guess, "
                                           "so the ranking would be wrong. Guess those bits too, or check fewer bits"};
            }
        }

        // Mỗi khóa đoán: lùi một vòng mọi bản mã rồi chấm điểm.
        std::vector<double> scores(static_cast<std::size_t>(candidates));
        std::vector<Bytes> guesses(static_cast<std::size_t>(candidates));
        inParallel(candidates, progress.repeat, [&](std::int64_t c) {
            Bytes guess(mask.size(), 0);  // bit không đoán bằng 0: node không được biết khóa thật
            for (std::size_t b = 0; b < bits.size(); ++b) {
                const std::size_t at = bits[b];
                const bool one = (c >> (bits.size() - 1 - b) & 1) != 0;
                guess[at / 8] = static_cast<std::uint8_t>(one ? guess[at / 8] | (0x80 >> at % 8) : guess[at / 8] & ~(0x80 >> at % 8));
            }
            std::vector<SharedBytes> given = fixed2;
            if (std::string reason = keyFit->make(guess, given[static_cast<std::size_t>(undoKey)]); !reason.empty())
                return fail(reason);
            guesses[static_cast<std::size_t>(c)] = std::move(guess);
            std::int64_t hits = 0;
            Bytes before;
            for (std::int64_t i = 0; i < texts2; ++i) {
                if (std::string reason = inputFit->make(plain(cipherType, ciphers[static_cast<std::size_t>(i)]), given[static_cast<std::size_t>(undoInput)]);
                    !reason.empty())
                    return fail(reason);
                const RepeatResult result = back->run(given, progress.repeat);
                if (progress.repeat.cancel)
                    return false;
                if (!result.error.empty() || result.states[static_cast<std::size_t>(undoOutput)] != OutputState::Ready)
                    return fail("\"" + undoName + "\" failed: " + (result.error.empty() ? "no result" : result.error));
                const Bytes value = plain(resultType, share(result.values[static_cast<std::size_t>(undoOutput)]));
                if (value.size() != outBits.size())
                    return fail("Type \"" + std::string(outName) + "\" of " + byteCount(value.size()) + ", as long as \"" + undoOutputName + "\"");
                if (linear) {
                    hits += parity(plains[static_cast<std::size_t>(i)], plains[static_cast<std::size_t>(i)].size() - size, inBits) == parity(value, 0, outBits) ? 1 : 0;
                } else if (i % 2 == 0) {
                    before = value;
                } else {
                    bool same = true;
                    for (std::size_t b = 0; b < value.size(); ++b)
                        same = same && ((before[b] ^ value[b]) & check[b]) == (outBits[b] & check[b]);
                    hits += same ? 1 : 0;
                }
            }
            progress.done += texts2;
            const double share = static_cast<double>(hits) / static_cast<double>(pairs);
            scores[static_cast<std::size_t>(c)] = linear ? std::abs(share - 0.5) : share;
            return true;
        });
        if (!error.empty() || progress.repeat.cancel)
            return GroupTestResult{error};

        const auto ranking = std::make_shared<KeyRanking>();
        for (std::int64_t c = 0; c < candidates; ++c)
            ranking->keys.emplace_back(guesses[static_cast<std::size_t>(c)], scores[static_cast<std::size_t>(c)]);
        std::stable_sort(ranking->keys.begin(), ranking->keys.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
        const auto picked = [&](const Bytes& value) {
            Bytes masked = value;
            for (std::size_t b = 0; b < masked.size(); ++b)
                masked[b] &= mask[b];
            return masked;
        };
        if (now.size() == mask.size())
            for (std::size_t r = 0; r < ranking->keys.size(); ++r)
                if (picked(ranking->keys[r].first) == picked(now))
                    ranking->realRank = static_cast<int>(r) + 1;
        std::string report = std::string(linear ? "Linear" : "Differential") + " attack, " + std::to_string(pairs) + (linear ? " known plaintexts, " : " pairs, ")
                             + std::to_string(candidates) + " guesses for the bits " + hexText(mask) + "\nrank  key  " + (linear ? "|bias|" : "right pairs") + "\n";
        for (std::size_t r = 0; r < std::min<std::size_t>(ranking->keys.size(), 20); ++r) {
            char line[64];
            std::snprintf(line, sizeof line, "%4zu  %s  %.4f%s\n", r + 1, hexText(picked(ranking->keys[r].first)).c_str(), ranking->keys[r].second,
                          static_cast<int>(r) + 1 == ranking->realRank ? "  <- the key now connected" : "");
            report += line;
        }
        const Bytes best = picked(ranking->keys[0].first);
        // Các khóa cùng điểm thì thứ tự giữa chúng không có nghĩa.
        const auto tied = [&](std::size_t r) {
            std::size_t from = r;
            std::size_t to = r;
            while (from > 0 && ranking->keys[from - 1].second == ranking->keys[r].second)
                --from;
            while (to + 1 < ranking->keys.size() && ranking->keys[to + 1].second == ranking->keys[r].second)
                ++to;
            return std::pair(from + 1, to + 1);
        };
        std::string status = "Best guess " + hexText(best);
        if (const auto [from, to] = tied(0); to > 1)
            status += ", tied with " + std::to_string(to - 1) + (to == 2 ? " other key" : " other keys");
        if (ranking->realRank > 0) {
            const auto [from, to] = tied(static_cast<std::size_t>(ranking->realRank) - 1);
            status += from == to ? (from == 1 ? ", the key now connected" : ", the key now connected is ranked " + std::to_string(from))
                                 : ", the key now connected shares ranks " + std::to_string(from) + " to " + std::to_string(to);
        }
        return GroupTestResult{"", status, {best, toBytes(report)}, nullptr, nullptr, nullptr, ranking};
    };
    return {"", key, texts2 * (candidates + 1), run};
}


constexpr std::int64_t maxIntegralInputs = std::int64_t{1} << 16;

// Phần tử thứ i, rộng `bits` bit, đếm từ bit cao của byte đầu. Phần tử có thể nằm vắt qua hai byte.
unsigned elementAt(const Bytes& data, std::size_t at, int bits, std::size_t i)
{
    unsigned value = 0;
    for (std::size_t bit = i * static_cast<std::size_t>(bits), end = bit + static_cast<std::size_t>(bits); bit < end; ++bit)
        value = value << 1 | (data[at + bit / 8] >> (7 - bit % 8) & 1U);
    return value;
}

void setElement(Bytes& data, std::size_t at, int bits, std::size_t i, unsigned value)
{
    for (int b = 0; b < bits; ++b) {
        const std::size_t bit = i * static_cast<std::size_t>(bits) + static_cast<std::size_t>(b);
        const auto one = static_cast<std::uint8_t>(0x80 >> bit % 8);
        std::uint8_t& byte = data[at + bit / 8];
        byte = static_cast<std::uint8_t>((value >> (bits - 1 - b) & 1U) != 0 ? byte | one : byte & ~one);
    }
}

GroupTestRun testIntegral(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, const GroupTestNode& node)
{
    using I = IntegralTestNode;
    const auto number = [&](int i) -> const Number& { return node.numbers()[i]; };
    const auto group = static_cast<NodeId>(*number(I::Group).value);
    constexpr int sizes[] = {1, 2, 3, 4, 5, 6, 7, 8, 16};
    const int bits = sizes[node.choices()[0].selected];
    const Measure m = measure(graph, placed, types, group, number(I::Input), number(I::Output));
    if (!m.error.empty())
        return {m.error};
    if (m.size * 8 % static_cast<std::size_t>(bits) != 0)
        return {"\"" + m.inputName + "\" has " + std::to_string(m.size * 8) + " bits, not a whole number of elements of " + std::to_string(bits) + " bits"};
    const std::size_t elements = m.size * 8 / static_cast<std::size_t>(bits);
    std::vector<std::size_t> active;
    std::string text = toString(node.inputValue(I::Active));
    for (char& c : text)
        if (c == ',')
            c = ' ';
    std::istringstream words(text);
    for (std::string word; words >> word;) {
        std::size_t used = 0;
        long long position = -1;
        try {
            position = std::stoll(word, &used);
        } catch (const std::exception&) {
            used = 0;
        }
        if (used != word.size())
            return {"\"" + word + "\" is not a position"};
        if (position < 0 || static_cast<std::size_t>(position) >= elements)
            return {"Position " + word + " is outside 0 to " + std::to_string(elements - 1) + ": \"" + m.inputName + "\" has " + std::to_string(elements)
                    + " elements of " + std::to_string(bits) + " bits"};
        if (std::find(active.begin(), active.end(), static_cast<std::size_t>(position)) != active.end())
            return {"Position " + word + " is used more than once"};
        active.push_back(static_cast<std::size_t>(position));
    }
    if (active.empty())
        return {"Type the active elements, such as 0 or 0 5 10 15"};
    if (active.size() * static_cast<std::size_t>(bits) > 16)
        return {"At most 16 active bits, so at most " + std::to_string(16 / bits) + " active elements of " + std::to_string(bits) + " bits"};
    const std::int64_t inputs = std::int64_t{1} << (active.size() * static_cast<std::size_t>(bits));
    // Một phần tử ra balanced do tình cờ với xác suất 2^-bits, nên chạy nhiều lần với phần cố định và khóa khác nhau,
    // đủ để cơ hội tình cờ dưới 2^-16. Lần đầu giữ giá trị đang nối của các input khác, các lần sau lấy ngẫu nhiên.
    const int trials = (16 + bits - 1) / bits;
    // Các input khác giữ giá trị đang nối.
    std::vector<SharedBytes> fixed(maxGroupPorts);
    std::string key = std::to_string(bits) + " " + std::to_string(number(I::Seed).value.value_or(1)) + " " + text + "\n" + m.key;
    for (const auto& [port, data] : m.made) {
        if (port == m.input)
            continue;
        const SharedBytes& value = m.now[static_cast<std::size_t>(port)];
        if (value->empty())
            return {"Connect a value to \"" + graph.nodes().at(endOf(graph, placed, group, GroupRole::Inputs))->inputs()[port].shownName() + "\" of the group"};
        fixed[static_cast<std::size_t>(port)] = value;
        key += "\n" + hexText(*value);
    }
    const std::int64_t seed = number(I::Seed).value.value_or(1);

    const auto run = [=](GroupTestProgress& progress) {
        std::mutex guard;
        std::string error;
        std::size_t rounds = 0;
        std::vector<std::vector<Bytes>> outputs(static_cast<std::size_t>(inputs * trials));  // [lần * inputs + input]
        // Mỗi lần: phần không active là một giá trị ngẫu nhiên cố định, và các input khác.
        std::vector<SharedBytes> bases;
        std::vector<std::vector<SharedBytes>> others;
        for (int t = 0; t < trials; ++t) {
            std::mt19937_64 random = testRandom(seed, t);
            bases.push_back(m.made.at(m.input).make(TestData::Fill::Random, random));
            others.push_back(fixed);
            if (t > 0)
                for (const auto& [port, data] : m.made)
                    if (port != m.input)
                        others.back()[static_cast<std::size_t>(port)] = data.make(TestData::Fill::Random, random);
        }
        inParallel(inputs * trials, progress.repeat, [&](std::int64_t job) {
            const std::int64_t i = job % inputs;
            const auto t = static_cast<std::size_t>(job / inputs);
            std::vector<SharedBytes> given = others[t];
            Bytes data = *bases[t];
            const std::size_t at = data.size() - m.size;
            for (std::size_t a = 0; a < active.size(); ++a)
                setElement(data, at, bits, active[a], static_cast<unsigned>(i >> (bits * static_cast<int>(active.size() - 1 - a))) & ((1U << bits) - 1));
            given[static_cast<std::size_t>(m.input)] = share(std::move(data));
            std::vector<Bytes> values;
            const std::string reason = readRounds(m.call->run(given, progress.repeat, maxMeasuredRounds), m.column, values);
            ++progress.done;
            const std::lock_guard lock(guard);
            if (progress.repeat.cancel)
                return false;
            if (!reason.empty()) {
                if (error.empty())
                    error = reason;
                return false;
            }
            outputs[static_cast<std::size_t>(job)] = std::move(values);
            return true;
        });
        if (!error.empty() || progress.repeat.cancel)
            return GroupTestResult{error};
        rounds = outputs[0].size();
        const std::size_t size = outputs[0][0].size();
        for (const std::vector<Bytes>& values : outputs) {
            rounds = std::min(rounds, values.size());
            for (const Bytes& value : values)
                if (value.size() != size)
                    return GroupTestResult{"\"" + m.outputName + "\" does not always have the same length"};
        }
        if (size * 8 % static_cast<std::size_t>(bits) != 0)
            return GroupTestResult{"\"" + m.outputName + "\" has " + std::to_string(size * 8) + " bits, not a whole number of elements of " + std::to_string(bits) + " bits"};
        const std::size_t count = size * 8 / static_cast<std::size_t>(bits);
        const auto found = std::make_shared<Integral>(Integral{inputs});
        int lastBalanced = 0;
        std::string report = std::to_string(inputs) + " inputs: element" + (active.size() == 1 ? " " : "s ") + text + " of \"" + m.inputName
                             + "\" take every value, the rest stays the same. Each letter is one element of \"" + m.outputName + "\" ("
                             + std::to_string(bits) + " bits):\nC constant, A all values, B balanced (XOR of all is 0), ? unknown\n"
                             + "Each letter holds in " + std::to_string(trials) + " runs with other constants and keys, so a B by chance has probability 2^-"
                             + std::to_string(bits * trials) + "\n\n";
        for (std::size_t r = 0; r < rounds; ++r) {
            std::vector<Integral::Kind> kinds;
            int balanced = 0;
            for (std::size_t e = 0; e < count; ++e) {
                // Tính chất của phần tử trong một lần chạy.
                const auto kindIn = [&](std::size_t t) {
                    std::vector<std::int64_t> seen(std::size_t{1} << bits);
                    unsigned sum = 0;
                    for (std::size_t i = 0; i < static_cast<std::size_t>(inputs); ++i) {
                        const unsigned value = elementAt(outputs[t * static_cast<std::size_t>(inputs) + i][r], 0, bits, e);
                        ++seen[value];
                        sum ^= value;
                    }
                    const std::int64_t all = inputs;
                    if (std::find(seen.begin(), seen.end(), all) != seen.end())
                        return Integral::Kind::Constant;
                    if (all % static_cast<std::int64_t>(seen.size()) == 0
                        && std::all_of(seen.begin(), seen.end(), [&](std::int64_t n) { return n == all / static_cast<std::int64_t>(seen.size()); }))
                        return Integral::Kind::All;
                    return sum == 0 ? Integral::Kind::Balanced : Integral::Kind::Unknown;
                };
                // Mọi lần cùng một tính chất thì giữ, khác nhau thì chỉ còn balanced, một lần không có thì không có.
                Integral::Kind kind = kindIn(0);
                for (std::size_t t = 1; t < static_cast<std::size_t>(trials) && kind != Integral::Kind::Unknown; ++t) {
                    const Integral::Kind next = kindIn(t);
                    kind = next == Integral::Kind::Unknown ? next : next == kind ? kind : Integral::Kind::Balanced;
                }
                balanced += kind != Integral::Kind::Unknown ? 1 : 0;
                kinds.push_back(kind);
            }
            if (balanced > 0)
                lastBalanced = static_cast<int>(r) + 1;
            report += "round " + std::to_string(r + 1) + "  ";
            for (const Integral::Kind kind : kinds)
                report += static_cast<char>(kind);
            report += "  " + std::to_string(balanced) + " of " + std::to_string(count) + " balanced\n";
            found->rounds.push_back(std::move(kinds));
        }
        const auto all = [&](std::size_t r) {
            return std::none_of(found->rounds[r].begin(), found->rounds[r].end(), [](Integral::Kind k) { return k == Integral::Kind::Unknown; });
        };
        std::string status;
        if (lastBalanced == 0)
            status = "No balanced elements";
        else if (rounds == 1)
            status = all(0) ? "Every element is balanced" : "Some elements are balanced";
        else
            status = (all(static_cast<std::size_t>(lastBalanced) - 1) ? "Every element balanced after round " : "Some elements balanced after round ")
                     + std::to_string(lastBalanced) + (lastBalanced == static_cast<int>(rounds) ? ", the last one measured" : "");
        return GroupTestResult{"", status, {toBytes(report), toBytes(std::to_string(lastBalanced))}, nullptr, nullptr, nullptr, nullptr, found};
    };
    return {"", key, inputs * trials, run};
}


constexpr int maxWords = 20;

// Một lớp của vòng, theo phần tử của state.
struct Layer {
    enum class Kind { Sbox, Move, Mix } kind;
    std::vector<int> from{};                  // Move: phần tử i lấy từ phần tử from[i]
    std::vector<std::vector<int>> columns{};  // Mix: các phần tử của từng cột
    int differential = 0;                     // Mix: branch number
    int linear = 0;
};

std::string factValue(const Node& node, const char* name)
{
    for (const TableNode::Fact& fact : dynamic_cast<const TableNode&>(node).facts())
        if (fact.name == name)
            return fact.value;
    return {};
}

// Chạy riêng một node của vòng với từng state cho trước (chỉ phần dữ liệu) ở input `port`; các input khác giữ giá trị đang có trong sơ đồ.
std::string probeNode(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, NodeId id, int port, int output,
                      const StateShape& shape, const std::vector<Bytes>& states, std::vector<Bytes>& results)
{
    Graph probe;
    std::vector<ProjectNode> nodes;
    const NodeId copy = *copyNodes(graph, placed, {id}, false, probe, nodes, 0, 0, types).begin();
    const Node& original = *graph.nodes().at(id);
    for (int i = 0; i < static_cast<int>(original.inputs().size()); ++i)
        if (i != port && original.inputs()[i].visible && graph.linkTo(id, i) != nullptr) {
            // Ô nhập của bản sao chưa nối dây nên chỉ nhận dữ liệu, không nhận phần ghi hình dạng của state.
            const bool state = original.inputs()[i].type == ValueType::State && probe.find(copy)->inputs()[i].type != ValueType::State;
            probe.find(copy)->setLocal(i, state ? stateData(original.inputValue(i)) : original.inputValue(i));
        }
    int stateType = -1;
    for (int i = 0; i < static_cast<int>(types.size()); ++i)
        if (types[static_cast<std::size_t>(i)].name == "State")
            stateType = i;
    const NodeId source = probe.add(types[static_cast<std::size_t>(stateType)].make());
    nodes.push_back({source, stateType, 0, 0});
    Node& state = *probe.find(source);
    constexpr int sizes[] = {1, 4, 8, 16, 32, 64};
    state.setChoice(0, shape.matrix ? 1 : 0);
    state.setChoice(1, static_cast<int>(std::find(std::begin(sizes), std::end(sizes), shape.bits) - std::begin(sizes)));
    state.setChoice(2, shape.little ? 1 : 0);
    state.setChoice(3, shape.byColumns ? 1 : 0);
    state.setNumber(0, shape.rows);
    state.setNumber(1, shape.rows);
    state.setNumber(2, shape.cols);
    state.setLocal(0, states[0]);
    if (!probe.connect(source, 0, copy, port))
        return "Cannot follow the state through \"" + nameOf(graph, id) + "\"";
    results.clear();
    for (const Bytes& data : states) {
        state.setLocal(0, data);
        // Node chạy ở nền (như Function) thì chờ tới khi xong.
        for (int wait = 0; wait < 5000; ++wait) {
            evaluateGroups(probe, nodes, types);
            if (!probe.find(copy)->busy())
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const Node& moved = *probe.find(copy);
        if (!moved.error().empty())
            return "\"" + nameOf(graph, id) + "\": " + moved.error();
        const Bytes out = stateData(moved.outputValue(output));
        if (moved.outputState(output) != OutputState::Ready || out.size() != shape.bytes())
            return "\"" + nameOf(graph, id) + "\" gives no state of the same shape";
        results.push_back(out);  // chỉ phần dữ liệu, không có phần ghi hình dạng
    }
    return {};
}

// Một node không phải S-box hay Matrix: thử xem nó chỉ dời phần tử và cộng thêm một giá trị không phụ thuộc state không,
// tức g(x) = f(x) ^ f(0) đưa phần tử from[i] tới chỗ i. Cộng khóa là trường hợp from[i] = i. Không phải thì trả về lỗi.
std::string probeMoves(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, NodeId id, int port, int output,
                       const StateShape& shape, std::vector<int>& from)
{
    const int words = shape.size();
    const std::uint64_t full = shape.bits == 64 ? ~std::uint64_t{0} : (std::uint64_t{1} << shape.bits) - 1;
    // Với mỗi bit j của chỉ số, hai state: phần tử i mang bit j của i, và phần tử i mang phần bù của nó. Phần tử 1 bit cũng đọc được.
    int indexBits = 0;
    while ((1 << indexBits) < words)
        ++indexBits;
    std::vector<Bytes> states(static_cast<std::size_t>(1 + 2 * indexBits + 3), Bytes(shape.bytes()));
    for (int j = 0; j < indexBits; ++j)
        for (int i = 0; i < words; ++i) {
            const std::uint64_t bit = static_cast<std::uint64_t>(i >> j & 1);
            setStateElement(shape, states[static_cast<std::size_t>(1 + 2 * j)], i, bit);
            setStateElement(shape, states[static_cast<std::size_t>(2 + 2 * j)], i, bit ^ 1);
        }
    std::mt19937_64 random(0x5eed);
    const std::size_t firstRandom = static_cast<std::size_t>(1 + 2 * indexBits);
    for (std::size_t k = firstRandom; k < states.size(); ++k)
        for (int i = 0; i < words; ++i)
            setStateElement(shape, states[k], i, random() & full);
    std::vector<Bytes> results;
    if (std::string error = probeNode(graph, placed, types, id, port, output, shape, states, results); !error.empty())
        return error;
    const auto moved = [&](std::size_t k, int i) { return stateElement(shape, results[k], i) ^ stateElement(shape, results[0], i); };
    from.assign(static_cast<std::size_t>(words), 0);
    for (int i = 0; i < words; ++i)
        for (int j = 0; j < indexBits; ++j) {
            const std::uint64_t bit = moved(static_cast<std::size_t>(1 + 2 * j), i), other = moved(static_cast<std::size_t>(2 + 2 * j), i);
            if (bit > 1 || (bit ^ other) != 1 || from[static_cast<std::size_t>(i)] < 0)
                from[static_cast<std::size_t>(i)] = -1;
            else
                from[static_cast<std::size_t>(i)] |= static_cast<int>(bit) << j;
        }
    for (int& f : from)
        if (f >= words)
            f = -1;
    bool moves = std::find(from.begin(), from.end(), -1) == from.end();
    for (std::size_t k = firstRandom; k < states.size() && moves; ++k)
        for (int i = 0; i < words && moves; ++i)
            moves = moved(k, i) == stateElement(shape, states[k], from[static_cast<std::size_t>(i)]);
    if (!moves)
        return "\"" + nameOf(graph, id) + "\" does more than move whole elements and add a value. This count reads S-box, Matrix, and layers that "
               "only move elements or add a value such as a key";
    return {};
}

// Số S-box hoạt động ít nhất sau từng vòng. Mỗi trạng thái là một tập phần tử đang hoạt động.
std::vector<int> fewestActive(const std::vector<Layer>& layers, int words, std::int64_t rounds, bool linear, const RepeatProgress& progress)
{
    constexpr int none = 1 << 29;
    const std::size_t count = std::size_t{1} << words;
    std::vector<int> f(count, 0);
    f[0] = none;  // input khác 0
    std::vector<int> result;
    for (std::int64_t r = 0; r < rounds && !progress.cancel; ++r) {
        for (const Layer& layer : layers) {
            std::vector<int> g(count, none);
            if (layer.kind == Layer::Kind::Sbox) {
                for (std::size_t p = 0; p < count; ++p)
                    g[p] = f[p] >= none ? none : f[p] + std::popcount(p);
            } else if (layer.kind == Layer::Kind::Move) {
                for (std::size_t p = 0; p < count; ++p) {
                    std::size_t q = 0;
                    for (int i = 0; i < words; ++i)
                        q |= (p >> layer.from[static_cast<std::size_t>(i)] & 1) << i;
                    g[q] = std::min(g[q], f[p]);
                }
            } else {
                g = f;
                const int branch = linear ? layer.linear : layer.differential;
                for (const std::vector<int>& column : layer.columns) {
                    std::size_t mask = 0;
                    for (const int i : column)
                        mask |= std::size_t{1} << i;
                    const auto weight = [&](std::size_t p) { return std::popcount(p & mask); };
                    std::vector<int> h(count, none);
                    for (std::size_t p = 0; p < count; ++p) {
                        if (g[p] >= none)
                            continue;
                        const int a = weight(p);
                        // Mọi cách chọn phần tử hoạt động ở cột ra.
                        for (std::size_t sub = mask;; sub = (sub - 1) & mask) {
                            const int b = std::popcount(sub);
                            if ((a == 0 && b == 0) || (a > 0 && b > 0 && a + b >= branch)) {
                                const std::size_t q = (p & ~mask) | sub;
                                h[q] = std::min(h[q], g[p]);
                            }
                            if (sub == 0)
                                break;
                        }
                    }
                    g = std::move(h);
                }
            }
            f = std::move(g);
        }
        result.push_back(*std::min_element(f.begin() + 1, f.end()));
    }
    return result;
}

// Bảng số S-box hoạt động theo vòng, thêm vào report; trả về dòng trạng thái. probability, correlation: log2 lớn nhất qua một S-box.
std::string activeReport(const std::vector<int>& differential, const std::vector<int>& linear, double probability, double correlation, int stateBits,
                         std::int64_t rounds, std::string& report)
{
    report += "round  differential  max probability  linear  max correlation\n";
    for (std::size_t r = 0; r < differential.size(); ++r) {
        char line[96];
        std::snprintf(line, sizeof line, "%5zu  %12d  %15s  %6d  %15s\n", r + 1, differential[r],
                      ("2^" + std::to_string(static_cast<int>(std::lround(differential[r] * probability)))).c_str(), linear[r],
                      ("2^" + std::to_string(static_cast<int>(std::lround(linear[r] * correlation)))).c_str());
        report += line;
    }
    // Cần bao nhiêu vòng để mọi đường đi khó hơn dò hết các khối: p dưới 2^-n, và với tuyến tính, tương quan bình phương dưới 2^-n
    // (cần khoảng 1/c^2 bản rõ). n là số bit của state.
    const double block = static_cast<double>(stateBits);
    const auto enough = [&](const std::vector<int>& active, double log2Each) {
        for (std::size_t r = 0; r < active.size(); ++r)
            if (active[r] * log2Each < -block)
                return static_cast<int>(r) + 1;
        return 0;
    };
    const int safeDifferential = enough(differential, probability);
    const int safeLinear = enough(linear, 2 * correlation);
    const auto roundsText = [&](int r) {
        return r > 0 ? "from round " + std::to_string(r) : "not within the " + std::to_string(rounds) + (rounds == 1 ? " round" : " rounds") + " counted";
    };
    const std::string blockText = "2^-" + std::to_string(stateBits);
    report += "\nEvery differential trail has p below " + blockText + " (the state size) " + roundsText(safeDifferential)
              + ".\nEvery linear trail has correlation squared below " + blockText + " " + roundsText(safeLinear) + ".\n";
    const int last = differential.back();
    return "At least " + std::to_string(last) + " active S-boxes in " + std::to_string(rounds) + (rounds == 1 ? " round" : " rounds")
           + ", so a differential trail has p at most 2^" + std::to_string(static_cast<int>(std::lround(last * probability)))
           + (safeDifferential > 0 ? ", below " + blockText + " from round " + std::to_string(safeDifferential) : "");
}

// Mỗi node của vòng, với input nhận state và output đưa state đi tiếp.
struct RoundStep {
    NodeId id;
    int input;
    int output;
};

// Một node không phải S-box, đọc theo từng bit: g(x) = f(x) ^ f(0) phải tuyến tính trên GF(2). columns[i] là g của bit đơn vị i.
// Bit i là bit i % b (tính từ bit thấp) của phần tử i / b.
std::string probeLinear(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, NodeId id, int port, int output,
                        const StateShape& shape, std::vector<TrailBits>& columns)
{
    const int width = shape.bits;
    const int n = shape.size() * width;
    const auto toBits = [&](const Bytes& data) {
        TrailBits bits{};
        for (int i = 0; i < n; ++i)
            if ((stateElement(shape, data, i / width) >> (i % width) & 1) != 0)
                bits[static_cast<std::size_t>(i / 64)] |= std::uint64_t{1} << (i % 64);
        return bits;
    };
    constexpr int checks = 3;
    std::vector<Bytes> states(static_cast<std::size_t>(1 + n + checks), Bytes(shape.bytes()));
    for (int i = 0; i < n; ++i)
        setStateElement(shape, states[static_cast<std::size_t>(1 + i)], i / width, std::uint64_t{1} << (i % width));
    std::mt19937_64 random(0x5eed);
    const std::uint64_t full = width == 64 ? ~std::uint64_t{0} : (std::uint64_t{1} << width) - 1;
    for (int k = 0; k < checks; ++k)
        for (int e = 0; e < shape.size(); ++e)
            setStateElement(shape, states[static_cast<std::size_t>(1 + n + k)], e, random() & full);
    std::vector<Bytes> results;
    if (std::string error = probeNode(graph, placed, types, id, port, output, shape, states, results); !error.empty())
        return error;
    const TrailBits zero = toBits(results[0]);
    const auto moved = [&](std::size_t k) {
        TrailBits bits = toBits(results[k]);
        bits[0] ^= zero[0];
        bits[1] ^= zero[1];
        return bits;
    };
    columns.clear();
    for (int i = 0; i < n; ++i)
        columns.push_back(moved(static_cast<std::size_t>(1 + i)));
    for (int k = 0; k < checks; ++k) {
        const TrailBits in = toBits(states[static_cast<std::size_t>(1 + n + k)]);
        TrailBits sum{};
        for (int i = 0; i < n; ++i)
            if ((in[static_cast<std::size_t>(i / 64)] >> (i % 64) & 1) != 0) {
                sum[0] ^= columns[static_cast<std::size_t>(i)][0];
                sum[1] ^= columns[static_cast<std::size_t>(i)][1];
            }
        if (sum != moved(static_cast<std::size_t>(1 + n + k)))
            return "\"" + nameOf(graph, id) + "\" is not linear over bits (plus a constant such as a key). Counting bit by bit reads one S-box layer "
                   "and layers that are linear over bits, such as bit permutations, Matrix and XOR with a key";
    }
    return {};
}

// Active S-boxes theo từng bit: một lớp S-box, các node khác ghép thành một ma trận nhị phân.
GroupTestRun countBits(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, const std::vector<RoundStep>& chain,
                       const StateShape& shape, std::int64_t rounds)
{
    const int n = shape.size() * shape.bits;
    BitRound round{{}, shape.size(), {}};
    for (int i = 0; i < n; ++i) {
        TrailBits unit{};
        unit[static_cast<std::size_t>(i / 64)] = std::uint64_t{1} << (i % 64);
        round.columns.push_back(unit);
    }
    std::string sboxName;
    std::string key = "bits " + std::to_string(rounds) + " " + shape.text() + (shape.byColumns ? "c" : "") + (shape.little ? "l" : "");
    for (const auto& [id, input, out] : chain) {
        const Node& box = *graph.nodes().at(id);
        const std::string name = nameOf(graph, id);
        if (box.bypassed())
            continue;
        if (box.title() == "S-box") {
            if (!sboxName.empty())
                return {"\"" + sboxName + "\" and \"" + name + "\" are both S-box layers. Counting bit by bit reads rounds with one S-box layer"};
            sboxName = name;
            if (!readSbox(box.inputValue(1), round.box).empty())
                return {"\"" + name + "\" has no valid table"};
            if (box.toggles()[0].on) {
                Sbox inverse;
                if (!invertSbox(round.box, inverse).empty())
                    return {"\"" + name + "\" is not invertible"};
                round.box = inverse;
            }
            if (sboxBits(round.box) != shape.bits)
                return {"\"" + name + "\" is a " + std::to_string(sboxBits(round.box)) + " bit S-box, but the state has elements of " + std::to_string(shape.bits)
                        + " bits. Use elements as wide as the S-box"};
            Sbox inverse;
            if (!invertSbox(round.box, inverse).empty())
                return {"\"" + name + "\" is not invertible, so a nonzero difference can become zero and this count is no lower bound"};
            key += " s" + hexText(round.box);
            continue;
        }
        std::vector<TrailBits> layer;
        if (std::string error = probeLinear(graph, placed, types, id, input, out, shape, layer); !error.empty())
            return {error};
        // Ghép: các cột hiện có đi tiếp qua lớp này.
        for (TrailBits& column : round.columns) {
            TrailBits next{};
            for (int i = 0; i < n; ++i)
                if ((column[static_cast<std::size_t>(i / 64)] >> (i % 64) & 1) != 0) {
                    next[0] ^= layer[static_cast<std::size_t>(i)][0];
                    next[1] ^= layer[static_cast<std::size_t>(i)][1];
                }
            column = next;
        }
    }
    if (sboxName.empty())
        return {"The round has no S-box"};
    // Lớp trước S-box và lớp sau S-box cùng lặp lại, nên ghép chung thành lớp sau S-box: đếm S-box hoạt động không đổi.
    std::vector<TrailBits> inverse;
    if (std::string error = invertColumns(round.columns, inverse); !error.empty())
        return {error + ", so a nonzero difference can vanish and this count is no lower bound"};
    for (const TrailBits& column : round.columns)
        key += " " + std::to_string(column[0]) + "." + std::to_string(column[1]);
    const SboxFacts facts = studySbox(round.box);
    const double entries = static_cast<double>(round.box.size());
    const double probability = std::log2(facts.uniformity / entries);
    const double correlation = facts.linearity == 0 ? -1e9 : std::log2(2.0 * facts.linearity / entries);
    const auto run = [=](GroupTestProgress& progress) {
        const std::vector<int> differential = fewestActiveBits(round, rounds, false, progress.repeat, progress.done);
        const std::vector<int> linear = fewestActiveBits(round, rounds, true, progress.repeat, progress.done);
        if (progress.repeat.cancel || differential.size() != static_cast<std::size_t>(rounds) || linear.size() != differential.size())
            return GroupTestResult{};
        std::string report = "Fewest active S-boxes, searching bit by bit (branch and bound after Matsui 1994). Exact for the count;\n"
                             "probability and correlation are bounds from the largest DDT and LAT entries, real trails can be weaker.\n";
        const std::string status = activeReport(differential, linear, probability, correlation, n, rounds, report);
        return GroupTestResult{"", status, {toBytes(report), toBytes(std::to_string(differential.back()))}};
    };
    return {"", key, 2 * rounds, run};
}

GroupTestRun testActive(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, const GroupTestNode& node)
{
    const bool bitLevel = node.choices()[ActiveSboxesNode::Count].selected == ActiveSboxesNode::Bits;
    const auto group = static_cast<NodeId>(*node.numbers()[ActiveSboxesNode::Group].value);
    const RepeatPlan plan = repeatPlan(graph, placed, group);
    if (!plan.error.empty())
        return {"\"" + nameOf(graph, group) + "\": " + plan.error};
    if (!plan.on || plan.splitPort >= 0 || plan.roundsPort >= 0)
        return {"Choose a group that repeats N times, with a Previous Round node that carries the state"};
    const std::int64_t rounds = std::min<std::int64_t>(plan.rounds, maxMeasuredRounds);
    // Node Previous Round mang state của nhóm này.
    NodeId previous = 0;
    for (const ProjectNode& p : placed)
        if (p.group == group && graph.nodes().at(p.id)->title() == "Previous Round") {
            if (previous != 0)
                return {"\"" + nameOf(graph, group) + "\" has more than one Previous Round node"};
            previous = p.id;
        }
    if (previous == 0)
        return {"\"" + nameOf(graph, group) + "\" needs a Previous Round node that carries the state"};
    const auto shape = shapeOf(graph.nodes().at(previous)->outputValue(0));
    if (!shape)
        return {"Previous Round must carry a state, so the elements are known"};
    const int words = shape->size();
    if (bitLevel && words * shape->bits > maxTrailBits)
        return {"The state has " + std::to_string(words * shape->bits) + " bits, counting bit by bit works with at most " + std::to_string(maxTrailBits)};
    if (!bitLevel && words > maxWords)
        return {"The state has " + std::to_string(words) + " elements, this count works with at most " + std::to_string(maxWords)};

    // Đi ngược từ input next của Previous Round về output của nó, qua đúng một đường.
    const std::function<bool(NodeId, std::set<NodeId>&)> reaches = [&](NodeId id, std::set<NodeId>& seen) {
        if (id == previous)
            return true;
        if (!seen.insert(id).second)
            return false;
        for (const Link& link : graph.links())
            if (link.to == id && reaches(link.from, seen))
                return true;
        return false;
    };
    std::vector<RoundStep> chain;
    const Link* into = graph.linkTo(previous, PreviousRoundNode::next);
    if (into == nullptr)
        return {"Connect the end of the round to \"next\" of Previous Round"};
    int output = into->fromPort;
    for (NodeId at = into->from; at != previous;) {
        const Link* back = nullptr;
        for (int i = 0; i < static_cast<int>(graph.nodes().at(at)->inputs().size()); ++i) {
            const Link* link = graph.linkTo(at, i);
            std::set<NodeId> seen;
            if (link == nullptr || !reaches(link->from, seen))
                continue;
            if (back != nullptr)
                return {"Two inputs of \"" + nameOf(graph, at) + "\" depend on the state. This count follows one path, so it does not read Feistel or ARX rounds"};
            back = link;
        }
        if (back == nullptr)
            return {"\"" + nameOf(graph, at) + "\" does not get the state from Previous Round"};
        chain.push_back({at, back->toPort, output});
        if (chain.size() > 64)
            return {"The round is too long to read"};
        output = back->fromPort;
        at = back->from;
    }
    std::reverse(chain.begin(), chain.end());

    if (bitLevel)
        return countBits(graph, placed, types, chain, *shape, rounds);

    std::vector<Layer> layers;
    std::string key = std::to_string(rounds) + " " + shape->text() + (shape->byColumns ? "c" : "") + (shape->little ? "l" : "");
    int boxBits = 0;
    double probability = 0;  // log2 xác suất lớn nhất qua một S-box
    double correlation = 0;  // log2 tương quan lớn nhất
    for (const auto& [id, input, out] : chain) {
        const Node& n = *graph.nodes().at(id);
        const std::string type = n.title();
        const std::string name = nameOf(graph, id);
        if (n.bypassed())
            continue;
        if (type == "S-box") {
            const std::string size = factValue(n, "Size");
            if (size.empty())
                return {"\"" + name + "\" has no valid table"};
            boxBits = std::stoi(size);
            if (boxBits != shape->bits)
                return {"\"" + name + "\" is a " + size + " S-box, but the state has elements of " + std::to_string(shape->bits)
                        + " bits. Use elements as wide as the S-box"};
            // Wide trail coi S-box hoạt động luôn ra hiệu khác 0; S-box không khả nghịch có thể ra 0, khi đó số đếm không còn là chặn dưới.
            if (factValue(n, "Invertible") != "yes")
                return {"\"" + name + "\" is not invertible, so a nonzero difference can become zero and this count is no lower bound"};
            const int uniformity = std::stoi(factValue(n, "Differential uniformity"));
            const int bias = std::stoi(factValue(n, "Largest linear bias"));
            const double entries = std::ldexp(1.0, boxBits);
            probability = std::max(probability == 0 ? -1e9 : probability, std::log2(uniformity / entries));
            correlation = std::max(correlation == 0 ? -1e9 : correlation, bias == 0 ? -1e9 : std::log2(2.0 * bias / entries));
            layers.push_back({Layer::Kind::Sbox});
            key += " s" + std::to_string(uniformity) + "/" + std::to_string(bias);
        } else if (type == "Matrix") {
            const std::string differential = factValue(n, "Differential branch number");
            const std::string linear = factValue(n, "Linear branch number");
            if (differential.empty() || differential == "too large")
                return {"\"" + name + "\": " + (differential.empty() ? std::string("the matrix is not valid") : "the matrix is too large to find its branch number")};
            Layer layer{Layer::Kind::Mix, {}, {}, std::stoi(differential), std::stoi(linear)};
            const int length = shape->matrix ? shape->rows : words;
            const int columns = shape->matrix ? shape->cols : 1;
            for (int c = 0; c < columns; ++c) {
                std::vector<int> column;
                for (int r = 0; r < length; ++r)
                    column.push_back(!shape->matrix ? r : shape->byColumns ? c * shape->rows + r : r * shape->cols + c);
                layer.columns.push_back(std::move(column));
            }
            key += " m" + differential + "/" + linear;
            layers.push_back(std::move(layer));
        } else {
            if (type == "Permutation" && n.choices()[0].selected != 0)
                return {"\"" + name + "\" moves bits. This count follows whole elements, so it does not read bit permutations"};
            // Mọi node khác: thử xem nó chỉ dời phần tử và cộng một giá trị (như XOR với khóa, ShiftRows dựng bằng Function).
            Layer layer{Layer::Kind::Move};
            if (std::string error = probeMoves(graph, placed, types, id, input, out, *shape, layer.from); !error.empty())
                return {error};
            bool same = true;
            for (int i = 0; i < words; ++i)
                same = same && layer.from[static_cast<std::size_t>(i)] == i;
            if (same) {
                key += " x";  // chỉ cộng thêm một giá trị: không đổi tập phần tử hoạt động
                continue;
            }
            for (const int from : layer.from)
                key += " " + std::to_string(from);
            layers.push_back(std::move(layer));
        }
    }
    if (boxBits == 0)
        return {"The round has no S-box"};

    const auto run = [=](GroupTestProgress& progress) {
        const std::vector<int> differential = fewestActive(layers, words, rounds, false, progress.repeat);
        const std::vector<int> linear = fewestActive(layers, words, rounds, true, progress.repeat);
        progress.done = rounds;
        if (progress.repeat.cancel)
            return GroupTestResult{};
        std::string report = "Fewest active S-boxes, counting whole elements of " + std::to_string(shape->bits)
                             + " bits (a lower bound for every trail)\n";
        const std::string status = activeReport(differential, linear, probability, correlation, words * shape->bits, rounds, report);
        return GroupTestResult{"", status, {toBytes(report), toBytes(std::to_string(differential.back()))}};
    };
    return {"", key, rounds, run};
}

}  // namespace

int testedPort(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group, bool input, const Number& number)
{
    const Node& end = *graph.nodes().at(endOf(graph, placed, group, input ? GroupRole::Inputs : GroupRole::Outputs));
    const auto used = [&](std::int64_t i) { return input ? end.inputs()[static_cast<std::size_t>(i)].visible : end.outputs()[static_cast<std::size_t>(i)].visible; };
    if (number.value)
        return *number.value >= 0 && *number.value < maxGroupPorts && used(*number.value) ? static_cast<int>(*number.value) : -1;
    for (int i = 0; i < maxGroupPorts; ++i)
        if (used(i))
            return i;
    return -1;
}

std::vector<NodeId> testableGroups(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId node)
{
    std::vector<NodeId> groups;
    for (const ProjectNode& p : placed)
        if (graph.nodes().at(p.id)->groupRole() == GroupRole::Shell && !withContents(placed, {p.id}).contains(node))
            groups.push_back(p.id);
    return groups;
}

TestData::TestData(const Node& inputs, int port) : type_(inputs.inputs()[port].type)
{
    const Bytes& now = inputs.inputValue(port);
    if (type_ == ValueType::Number) {
        if (now.empty())
            error_ = "Connect a number to \"" + inputs.inputs()[port].shownName() + "\"";
        fixed_ = inputs.sharedInput(port);
    } else if (type_ == ValueType::State) {
        shape_ = shapeOf(now).value_or(StateShape{});
        size_ = shape_->bytes();
    } else if (type_ == ValueType::Bool) {
        size_ = 1;
    } else if (!now.empty()) {
        size_ = now.size();
    }
}

std::string TestData::key() const
{
    return std::to_string(static_cast<int>(type_)) + " " + std::to_string(size_) + (fixed_ ? " " + toString(*fixed_) : "")
           + (shape_ ? " " + shape_->text() + (shape_->little ? "l" : "") + (shape_->byColumns ? "c" : "") : "");
}

SharedBytes TestData::make(Fill fill, std::mt19937_64& random) const
{
    if (fixed_)
        return fixed_;
    Bytes data(size_, fill == Fill::Ones ? 0xFF : 0);
    if (fill == Fill::Random)
        for (std::uint8_t& byte : data)
            byte = static_cast<std::uint8_t>(random() >> 56);
    if (type_ == ValueType::Bool)
        data[0] &= 1;
    if (type_ == ValueType::Text)  // chữ đọc được, để là UTF-8 hợp lệ
        for (std::uint8_t& byte : data)
            byte = static_cast<std::uint8_t>(' ' + byte % 95);
    return share(shape_ ? makeState(*shape_, data) : std::move(data));
}

std::mt19937_64 testRandom(std::int64_t seed, std::int64_t test)
{
    std::seed_seq numbers{static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32), static_cast<std::uint32_t>(test)};
    return std::mt19937_64(numbers);
}

GroupTestRun prepareTest(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, NodeId id,
                         const GroupTestNode& node)
{
    const std::vector<NodeId> groups = testableGroups(graph, placed, id);
    for (const int i : node.groupNumbers())
        if (std::find(groups.begin(), groups.end(), static_cast<NodeId>(*node.numbers()[i].value)) == groups.end())
            return {"The " + node.numbers()[i].label + " no longer exists, choose another"};
    if (dynamic_cast<const DiffusionTestNode*>(&node) != nullptr)
        return testDiffusion(graph, placed, types, node);
    if (dynamic_cast<const DifferentialTestNode*>(&node) != nullptr)
        return testDifferential(graph, placed, types, node);
    if (dynamic_cast<const LinearTestNode*>(&node) != nullptr)
        return testLinear(graph, placed, types, node);
    if (dynamic_cast<const LastRoundAttackNode*>(&node) != nullptr)
        return testLastRound(graph, placed, types, node);
    if (dynamic_cast<const IntegralTestNode*>(&node) != nullptr)
        return testIntegral(graph, placed, types, node);
    if (dynamic_cast<const ActiveSboxesNode*>(&node) != nullptr)
        return testActive(graph, placed, types, node);
    return checkDecryption(graph, placed, types, node);
}
