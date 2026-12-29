#include "project/project.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <map>
#include <stdexcept>

#include "core/group_test.h"
#include "core/parse.h"
#include "nlohmann/json.hpp"
#include "project/group.h"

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
    if (type == ValueType::None)
        return json{{"hex", toHex(value)}};
    if (type == ValueType::Bytes)
        return toHex(value);
    if (toUtf8(value) == toString(value))
        return toString(value);
    return json{{"hex", toHex(value)}};
}

Bytes loadValue(ValueType type, const json& value)
{
    if (value.is_object())
        return fromHex(value.at("hex").get<std::string>());
    if (type == ValueType::Bytes)
        return fromHex(value.get<std::string>());
    return toBytes(value.get<std::string>());
}

constexpr float maxCoordinate = 999'999.0f;

// loadCoordinate() từ chối số quá lớn, nên không được ghi ra số như vậy.
float saveCoordinate(float value)
{
    return std::clamp(value, -maxCoordinate, maxCoordinate);
}

float loadCoordinate(const json& value)
{
    const auto number = value.get<double>();
    if (!(std::fabs(number) <= maxCoordinate))
        fail("position out of range");
    return static_cast<float>(number);
}

// Bản cũ lưu start và length của Slice như input text; giờ chúng là thuộc tính số. Trả về -1 nếu không phải.
int numberInput(const Node& node, const std::string& name)
{
    const auto it = std::find_if(node.numbers().begin(), node.numbers().end(),
                                 [&](const Number& number) { return number.label == name; });
    return it == node.numbers().end() ? -1 : static_cast<int>(it - node.numbers().begin());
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

// Mỗi nhóm có đúng một Inputs và một Outputs, và không nhóm nào nằm trong chính nó.
void checkGroups(const Project& project)
{
    std::map<NodeId, NodeId> parents;
    std::map<std::pair<NodeId, GroupRole>, int> ends;
    const auto roleOf = [&](NodeId id) { return project.graph.nodes().at(id)->groupRole(); };
    for (const ProjectNode& node : project.nodes) {
        parents[node.id] = node.group;
        ++ends[{node.group, roleOf(node.id)}];
        if (node.group != 0 && roleOf(node.group) != GroupRole::Shell)
            fail("invalid group");
    }
    for (const auto& [id, parent] : parents) {
        const bool shell = roleOf(id) == GroupRole::Shell;
        for (const GroupRole role : {GroupRole::Inputs, GroupRole::Outputs})
            if (shell && ends[{id, role}] != 1)
                fail("invalid group");
        if (parent == 0 && roleOf(id) != GroupRole::None && !shell)
            fail("invalid group");
        std::size_t depth = 0;
        for (NodeId up = parent; up != 0; up = parents.at(up))
            if (++depth > parents.size())
                fail("invalid group");
    }
}

}  // namespace

std::string exportProject(const Project& project, const std::vector<NodeType>& types)
{
    json nodes = json::array();
    for (const ProjectNode& placed : project.nodes) {
        const Node& node = *project.graph.nodes().at(placed.id);
        json inputs = json::object();
        for (const InputPort& input : node.inputs())
            // Port của nhóm chỉ có kiểu sau khi nối dây, nên lúc nạp chưa biết kiểu.
            inputs[input.name] = saveValue(node.groupRole() == GroupRole::None ? input.type : ValueType::None, input.local);
        json toggles = json::object();
        for (const Toggle& toggle : node.toggles())
            toggles[toggle.label] = toggle.on;
        json choices = json::object();
        for (const Choice& choice : node.choices())
            choices[choice.label] = choice.value();
        json numbers = json::object();
        for (const Number& number : node.numbers())
            if (number.value)
                numbers[number.label] = *number.value;
        json inputLabels = json::object();
        for (const InputPort& input : node.inputs())
            if (!input.label.empty())
                inputLabels[input.name] = input.label;
        json labels = json::object();
        for (const OutputPort& output : node.outputs())
            if (!output.label.empty())
                labels[output.name] = output.label;
        nodes.push_back({{"id", placed.id},
                         {"type", types[placed.type].name},
                         {"x", saveCoordinate(placed.x)},
                         {"y", saveCoordinate(placed.y)},
                         {"inputs", inputs},
                         {"toggles", toggles},
                         {"choices", choices},
                         {"numbers", numbers},
                         {"inputLabels", inputLabels},
                         {"labels", labels},
                         {"stored", toHex(node.stored())}});
        if (placed.group != 0)
            nodes.back()["group"] = placed.group;
        if (placed.shape.width > 0)
            nodes.back()["width"] = placed.shape.width;
        if (placed.shape.collapsed)
            nodes.back()["collapsed"] = true;
        if (!node.name().empty())
            nodes.back()["name"] = node.name();
        if (node.bypassed())
            nodes.back()["bypassed"] = true;
    }

    json links = json::array();
    for (const Link& link : project.graph.links())
        links.push_back({{"from", link.from},
                         {"output", project.graph.nodes().at(link.from)->outputs()[link.fromPort].name},
                         {"to", link.to},
                         {"input", project.graph.nodes().at(link.to)->inputs()[link.toPort].name}});

    json root = {{"format", "xorbench"},
                 {"version", formatVersion},
                 {"pan", {{"x", saveCoordinate(project.panX)}, {"y", saveCoordinate(project.panY)}}},
                 {"zoom", project.zoom},
                 {"nodes", nodes},
                 {"links", links}};
    for (const WatchedPort& port : project.watched)
        root["watched"].push_back({{"node", port.node}, {"port", port.port}});
    for (const MarkedPort& port : project.marked) {
        json marks = json::array();
        for (const Mark& mark : port.marks)
            marks.push_back({{"begin", mark.begin}, {"size", mark.size}, {"name", toUtf8(toBytes(mark.name))}, {"color", mark.color}});
        root["marked"].push_back({{"node", port.node}, {"input", port.input}, {"port", port.port}, {"marks", marks}});
    }
    if (project.wires)
        root["settings"] = {{"wire", static_cast<int>(project.wires->style)},
                            {"flow", static_cast<int>(project.wires->flow)}};
    // Chữ hỏng (không phải UTF-8) thì được thay, không để việc lưu thất bại.
    return root.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

bool looksLikeProject(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::string start(4096, '\0');
    in.read(start.data(), static_cast<std::streamsize>(start.size()));
    start.resize(static_cast<std::size_t>(in.gcount()));
    const std::size_t first = start.find_first_not_of(" \t\r\n");
    return first != std::string::npos && start[first] == '{' && start.find("\"format\"") != std::string::npos
           && start.find("\"xorbench\"") != std::string::npos;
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
        project.nodes.back().shape = {item.contains("width") ? std::clamp(loadCoordinate(item.at("width")), 0.0f, maxNodeWidth) : 0.0f,
                                      item.value("collapsed", false)};

        Node& node = *project.graph.find(id);
        // Lựa chọn quyết định kiểu của port nên phải nạp trước giá trị input.
        // choices, numbers, inputLabels, labels và stored không có trong file lưu bởi bản cũ.
        const json choices = item.value("choices", json::object());
        for (const auto& [name, value] : choices.items()) {
            const int choice = indexOf(node.choices(), name, &Choice::label);
            const auto& options = node.choices()[choice].options;
            const auto option = std::find(options.begin(), options.end(), value.get<std::string>());
            if (option == options.end())
                fail("unknown " + name + " \"" + value.get<std::string>() + "\"");
            node.setChoice(choice, static_cast<int>(option - options.begin()));
        }
        // stored cũng quyết định port (Pack, Unpack, nhóm).
        node.setStored(fromHex(item.value("stored", "")));
        const json inputLabels = item.value("inputLabels", json::object());
        for (const auto& [name, value] : inputLabels.items())
            node.setInputLabel(indexOf(node.inputs(), name, &InputPort::name), value.get<std::string>());
        const json labels = item.value("labels", json::object());
        for (const auto& [name, value] : labels.items())
            node.setOutputLabel(indexOf(node.outputs(), name, &OutputPort::name), value.get<std::string>());
        const json numbers = item.value("numbers", json::object());
        for (const auto& [name, value] : numbers.items())
            node.setNumber(indexOf(node.numbers(), name, &Number::label), value.get<std::int64_t>());
        for (const auto& [name, value] : item.at("inputs").items()) {
            if (const int number = numberInput(node, name); number >= 0) {
                node.setNumber(number, parseNumber(loadValue(ValueType::Text, value)).value);
                continue;
            }
            const int input = indexOf(node.inputs(), name, &InputPort::name);
            node.setLocal(input, loadValue(node.inputs()[input].type, value));
        }
        for (const auto& [name, value] : item.at("toggles").items()) {
            const int toggle = indexOf(node.toggles(), name, &Toggle::label);
            node.setToggle(toggle, value.get<bool>() && !node.toggles()[toggle].actsOutside);
        }
        node.setName(item.value("name", ""));
        node.setBypassed(item.value("bypassed", false));
    }
    for (const ProjectNode& p : project.nodes)
        if (auto* const test = dynamic_cast<GroupTestNode*>(project.graph.find(p.id)))
            test->mapGroups([&](std::int64_t id) {
                const auto found = std::find_if(ids.begin(), ids.end(), [&](const auto& entry) { return entry.first == id; });
                return found == ids.end() ? 0 : found->second;
            });
    for (std::size_t i = 0; i < project.nodes.size(); ++i)
        if (const int group = root.at("nodes")[i].value("group", 0); group != 0)
            project.nodes[i].group = ids.at(group);
    checkGroups(project);

    std::map<NodeId, NodeId> groupOf;
    for (const ProjectNode& node : project.nodes)
        groupOf[node.id] = node.group;
    std::vector<Link> pending;
    for (const json& item : root.at("links")) {
        const NodeId from = ids.at(item.at("from").get<int>());
        const NodeId to = ids.at(item.at("to").get<int>());
        if (groupOf.at(boxOf(project.graph, project.nodes, from, false))
            != groupOf.at(boxOf(project.graph, project.nodes, to, true)))
            fail("a link crosses groups");
        if (numberInput(*project.graph.find(to), item.at("input").get<std::string>()) >= 0)
            continue;
        const int output =
            indexOf(project.graph.find(from)->outputs(), item.at("output").get<std::string>(), &OutputPort::name);
        const int input =
            indexOf(project.graph.find(to)->inputs(), item.at("input").get<std::string>(), &InputPort::name);
        if (std::any_of(pending.begin(), pending.end(), [&](const Link& link) { return link.to == to && link.toPort == input; }))
            fail("invalid link");
        pending.push_back({from, output, to, input});
    }
    // Kiểu của XOR và các node theo kiểu dây chỉ biết khi dây vào đã nối, nên dây chưa nối được thì thử lại sau.
    while (!pending.empty()) {
        const std::size_t before = pending.size();
        std::erase_if(pending, [&](const Link& link) { return project.graph.connect(link.from, link.fromPort, link.to, link.toPort); });
        if (pending.size() == before)
            fail("invalid link");
    }
    for (const json& item : root.value("watched", json::array())) {
        const int port = item.at("port").get<int>();
        if (port < 0)  // số quá lớn thì chỉ không hiện, vì số port còn thay đổi theo node
            fail("invalid watched output");
        project.watched.push_back({ids.at(item.at("node").get<int>()), port});
    }
    for (const json& item : root.value("marked", json::array())) {
        MarkedPort marked{ids.at(item.at("node").get<int>()), item.at("input").get<bool>(), item.at("port").get<int>(), {}};
        for (const json& m : item.at("marks")) {
            // Số âm trong file sẽ thành số rất lớn nếu đọc thẳng vào size_t.
            const auto begin = m.at("begin").get<std::int64_t>();
            const auto size = m.at("size").get<std::int64_t>();
            const int color = m.at("color").get<int>();
            if (begin < 0 || size < 1 || color < 0 || color >= markColors)
                fail("invalid mark");
            marked.marks.push_back({static_cast<std::size_t>(begin), static_cast<std::size_t>(size), m.at("name").get<std::string>(), color});
        }
        if (marked.port < 0)
            fail("invalid mark");
        project.marked.push_back(std::move(marked));
    }
    return project;
}

bool replaceFile(const std::filesystem::path& path, const std::string& text)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path target = path;
    if (fs::is_symlink(path, ec))
        target = fs::weakly_canonical(path, ec);  // thay file thật, không thay symlink trỏ tới nó
    if (target.empty())
        return false;
    fs::path temporary = target;
    temporary += ".xorbench-tmp";

    std::ofstream out(temporary, std::ios::binary);
    out << text;
    out.close();
    bool done = !out.fail();
    if (done) {
        const fs::file_status old = fs::status(target, ec);
        if (fs::is_regular_file(old))
            fs::permissions(temporary, old.permissions(), ec);
        fs::rename(temporary, target, ec);
        done = !ec;
    }
    if (!done)
        fs::remove(temporary, ec);
    return done;
}
