#include "core/function.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <sstream>

namespace {

constexpr std::pair<ValueType, const char*> typeNames[] = {{ValueType::Bytes, "bytes"}, {ValueType::Text, "text"},
                                                           {ValueType::Number, "number"}, {ValueType::Bool, "bool"},
                                                           {ValueType::State, "state"}};

bool isKeyword(const std::string& name)
{
    static constexpr const char* words[] = {
        "False",  "None",   "True",   "and",      "as",     "assert", "async", "await", "break",  "class", "continue", "def",
        "del",    "elif",   "else",   "except",   "finally", "for",   "from",  "global", "if",    "import", "in",      "is",
        "lambda", "nonlocal", "not",  "or",       "pass",   "raise",  "return", "try",  "while",  "with",  "yield"};
    return std::find(std::begin(words), std::end(words), name) != std::end(words);
}

}  // namespace

// Mỗi port một dòng "in 0 s state", rồi một dòng trống, rồi tới code.
Bytes writeFunction(const FunctionSetup& setup)
{
    std::string text;
    for (const auto* ports : {&setup.inputs, &setup.outputs})
        for (const FunctionPort& port : *ports) {
            const auto type = std::find_if(std::begin(typeNames), std::end(typeNames), [&](const auto& t) { return t.first == port.type; });
            text += (ports == &setup.inputs ? "in " : "out ") + std::to_string(port.slot) + " " + port.name + " " + type->second + "\n";
        }
    return toBytes(text + "\n" + setup.code);
}

std::optional<FunctionSetup> readFunction(const Bytes& stored)
{
    std::istringstream in(toString(stored));
    FunctionSetup setup;
    for (std::string line; std::getline(in, line);) {
        if (line.empty()) {
            setup.code.assign(std::istreambuf_iterator<char>(in), {});
            return setup;
        }
        std::istringstream words(line);
        std::string side, name, type;
        int slot = -1;
        words >> side >> slot >> name >> type;
        const auto known = std::find_if(std::begin(typeNames), std::end(typeNames), [&](const auto& t) { return type == t.second; });
        if ((side != "in" && side != "out") || known == std::end(typeNames) || slot < 0 || slot >= maxFunctionPorts)
            return std::nullopt;
        std::vector<FunctionPort>& ports = side == "in" ? setup.inputs : setup.outputs;
        if (!portNameError(name, ports, -1).empty() || (!ports.empty() && ports.back().slot >= slot))
            return std::nullopt;
        ports.push_back({slot, name, known->first});
    }
    return std::nullopt;
}

std::string portNameError(const std::string& name, const std::vector<FunctionPort>& ports, int own)
{
    const auto letter = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; };
    if (name.empty())
        return "Enter a name";
    if (std::isdigit(static_cast<unsigned char>(name[0])) != 0 || !std::all_of(name.begin(), name.end(), letter))
        return "Use letters, digits and _, not starting with a digit";
    if (isKeyword(name))
        return "\"" + name + "\" is a Python keyword";
    for (int i = 0; i < static_cast<int>(ports.size()); ++i)
        if (i != own && ports[static_cast<std::size_t>(i)].name == name)
            return "\"" + name + "\" is already used";
    return {};
}

void addPort(std::vector<FunctionPort>& ports, const std::string& base)
{
    if (static_cast<int>(ports.size()) >= maxFunctionPorts)
        return;
    std::string name = base;
    for (int i = 2; !portNameError(name, ports, -1).empty(); ++i)
        name = base + std::to_string(i);
    int slot = 0;
    while (slot < static_cast<int>(ports.size()) && ports[static_cast<std::size_t>(slot)].slot == slot)
        ++slot;
    ports.insert(ports.begin() + slot, {slot, name, ValueType::Bytes});
}
