#include "nodes/nodes.h"

#include <algorithm>

#include <openssl/evp.h>

#include "core/code_trust.h"

namespace {

constexpr const char* firstCode = R"(def transform(s):
    out = s.copy()
    return {"out": out}
)";

std::vector<InputPort> functionInputs()
{
    std::vector<InputPort> inputs;
    for (int i = 1; i <= maxFunctionPorts; ++i)
        inputs.push_back({"input " + std::to_string(i), ValueType::Bytes, InputKind::Hex, {}, false});
    return inputs;
}

std::vector<OutputPort> functionOutputs()
{
    std::vector<OutputPort> outputs;
    for (int i = 1; i <= maxFunctionPorts; ++i)
        outputs.push_back({"output " + std::to_string(i), ValueType::Bytes, false});
    return outputs;
}

InputKind kindOf(ValueType type)
{
    switch (type) {
    case ValueType::Bytes: return InputKind::Hex;
    case ValueType::Text: return InputKind::Text;
    case ValueType::Number: return InputKind::Line;
    default: return InputKind::Data;
    }
}

}  // namespace

FunctionNode::FunctionNode()
    : Node("Function", BodyKind::Preview, functionInputs(), functionOutputs(), {}, {}, {{"Time limit", -1, "seconds", 10}})
{
    keepStored(writeFunction({{{0, "s", ValueType::State}}, {{0, "out", ValueType::State}}, firstCode}));
    storedChanged();
}

void FunctionNode::storedChanged()
{
    const FunctionSetup setup = readFunction(stored()).value_or(FunctionSetup{});
    for (int i = 0; i < maxFunctionPorts; ++i) {
        const auto portAt = [i](const std::vector<FunctionPort>& ports) -> const FunctionPort* {
            const auto it = std::find_if(ports.begin(), ports.end(), [i](const FunctionPort& p) { return p.slot == i; });
            return it == ports.end() ? nullptr : &*it;
        };
        const FunctionPort* in = portAt(setup.inputs);
        const FunctionPort* out = portAt(setup.outputs);
        const ValueType type = in != nullptr ? in->type : ValueType::Bytes;
        showInput(i, in != nullptr);
        setInputLabel(i, in != nullptr ? in->name : "");
        setInputType(i, type, kindOf(type));
        showOutput(i, out != nullptr);
        setOutputLabel(i, out != nullptr ? out->name : "");
        setOutputType(i, out != nullptr ? out->type : ValueType::Bytes);
    }
}

// Việc cần làm trước khi chạy được.
std::string FunctionNode::missing() const
{
    for (int i = 0; i < maxFunctionPorts; ++i) {
        const InputPort& input = inputs()[i];
        if (!input.visible || !inputValue(i).empty())
            continue;
        if (input.kind == InputKind::Data)
            return "Connect " + input.label;
        if (input.kind == InputKind::Line)
            return "Enter " + input.label;
    }
    return {};
}

FunctionNode::Call FunctionNode::wantedCall() const
{
    Call call{stored(), numbers()[0].value, {}};
    for (int i = 0; i < maxFunctionPorts; ++i)
        if (inputs()[i].visible)
            call.inputs.push_back(sharedInput(i));
    return call;
}

bool FunctionNode::Call::operator==(const Call& other) const
{
    return limit == other.limit && stored == other.stored
           && std::equal(inputs.begin(), inputs.end(), other.inputs.begin(), other.inputs.end(),
                         [](const SharedBytes& a, const SharedBytes& b) { return a == b || *a == *b; });
}

std::string FunctionNode::codeKey() const
{
    const std::string code = readFunction(stored()).value_or(FunctionSetup{}).code;
    unsigned char hash[32];
    EVP_Digest(code.data(), code.size(), hash, nullptr, EVP_sha256(), nullptr);
    constexpr char digits[] = "0123456789abcdef";
    std::string key;
    for (const unsigned char byte : hash) {
        key += digits[byte >> 4];
        key += digits[byte & 15];
    }
    return key;
}

bool FunctionNode::codeAllowed() const
{
    if (allowed_ == stored())
        return true;
    const std::optional<FunctionSetup> setup = readFunction(stored());
    if (setup && setup->code != firstCode && !codeTrusted(codeKey()))
        return false;
    allowed_ = stored();
    return true;
}

// Trong nhóm lặp thì đã ở luồng nền rồi: gọi thẳng, nhanh hơn nhiều so với tạo một việc cho mỗi vòng.
bool FunctionNode::longInput() const
{
    return !BackgroundWork::active() && codeAllowed() && missing().empty() && !(done_ && done_->call == wantedCall());
}

void FunctionNode::takeExtras(Node& twin)
{
    done_ = std::move(static_cast<FunctionNode&>(twin).done_);
    run_ = std::move(static_cast<FunctionNode&>(twin).run_);
}

std::string FunctionNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const auto wait = [&](const std::string& status) {
        for (int i = 0; i < maxFunctionPorts; ++i)
            setOutputState(i, OutputState::Waiting);
        setStatus(status);
        return std::string{};
    };
    run_ = {};
    if (!codeAllowed())
        return "This code came from elsewhere. Read it, then press Allow to run it";
    if (const std::string status = missing(); !status.empty())
        return wait(status);
    const std::int64_t limit = numbers()[0].value.value_or(10);
    if (limit < 1 || limit > 600)
        return "Time limit must be 1 to 600 seconds";

    // Node phía trước tính lại mà ra dữ liệu cũ thì không chạy lại code.
    if (Call wanted = wantedCall(); !done_ || !(done_->call == wanted)) {
        const std::optional<FunctionSetup> setup = readFunction(stored());
        if (!setup)
            return "This function cannot be read";
        const auto portsOf = [](const std::vector<FunctionPort>& ports) {
            std::vector<CodePort> all;
            for (const FunctionPort& port : ports)
                all.push_back({port.name, port.type});
            return all;
        };
        CodeResult result = runCode(setup->code, portsOf(setup->inputs), wanted.inputs, portsOf(setup->outputs),
                                    std::chrono::seconds(limit), &BackgroundWork::stopAsked);
        done_ = Done{std::move(wanted), std::move(result)};
    }
    const CodeResult& result = done_->result;
    run_ = {result.printed, result.line};
    if (result.stopped)
        return wait("Stopped");
    if (!result.error.empty())
        return (result.line > 0 ? "Line " + std::to_string(result.line) + ": " : "") + result.error;
    std::size_t next = 0;
    for (int i = 0; i < maxFunctionPorts; ++i)
        if (outputs()[i].visible)
            out[static_cast<std::size_t>(i)] = result.values[next++];
    return {};
}

const char* FunctionNode::actionLabel() const
{
    return !codeAllowed() ? "Allow" : busy() ? "Stop" : done_ && done_->result.stopped ? "Run again" : nullptr;
}

std::string FunctionNode::act()
{
    if (!codeAllowed()) {
        trustCode(codeKey());
        recompute();
        return {};
    }
    if (busy()) {
        stopCompute();
        return {};
    }
    done_.reset();
    recompute();
    return {};
}
