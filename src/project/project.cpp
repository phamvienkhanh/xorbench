#include "project/project.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <stdexcept>

#include "nlohmann/json.hpp"

namespace {

using nlohmann::json;

constexpr int formatVersion = 1;

[[noreturn]] void fail(const std::string& reason)
{
    throw std::runtime_error(reason);
}

std::string toHex(const Bytes& bytes)
{
    constexpr char digits[] = "0123456789abcdef";
    std::string text;
    text.reserve(bytes.size() * 2);
    for (const std::uint8_t b : bytes) {
        text += digits[b >> 4];
        text += digits[b & 15];
    }
    return text;
}

Bytes fromHex(const std::string& text)
{
    if (text.size() % 2 != 0)
        fail("odd number of hex digits");
    Bytes bytes(text.size() / 2);
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const char* begin = text.data() + i * 2;
        const auto result = std::from_chars(begin, begin + 2, bytes[i], 16);
        if (result.ec != std::errc{} || result.ptr != begin + 2)
            fail("invalid hex digits");
    }
    return bytes;
}

// Text là chuỗi; nếu không phải UTF-8 (ví dụ tên file lạ) thì lưu dạng {"hex": ...} để không mất byte.
json saveValue(ValueType type, const Bytes& value)
{
    if (type == ValueType::Bytes)
        return toHex(value);
    if (toUtf8(value) == toString(value))
        return toString(value);
    return json{{"hex", toHex(value)}};
}

Bytes loadValue(ValueType type, const json& value)
{
    if (type == ValueType::Bytes)
        return fromHex(value.get<std::string>());
    if (value.is_object())
        return fromHex(value.at("hex").get<std::string>());
    return toBytes(value.get<std::string>());
}

float loadCoordinate(const json& value)
{
    const auto number = value.get<double>();
    if (!(std::fabs(number) < 1e6))
        fail("position out of range");
    return static_cast<float>(number);
}

// Vị trí của phần tử có tên cho trước (port hoặc công tắc).
template <class Items, class Name>
int indexOf(const Items& items, const std::string& wanted, Name name)
{
    const auto it = std::find_if(items.begin(), items.end(), [&](const auto& item) { return item.*name == wanted; });
    if (it == items.end())
        fail("unknown name \"" + wanted + "\"");
    return static_cast<int>(it - items.begin());
}

}  // namespace

std::string exportProject(const Project& project, const std::vector<NodeType>& types)
{
    json nodes = json::array();
    for (const ProjectNode& placed : project.nodes) {
        const Node& node = *project.graph.nodes().at(placed.id);
        json inputs = json::object();
        for (const InputPort& input : node.inputs())
            inputs[input.name] = saveValue(input.type, input.local);
        json toggles = json::object();
        for (const Toggle& toggle : node.toggles())
            toggles[toggle.label] = toggle.on;
        json choices = json::object();
        for (const Choice& choice : node.choices())
            choices[choice.label] = choice.value();
        nodes.push_back({{"id", placed.id},
                         {"type", types[placed.type].name},
                         {"x", placed.x},
                         {"y", placed.y},
                         {"inputs", inputs},
                         {"toggles", toggles},
                         {"choices", choices},
                         {"stored", toHex(node.stored())}});
    }

    json links = json::array();
    for (const Link& link : project.graph.links())
        links.push_back({{"from", link.from},
                         {"output", project.graph.nodes().at(link.from)->outputs()[link.fromPort].name},
                         {"to", link.to},
                         {"input", project.graph.nodes().at(link.to)->inputs()[link.toPort].name}});

    json root = {{"format", "xorbench"},
                 {"version", formatVersion},
                 {"pan", {{"x", project.panX}, {"y", project.panY}}},
                 {"zoom", project.zoom},
                 {"nodes", nodes},
                 {"links", links}};
    if (project.wires)
        root["settings"] = {{"wire", static_cast<int>(project.wires->style)},
                            {"flow", static_cast<int>(project.wires->flow)}};
    return root.dump(2) + "\n";
}

Project importProject(const std::string& text, const std::vector<NodeType>& types)
{
    const json root = json::parse(text);
    if (!root.is_object() || root.value("format", "") != "xorbench")
        fail("not an XorBench project");
    if (root.at("version").get<int>() != formatVersion)
        fail("unsupported project version");

    Project project;
    project.panX = loadCoordinate(root.at("pan").at("x"));
    project.panY = loadCoordinate(root.at("pan").at("y"));
    // File lưu trước khi có zoom thì không có trường này.
    project.zoom = static_cast<float>(std::clamp<double>(root.value("zoom", 1.0), minZoom, maxZoom));

    if (root.contains("settings")) {
        const int wire = root.at("settings").at("wire").get<int>();
        const int flow = root.at("settings").at("flow").get<int>();
        // Giá trị lạ có thể đến từ bản mới hơn: bỏ qua, vì không ảnh hưởng tới dữ liệu.
        if (wire >= 0 && wire <= static_cast<int>(WireStyle::Stepped) && flow >= 0
            && flow <= static_cast<int>(FlowMode::Always))
            project.wires = WireSettings{static_cast<WireStyle>(wire), static_cast<FlowMode>(flow)};
    }

    std::map<int, NodeId> ids;  // id trong file -> id trong graph
    for (const json& item : root.at("nodes")) {
        const int type = indexOf(types, item.at("type").get<std::string>(), &NodeType::name);
        const NodeId id = project.graph.add(types[type].make());
        if (!ids.emplace(item.at("id").get<int>(), id).second)
            fail("duplicate node id");
        project.nodes.push_back({id, type, loadCoordinate(item.at("x")), loadCoordinate(item.at("y"))});

        Node& node = *project.graph.find(id);
        // Lựa chọn quyết định kiểu của port nên phải nạp trước giá trị input.
        // choices và stored không có trong file lưu bởi bản cũ.
        const json choices = item.value("choices", json::object());
        for (const auto& [name, value] : choices.items()) {
            const int choice = indexOf(node.choices(), name, &Choice::label);
            const auto& options = node.choices()[choice].options;
            const auto option = std::find(options.begin(), options.end(), value.get<std::string>());
            if (option == options.end())
                fail("unknown " + name + " \"" + value.get<std::string>() + "\"");
            node.setChoice(choice, static_cast<int>(option - options.begin()));
        }
        for (const auto& [name, value] : item.at("inputs").items()) {
            const int input = indexOf(node.inputs(), name, &InputPort::name);
            node.setLocal(input, loadValue(node.inputs()[input].type, value));
        }
        for (const auto& [name, value] : item.at("toggles").items()) {
            const int toggle = indexOf(node.toggles(), name, &Toggle::label);
            node.setToggle(toggle, value.get<bool>() && !node.toggles()[toggle].actsOutside);
        }
        node.setStored(fromHex(item.value("stored", "")));
    }

    for (const json& item : root.at("links")) {
        const NodeId from = ids.at(item.at("from").get<int>());
        const NodeId to = ids.at(item.at("to").get<int>());
        const int output =
            indexOf(project.graph.find(from)->outputs(), item.at("output").get<std::string>(), &OutputPort::name);
        const int input =
            indexOf(project.graph.find(to)->inputs(), item.at("input").get<std::string>(), &InputPort::name);
        if (project.graph.linkTo(to, input) != nullptr || !project.graph.connect(from, output, to, input))
            fail("invalid link");
    }
    return project;
}
