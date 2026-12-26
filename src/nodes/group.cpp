#include "nodes/nodes.h"

// Khung của một nhóm và hai node chuyển tiếp ở ranh giới của nó. Xem project/group.h.

namespace {

constexpr int maxPorts = 16;

template <class Port>
std::vector<Port> slots()
{
    std::vector<Port> ports(maxPorts);
    for (int i = 0; i < maxPorts; ++i) {
        Port& port = ports[static_cast<std::size_t>(i)];
        port.name = "port " + std::to_string(i + 1);
        port.type = ValueType::None;
        port.visible = false;
        port.renamable = true;
    }
    return ports;
}

}  // namespace

GroupNode::GroupNode() : Node("Group", BodyKind::Group, {}, {}) {}

std::string GroupNode::label() const
{
    return name().empty() ? title() : name();
}

GroupEndNode::GroupEndNode(GroupRole role)
    : Node(role == GroupRole::Inputs ? "Inputs" : "Outputs", BodyKind::None, slots<InputPort>(), slots<OutputPort>()),
      role_(role)
{
}

// stored() là danh sách các port đang dùng.
void GroupEndNode::storedChanged()
{
    for (int i = 0; i < maxPorts; ++i) {
        const bool used = std::find(stored().begin(), stored().end(), i) != stored().end();
        showInput(i, used);
        showOutput(i, used);
    }
}

std::string GroupEndNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    for (int i = 0; i < maxPorts; ++i) {
        out[static_cast<std::size_t>(i)] = inputValue(i);
        // Port chưa có dữ liệu thì node bên kia chờ, thay vì nhận dữ liệu rỗng như thể đã nối dây.
        const bool missing = !connected[static_cast<std::size_t>(i)] && inputValue(i).empty();
        setOutputState(i, missing ? OutputState::Waiting : inputState(i));
    }
    if (stored().empty())
        setStatus("Add a port in the panel");
    return {};
}
