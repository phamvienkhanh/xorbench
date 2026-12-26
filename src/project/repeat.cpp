#include "project/repeat.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>

#include "core/evaluator.h"
#include "core/parse.h"
#include "core/round.h"
#include "project/group.h"

namespace {

constexpr std::int64_t maxRounds = 1'000'000;
constexpr std::int64_t maxBlock = 1 << 20;

GroupEndNode& endNode(Graph& graph, const std::vector<ProjectNode>& placed, NodeId group, GroupRole role)
{
    return static_cast<GroupEndNode&>(*graph.find(endOf(graph, placed, group, role)));
}

// Nhóm gần nhất chứa node mà đang bật Repeat, hoặc là `stop`; 0 nếu không có.
NodeId repeatedAround(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId id, NodeId stop = 0)
{
    const auto parent = [&](NodeId child) {
        return std::find_if(placed.begin(), placed.end(), [child](const ProjectNode& p) { return p.id == child; })->group;
    };
    NodeId group = parent(id);
    while (group != 0 && group != stop
           && graph.nodes().at(endOf(graph, placed, group, GroupRole::Outputs))->choices()[0].selected == 0)
        group = parent(group);
    return group;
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

    // Xem RepeatRun::run.
    RepeatResult run(RepeatProgress& progress, std::int64_t view)
    {
        GroupEndNode& in = endNode(project.graph, project.nodes, group, GroupRole::Inputs);
        GroupEndNode& out = endNode(project.graph, project.nodes, group, GroupRole::Outputs);
        RepeatResult result{{}, std::vector<Bytes>(maxGroupPorts), std::vector<OutputState>(maxGroupPorts)};
        const Bytes data = plan.splitPort >= 0 ? given[static_cast<std::size_t>(plan.splitPort)].value : Bytes{};
        if (plan.roundsPort >= 0 && (plan.rounds < 1 || plan.rounds > maxRounds)) {
            result.error = "\"" + in.inputs()[plan.roundsPort].shownName() + "\" must be 1 to " + std::to_string(maxRounds);
            return result;
        }
        if (plan.rounds > maxRounds) {
            result.error = std::to_string(plan.rounds) + (plan.blockSize > 0 ? " blocks" : " lines") + ", at most "
                           + std::to_string(maxRounds) + (plan.blockSize > 0 ? ": use a larger block size" : "");
            return result;
        }
        std::vector<RoundNumberNode*> counters;
        std::vector<std::pair<NodeId, PreviousRoundNode*>> kept;
        for (const auto& [id, node] : project.graph.nodes()) {
            auto* const counter = dynamic_cast<RoundNumberNode*>(node.get());
            auto* const previous = dynamic_cast<PreviousRoundNode*>(node.get());
            if ((counter == nullptr && previous == nullptr)
                || repeatedAround(project.graph, project.nodes, id, group) != group)
                continue;
            if (counter != nullptr)
                counters.push_back(counter);
            else
                kept.emplace_back(id, previous);
        }
        result.kept.resize(kept.size());
        if (view > 0 && kept.empty())  // không có gì phụ thuộc vào các vòng trước
            return result;
        for (int i = 0; i < maxGroupPorts; ++i)
            in.provide(i, given[static_cast<std::size_t>(i)].value, given[static_cast<std::size_t>(i)].state);
        std::int64_t found = 0;  // vòng dừng, đếm từ 1
        std::size_t begin = 0;
        std::vector<bool> started(maxGroupPorts, false);
        for (std::int64_t round = 0; round < plan.rounds && found == 0 && !progress.cancel; ++round) {
            if (view > 0 && round == view)
                return result;
            progress.round = round + 1;
            result.ran = round + 1;
            for (RoundNumberNode* counter : counters)
                counter->give(toBytes(std::to_string(round)));
            if (plan.splitPort >= 0) {
                const Piece piece = pieceAt(data, plan, begin);
                begin = piece.next;
                in.provide(plan.splitPort,
                           Bytes(data.begin() + static_cast<std::ptrdiff_t>(piece.begin),
                                 data.begin() + static_cast<std::ptrdiff_t>(piece.end)),
                           given[static_cast<std::size_t>(plan.splitPort)].state);
            }
            settle(progress);
            const auto fail = [&] {
                result.error = "Round " + std::to_string(round + 1) + ": " + firstError();
                return result;
            };
            for (int i = 0; i < maxGroupPorts; ++i) {
                if (!out.outputs()[i].visible)
                    continue;
                if (out.outputState(i) == OutputState::Waiting)
                    return fail();
                const Bytes& value = out.outputValue(i);
                Bytes& total = result.values[static_cast<std::size_t>(i)];
                if (!plan.join || isShort(out.outputs()[i].type)) {
                    total = value;
                    result.states[static_cast<std::size_t>(i)] = out.outputState(i);
                } else if (out.outputState(i) == OutputState::Ready) {  // vòng ở nhánh tắt thì không góp gì
                    // Cắt text theo dòng thì kết quả cũng mỗi vòng một dòng.
                    if (started[static_cast<std::size_t>(i)] && plan.splitPort >= 0 && plan.blockSize == 0
                        && out.outputs()[i].type == ValueType::Text)
                        total.push_back('\n');
                    started[static_cast<std::size_t>(i)] = true;
                    total.insert(total.end(), value.begin(), value.end());
                }
            }
            if (plan.stopPort >= 0 && out.outputState(plan.stopPort) == OutputState::Ready
                && out.outputValue(plan.stopPort) == boolBytes(true))
                found = round + 1;
            if (round + 1 == plan.rounds || found > 0)
                break;
            // Các node này chỉ đổi output ở lần tính sau, nên node này đọc từ node kia vẫn đúng giá trị của vòng này.
            for (std::size_t k = 0; k < kept.size(); ++k) {
                const auto& [id, previous] = kept[k];
                const Link* link = project.graph.linkTo(id, PreviousRoundNode::next);
                if (link == nullptr)
                    continue;
                const Node& source = *project.graph.find(link->from);
                const OutputState state = source.outputState(link->fromPort);
                if (state == OutputState::Waiting)
                    return fail();
                if (state != OutputState::Ready)  // ở nhánh tắt thì vòng sau dùng lại giá trị cũ
                    continue;
                result.kept[k] = *convert(source.sharedOutput(link->fromPort), source.outputs()[link->fromPort].type,
                                          previous->inputs()[PreviousRoundNode::next].type);
                previous->give(result.kept[k]);
            }
        }
        result.status = "Ran " + std::to_string(plan.rounds) + (plan.rounds == 1 ? " round" : " rounds");
        if (found > 0)
            result.status = "Found in round " + std::to_string(found) + " of " + std::to_string(plan.rounds);
        else if (plan.stopPort >= 0)
            notFound(out, result);
        return result;
    }

    // Không vòng nào đạt điều kiện: giá trị của vòng cuối không phải là kết quả, nên không đưa ra như thể đã tìm thấy.
    void notFound(const Node& out, RepeatResult& result) const
    {
        for (int i = 0; i < maxGroupPorts; ++i)
            if (!plan.join || isShort(out.outputs()[i].type))
                result.states[static_cast<std::size_t>(i)] = OutputState::Inactive;
        const auto stop = static_cast<std::size_t>(plan.stopPort);
        result.values[stop] = boolBytes(false);
        result.states[stop] = OutputState::Ready;
        result.status += ", \"" + out.outputs()[plan.stopPort].shownName() + "\" was never true";
    }
};

RepeatRun prepare(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
                  NodeId group, RepeatPlan plan)
{
    const Node& in = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Inputs));
    if (plan.splitPort >= 0) {
        const Bytes& data = in.inputValue(plan.splitPort);
        for (std::size_t begin = 0; begin < data.size(); begin = pieceAt(data, plan, begin).next)
            ++plan.rounds;
    }
    if (plan.roundsPort >= 0)
        plan.rounds = parseNumber(in.inputValue(plan.roundsPort)).value.value_or(0);
    const auto copy = std::make_shared<Copy>(Copy{{}, 0, plan, {}, types});
    // Vị trí và thứ tự vẽ không ảnh hưởng kết quả.
    std::vector<ProjectNode> nodes = placed;
    std::sort(nodes.begin(), nodes.end(), [](const ProjectNode& a, const ProjectNode& b) { return a.id < b.id; });
    for (ProjectNode& node : nodes)
        node.x = node.y = 0;
    copy->group = *copyNodes(graph, nodes, {group}, false, copy->project.graph, copy->project.nodes, 0, 0, types).begin();
    copy->project.graph.find(copy->group)->setName("");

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
    // Phần còn lại của plan suy ra được từ nội dung nhóm.
    std::string key = std::to_string(plan.rounds) + " " + std::to_string(plan.splitPort) + " "
                      + std::to_string(plan.blockSize) + "\n" + exportProject(copy->project, types) + values;
    return {std::move(key), plan.rounds, [copy](RepeatProgress& progress, std::int64_t view) { return copy->run(progress, view); }};
}

// Cho bên trong nhóm thấy dữ liệu của vòng đang xem.
void showRound(Graph& graph, const std::vector<ProjectNode>& placed, NodeId group, const RoundView& view)
{
    endNode(graph, placed, group, GroupRole::Inputs).showPiece(view.round);
    std::size_t next = 0;
    for (const auto& [id, node] : graph.nodes()) {
        auto* const round = dynamic_cast<RoundNode*>(node.get());
        if (round == nullptr || repeatedAround(graph, placed, id) != group)
            continue;
        if (dynamic_cast<RoundNumberNode*>(round) != nullptr)
            round->give(toBytes(std::to_string(view.round)));
        else
            round->give(next < view.kept.size() ? view.kept[next++] : std::nullopt);
    }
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

    plan.join = out.toggles()[static_cast<std::size_t>(out.choices()[0].selected - 1)].on;
    for (const NodeId id : withContents(placed, {group})) {
        const Node& node = *graph.nodes().at(id);
        if (dynamic_cast<const RoundNode*>(&node) != nullptr && repeatedAround(graph, placed, id) == group)
            plan.varies = true;
        for (const InputPort& input : node.inputs())
            if (input.kind == InputKind::SavePath)
                fail("Write File cannot run inside a repeated group");
    }
    const auto chosen = [&](RepeatNumber number) {
        const std::int64_t port = out.numbers()[number].value.value_or(-1);
        return port < maxGroupPorts ? static_cast<int>(port) : -1;
    };
    if (const int port = chosen(StopWhen); port >= 0 && out.outputs()[port].visible) {
        plan.stopPort = port;
        if (!canStop(out, port))
            fail("\"" + out.outputs()[port].shownName() + "\" must be true or false to stop");
    }
    if (out.choices()[0].selected == 1) {
        if (const int port = chosen(RoundsFrom); port >= 0 && canCount(in, port)) {
            plan.roundsPort = port;
            return plan;
        }
        plan.rounds = out.numbers()[Rounds].value.value_or(0);
        if (plan.rounds < 1 || plan.rounds > maxRounds)
            fail("rounds must be 1 to " + std::to_string(maxRounds));
        return plan;
    }

    if (out.choices()[0].selected == 2) {
        const std::int64_t size = out.numbers()[BlockSize].value.value_or(0);
        if (size < 1 || size > maxBlock)
            fail("block size must be 1 to " + std::to_string(maxBlock));
        plan.blockSize = static_cast<std::size_t>(std::clamp<std::int64_t>(size, 1, maxBlock));
    }
    for (int i = 0; i < maxGroupPorts; ++i)
        if (canSplit(in, i) && (plan.splitPort < 0 || i == chosen(Split)))
            plan.splitPort = i;
    if (plan.splitPort < 0)
        fail(out.choices()[0].value() + " needs a bytes or text input to split");
    return plan;
}

bool canCount(const Node& in, int port)
{
    const InputPort& input = in.inputs()[port];
    return input.visible && (input.type == ValueType::Number || input.type == ValueType::None);
}

bool canStop(const Node& out, int port)
{
    return out.outputs()[port].visible && out.outputs()[port].type == ValueType::Bool;
}

bool canSplit(const Node& in, int port)
{
    const InputPort& input = in.inputs()[port];
    return input.visible && (input.type == ValueType::Bytes || input.type == ValueType::Text);
}

void evaluateGroups(Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types)
{
    std::vector<std::pair<NodeId, GroupEndNode*>> groups;
    for (const ProjectNode& p : placed) {
        if (auto* const round = dynamic_cast<RoundNode*>(graph.find(p.id)))
            round->setOwner(repeatedAround(graph, placed, p.id));
        if (graph.find(p.id)->groupRole() != GroupRole::Shell)
            continue;
        const RepeatPlan plan = repeatPlan(graph, placed, p.id);
        endNode(graph, placed, p.id, GroupRole::Inputs).setPlan(plan);
        GroupEndNode& out = endNode(graph, placed, p.id, GroupRole::Outputs);
        out.setPlan(plan);
        if (plan.on)
            out.setSource([&graph, &placed, &types, plan, group = p.id] { return prepare(graph, placed, types, group, plan); });
        groups.emplace_back(p.id, &out);
    }
    for (bool again = true; again;) {
        evaluate(graph);
        again = false;
        for (const auto& [group, out] : groups) {
            if (out->takeViewChange()) {
                showRound(graph, placed, group, out->viewed());
                again = true;
            }
            if (out->choices()[0].selected == 0)
                continue;
            std::uint64_t computed = 0;
            for (const NodeId id : withContents(placed, {group}))
                if (graph.find(id) != out)
                    computed = std::max(computed, graph.find(id)->computed());
            again = out->contentsChanged(computed) || again;
        }
    }
    for (const auto& [group, out] : groups)
        out->setSource(nullptr);
}
