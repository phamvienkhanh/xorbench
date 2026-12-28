#include "project/group_test.h"

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>

#include "core/inspect.h"
#include "core/state.h"
#include "project/group.h"

namespace {

constexpr std::int64_t maxTests = 100'000;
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
    return checkDecryption(graph, placed, types, node);
}
