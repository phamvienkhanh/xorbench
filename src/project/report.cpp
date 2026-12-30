#include "project/report.h"

#include <algorithm>
#include <map>

#include "core/inspect.h"
#include "project/group.h"

namespace {

constexpr std::size_t maxBytes = 64;
constexpr std::size_t maxText = 400;

std::string oneLine(std::string text, const std::string& lineBreak)
{
    while (!text.empty() && text.back() == '\n')
        text.pop_back();
    for (std::size_t at = 0; (at = text.find('\n', at)) != std::string::npos; at += lineBreak.size())
        text.replace(at, 1, lineBreak);
    return text;
}

std::string code(const std::string& text)
{
    return text.find('`') == std::string::npos ? "`" + text + "`" : "`` " + text + " ``";
}

std::string valueText(const Bytes& value, ValueType type)
{
    if (type == ValueType::Bool)
        return code(boolText(value));
    if (value.empty())
        return "empty";
    if (type == ValueType::Number)
        return code(toString(value));
    std::size_t end = std::min(value.size(), type == ValueType::Text ? maxText : maxBytes);
    if (type == ValueType::Text)
        while (end > 0 && end < value.size() && (value[end] & 0xC0) == 0x80)  // không cắt đôi một ký tự
            --end;
    const Bytes part(value.begin(), value.begin() + static_cast<std::ptrdiff_t>(end));
    const std::string dots = end < value.size() ? "..." : "";
    if (type == ValueType::Text)
        return code(oneLine(toUtf8(part), "\\n") + dots) + (dots.empty() ? "" : " (" + byteCount(value.size()) + ")");
    return code(hexText(part) + dots) + " (" + byteCount(value.size()) + ")";
}

}  // namespace

std::string projectReport(const Graph& graph, const std::vector<ProjectNode>& placed, const std::set<NodeId>& ids,
                          const std::string& name, const std::function<std::string(NodeId)>& titleOf,
                          const Protocol& protocol)
{
    const std::set<NodeId> wanted = withContents(placed, ids);
    std::map<NodeId, NodeId> groups;
    for (const ProjectNode& p : placed)
        groups[p.id] = p.group;

    std::string text = "# " + name + "\n";
    std::vector<NodeId> shown;
    for (const NodeId id : wanted) {
        const Node& node = *graph.nodes().at(id);
        if (node.protocolRole() == ProtocolRole::Party)
            continue;  // tên của bên ghi ở từng node
        if (node.body() == BodyKind::Note)
            text += "\n> " + oneLine(node.name(), "\n> ") + "\n";
        else if (node.groupRole() == GroupRole::None || node.groupRole() == GroupRole::Outputs)
            shown.push_back(id);
    }
    // Theo thứ tự dữ liệu đi qua, nhóm đứng ngay trước các node bên trong nó.
    // Khung nhóm không có port, nên chỗ của nó là chỗ của node Outputs bên trong.
    std::vector<NodeId> flow = inFlowOrder(graph, shown);
    for (NodeId& id : flow)
        id = boxOf(graph, placed, id, false);
    shown.clear();
    const std::function<void(NodeId)> addFrom = [&](NodeId parent) {
        for (const NodeId id : flow)
            if ((wanted.contains(groups[id]) ? groups[id] : 0) == parent) {
                shown.push_back(id);
                addFrom(id);
            }
    };
    addFrom(0);
    // Nhiều node có thể trùng tên, nên mỗi node có một số.
    std::map<NodeId, std::string> titles;
    const auto fullTitle = [&](NodeId id) {
        std::string title = titleOf(id);
        for (NodeId group = groups[id]; group != 0; group = groups[group])
            title = titleOf(group) + " / " + title;
        return oneLine(title, " ");
    };
    for (std::size_t i = 0; i < shown.size(); ++i)
        titles[shown[i]] = std::to_string(i + 1) + ". " + fullTitle(shown[i]);

    const auto source = [&](const Link& link) {
        const Node& from = *graph.nodes().at(link.from);
        const std::string port = from.outputs()[static_cast<std::size_t>(link.fromPort)].shownName();
        if (from.groupRole() == GroupRole::Inputs)
            return "the group's input " + port;
        const NodeId owner = from.groupRole() == GroupRole::Outputs ? groups[link.from] : link.from;
        const auto title = titles.find(owner);
        return port + " of " + (title != titles.end() ? title->second : fullTitle(owner));
    };

    for (const NodeId id : shown) {
        const Node& node = *graph.nodes().at(id);
        const bool shell = node.groupRole() == GroupRole::Shell;
        const NodeId first = shell ? endOf(graph, placed, id, GroupRole::Inputs) : id;
        const Node& last = shell ? *graph.nodes().at(endOf(graph, placed, id, GroupRole::Outputs)) : node;
        text += "\n## " + titles[id] + "\n\n";
        if (titleOf(id) != node.label())
            text += "- Node: " + node.label() + "\n";
        if (const auto party = protocol.parties.find(id); party != protocol.parties.end())
            text += "- Party: " + oneLine(party->second, " ") + "\n";
        if (node.bypassed())
            text += "- Bypassed\n";
        for (const Choice& choice : last.choices())
            if (choice.visible)
                text += "- " + choice.label + ": " + choice.value() + "\n";
        for (const Toggle& toggle : last.toggles())
            if (toggle.visible)
                text += "- " + toggle.label + ": " + (toggle.on ? "on" : "off") + "\n";
        for (const Number& number : last.numbers()) {
// Số âm là số của nhóm lặp: -1 cho lặp N lần, -2 cho lặp theo khối.
// Còn lại là vị trí port.
            const bool hidden = number.output >= 0    ? !last.outputs()[static_cast<std::size_t>(number.output)].visible
                                : number.output == -3 ? true
                                : last.choices().empty() ? false
                                                      : last.choices()[0].selected != -number.output;
            if (number.value && !hidden)
                text += "- " + number.label + ": " + std::to_string(*number.value) + "\n";
        }
        const std::vector<InputPort>& inputs = graph.nodes().at(first)->inputs();
        for (int i = 0; i < static_cast<int>(inputs.size()); ++i) {
            const InputPort& input = inputs[static_cast<std::size_t>(i)];
            if (!input.visible)
                continue;
            if (const Link* link = graph.linkTo(first, i))
                text += "- Input " + input.shownName() + ": " + source(*link) + "\n";
            else if (!input.local.empty())
                text += "- Input " + input.shownName() + ": " + valueText(input.local, input.type) + "\n";
        }
        for (int i = 0; i < static_cast<int>(last.outputs().size()); ++i) {
            const OutputPort& output = last.outputs()[static_cast<std::size_t>(i)];
            if (output.visible)
                text += "- Output " + output.shownName() + ": "
                        + (last.outputState(i) == OutputState::Ready ? valueText(last.outputValue(i), output.type) : "no result") + "\n";
        }
        if (!node.error().empty())
            text += "- Error: " + oneLine(node.error(), "; ") + "\n";
        else if (!node.status().empty())
            text += "- Status: " + oneLine(node.status(), "; ") + "\n";
        for (const ProtocolWarning& warning : protocol.warnings)
            if (warning.node == id)
                text += "- Warning: " + oneLine(warning.text, " ") + "\n";
    }
    return text;
}
