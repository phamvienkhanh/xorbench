#include "project/repeat.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <thread>

#include "core/evaluator.h"
#include "project/group.h"

namespace {

constexpr std::int64_t maxRounds = 100'000;

GroupEndNode& endNode(Graph& graph, const std::vector<ProjectNode>& placed, NodeId group, GroupRole role)
{
    return static_cast<GroupEndNode&>(*graph.find(endOf(graph, placed, group, role)));
}

struct Given {
    Bytes value;
    OutputState state;
};

// Bản sao của nhóm cùng dữ liệu đầu vào, chạy được ở luồng khác.
struct Copy {
    Project project;
    NodeId group;
    RepeatPlan plan;
    std::vector<Given> given;
    const std::vector<NodeType>& types;

    // Tính tới khi không còn việc chạy nền nào.
    void settle(RepeatProgress& progress)
    {
        for (;;) {
            evaluateGroups(project.graph, project.nodes, types);
            bool busy = false;
            for (const auto& [id, node] : project.graph.nodes()) {
                busy = busy || node->busy();
                if (progress.cancel && node->busy() && node->groupRole() == GroupRole::Outputs)
                    node->runAction();  // nhóm lặp lồng bên trong cũng dừng
            }
            if (!busy)
                return;
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
    }

    std::string firstError() const
    {
        for (const auto& [id, node] : project.graph.nodes())
            if (!node->error().empty())
                return node->label() + ": " + node->error();
        return "waiting for input";
    }

    RepeatResult run(RepeatProgress& progress)
    {
        GroupEndNode& in = endNode(project.graph, project.nodes, group, GroupRole::Inputs);
        GroupEndNode& out = endNode(project.graph, project.nodes, group, GroupRole::Outputs);
        RepeatResult result{{}, std::vector<Bytes>(maxGroupPorts), std::vector<OutputState>(maxGroupPorts)};
        for (std::int64_t round = 0; round < plan.rounds && !progress.cancel; ++round) {
            progress.round = round + 1;
            if (plan.roundPort >= 0)
                given[static_cast<std::size_t>(plan.roundPort)] = {toBytes(std::to_string(round)), OutputState::Ready};
            for (int i = 0; i < maxGroupPorts; ++i)
                in.provide(i, given[static_cast<std::size_t>(i)].value, given[static_cast<std::size_t>(i)].state);
            settle(progress);
            for (int i = 0; i < maxGroupPorts; ++i) {
                if (!out.outputs()[i].visible)
                    continue;
                if (out.outputState(i) == OutputState::Waiting)
                    return {"Round " + std::to_string(round + 1) + ": " + firstError(), result.values, result.states};
                result.values[static_cast<std::size_t>(i)] = out.outputValue(i);
                result.states[static_cast<std::size_t>(i)] = out.outputState(i);
            }
            for (const auto& [from, to] : plan.feedback)
                // Output ở nhánh tắt thì vòng sau dùng lại giá trị cũ.
                if (out.outputState(from) == OutputState::Ready)
                    given[static_cast<std::size_t>(to)] = {
                        convert(out.outputValue(from), out.outputs()[from].type, in.inputs()[to].type), OutputState::Ready};
        }
        return result;
    }
};

RepeatRun prepare(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
                  NodeId group, const RepeatPlan& plan)
{
    const auto copy = std::make_shared<Copy>(Copy{{}, 0, plan, {}, types});
    // Vị trí và thứ tự vẽ không ảnh hưởng kết quả.
    std::vector<ProjectNode> nodes = placed;
    std::sort(nodes.begin(), nodes.end(), [](const ProjectNode& a, const ProjectNode& b) { return a.id < b.id; });
    for (ProjectNode& node : nodes)
        node.x = node.y = 0;
    copy->group = *copyNodes(graph, nodes, {group}, false, copy->project.graph, copy->project.nodes, 0, 0, types).begin();
    copy->project.graph.find(copy->group)->setName("");

    const Node& in = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Inputs));
    GroupEndNode& inCopy = endNode(copy->project.graph, copy->project.nodes, copy->group, GroupRole::Inputs);
    endNode(copy->project.graph, copy->project.nodes, copy->group, GroupRole::Outputs).setChoice(0, 0);
    std::string values;
    for (int i = 0; i < maxGroupPorts; ++i) {
        inCopy.setLocal(i, {});
        copy->given.push_back({in.inputValue(i), in.outputState(i)});
        const Given& given = copy->given.back();
        values += "\n" + std::to_string(static_cast<int>(given.state)) + " " + std::to_string(given.value.size()) + " "
                  + toString(given.value);
    }
    // Phần còn lại của plan suy ra được từ tên port, đã có trong nội dung nhóm.
    std::string key = std::to_string(plan.rounds) + "\n" + exportProject(copy->project, types) + values;
    return {std::move(key), plan.rounds, [copy](RepeatProgress& progress) { return copy->run(progress); }};
}

}  // namespace

RepeatPlan repeatPlan(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group)
{
    const Node& in = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Inputs));
    const Node& out = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Outputs));
    RepeatPlan plan;
    if (out.choices()[0].selected == 0)
        return plan;
    plan.on = true;
    const auto fail = [&](const std::string& error) {
        if (plan.error.empty())
            plan.error = error;
    };

    for (int i = 0; i < maxGroupPorts; ++i) {
        const InputPort& input = in.inputs()[i];
        if (input.visible && input.type == ValueType::Number && input.shownName() == "round" && plan.roundPort < 0)
            plan.roundPort = i;
    }
    for (int o = 0; o < maxGroupPorts; ++o) {
        const OutputPort& output = out.outputs()[o];
        if (!output.visible)
            continue;
        for (int i = 0; i < maxGroupPorts; ++i) {
            const InputPort& input = in.inputs()[i];
            if (!input.visible || i == plan.roundPort || input.shownName() != output.shownName())
                continue;
            if (!canConvert(output.type, input.type))
                fail("Input and output \"" + input.shownName() + "\" have different types");
            plan.feedback.emplace_back(o, i);
            break;
        }
    }
    for (const NodeId id : withContents(placed, {group}))
        for (const InputPort& input : graph.nodes().at(id)->inputs())
            if (input.kind == InputKind::SavePath)
                fail("Write File cannot run inside a repeated group");
    plan.rounds = out.numbers()[0].value.value_or(0);
    if (plan.rounds < 1 || plan.rounds > maxRounds)
        fail("rounds must be 1 to " + std::to_string(maxRounds));
    return plan;
}

void evaluateGroups(Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types)
{
    std::vector<GroupEndNode*> repeated;
    for (const ProjectNode& p : placed) {
        if (graph.find(p.id)->groupRole() != GroupRole::Shell)
            continue;
        const RepeatPlan plan = repeatPlan(graph, placed, p.id);
        endNode(graph, placed, p.id, GroupRole::Inputs).setPlan(plan);
        GroupEndNode& out = endNode(graph, placed, p.id, GroupRole::Outputs);
        out.setPlan(plan);
        if (!plan.on)
            continue;
        out.setSource([&graph, &placed, &types, plan, group = p.id] { return prepare(graph, placed, types, group, plan); });
        repeated.push_back(&out);
    }
    evaluate(graph);
    for (GroupEndNode* out : repeated)
        out->setSource(nullptr);
}
