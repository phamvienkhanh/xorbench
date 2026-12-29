#include "project/repeat.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

#include "core/evaluator.h"
#include "core/group_test.h"
#include "core/parse.h"
#include "core/round.h"
#include "core/state.h"
#include "project/group.h"
#include "project/group_test.h"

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
    SharedBytes value;
    OutputState state;
    ValueType type;
};

// Nguồn dữ liệu của bản sao, thay cho dây từ ngoài vào: cổng logic bên trong đổi kiểu theo dây nên cần biết đúng kiểu.
class GivenNode : public Node {
public:
    explicit GivenNode(const Given& given) : Node("Given", BodyKind::None, {}, {{"value", given.type}}), given_(given) {}
    void give(SharedBytes value)
    {
        given_.value = std::move(value);
        recompute();
    }
    void give(const Given& given)
    {
        given_ = given;
        recompute();
    }

private:
    std::string compute(const std::vector<bool>&, std::vector<Bytes>&) override
    {
        passValue(given_.value, 0);
        setOutputState(0, given_.state);
        return {};
    }

    Given given_;
};

// Kết quả của một đoạn các vòng liên tiếp.
struct Part {
    std::vector<Bytes> values = std::vector<Bytes>(maxGroupPorts);
    std::vector<OutputState> states = std::vector<OutputState>(maxGroupPorts);
    std::vector<bool> started = std::vector<bool>(maxGroupPorts, false);  // output ghép đã có vòng nào góp vào chưa
    std::int64_t ran = 0;    // vòng chạy sau cùng, đếm từ 1
    std::int64_t found = 0;  // vòng đạt điều kiện dừng, đếm từ 1
    std::string error{};
    std::int64_t worked = 0;  // số vòng không lỗi
    std::int64_t failed = 0;  // số vòng lỗi đã bỏ qua
    std::string failure{};    // lỗi của vòng đầu tiên trong số đó
    RoundTable table{};

    bool stopped() const { return found > 0 || !error.empty(); }
};

// Chỗ bắt đầu của một vòng.
struct Place {
    std::int64_t round = 0;
    std::size_t begin = 0;  // trong dữ liệu được cắt
};

// Số luồng được dùng thêm, chung cho mọi nhóm đang lặp kể cả nhóm lồng nhau.
std::atomic<int> spareThreads = static_cast<int>(std::clamp(std::thread::hardware_concurrency(), 1U, 16U)) - 1;

int takeThreads()
{
    int spare = spareThreads;
    while (spare > 0 && !spareThreads.compare_exchange_weak(spare, 0)) {
    }
    return std::max(spare, 0);
}

// Bản sao của nhóm cùng dữ liệu đầu vào, chạy được ở luồng khác.
struct Copy {
    Project project;
    NodeId group;
    RepeatPlan plan;
    std::vector<Given> given;
    const std::vector<NodeType>& types;

    GivenNode* split = nullptr;  // nguồn của input được cắt
    std::vector<RoundNumberNode*> counters{};
    std::vector<std::pair<NodeId, PreviousRoundNode*>> kept{};
    std::vector<std::optional<Bytes>> keptValues{};
    std::vector<GivenNode*> sources = std::vector<GivenNode*>(maxGroupPorts, nullptr);  // nguồn của từng input, xem setUp()
    bool prepared = false;

    const Bytes& data() const { return *given[static_cast<std::size_t>(plan.splitPort)].value; }
    Place after(Place place) const
    {
        return {place.round + 1, plan.splitPort >= 0 ? pieceAt(data(), plan, place.begin).next : 0};
    }

    std::unique_ptr<Copy> again() const
    {
        auto copy = std::make_unique<Copy>(Copy{{}, 0, plan, given, types});
        copy->group = *copyNodes(project.graph, project.nodes, {group}, false, copy->project.graph, copy->project.nodes, 0, 0,
                                 types).begin();
        return copy;
    }

    // Tính tới khi không còn việc chạy nền nào.
    void settle(const RepeatProgress& progress)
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
            if (!node->error().empty() && !errorSkipped(project.graph, project.nodes, id, group))
                return (node->name().empty() ? node->label() : node->name()) + ": " + node->error();
        return "waiting for input";
    }

    // Gọi một lần, trước khi chạy vòng nào.
    void setUp()
    {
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
        keptValues.resize(kept.size());
        const NodeId in = endOf(project.graph, project.nodes, group, GroupRole::Inputs);
        for (int i = 0; i < maxGroupPorts; ++i) {
            const Given& value = given[static_cast<std::size_t>(i)];
            if (value.type == ValueType::None || !project.graph.find(in)->inputs()[i].visible) {
                endNode(project.graph, project.nodes, group, GroupRole::Inputs).provide(i, value.value, value.state);
                continue;
            }
            auto source = std::make_unique<GivenNode>(value);
            split = i == plan.splitPort ? source.get() : split;
            sources[static_cast<std::size_t>(i)] = source.get();
            project.graph.connect(project.graph.add(std::move(source)), 0, in, i);
        }
        prepared = true;
    }

    // Dùng lại bản sao đã chạy cho input mới, thay vì chép nhóm lần nữa: các vòng bắt đầu lại từ đầu.
    void reuse(std::vector<Given> next)
    {
        given = std::move(next);
        for (const auto& [id, previous] : kept)
            previous->give(std::nullopt);
        keptValues.assign(kept.size(), std::nullopt);
        for (int i = 0; i < maxGroupPorts; ++i) {
            const Given& value = given[static_cast<std::size_t>(i)];
            if (GivenNode* source = sources[static_cast<std::size_t>(i)])
                source->give(value);
            else
                endNode(project.graph, project.nodes, group, GroupRole::Inputs).provide(i, value.value, value.state);
        }
    }

    // Có output, hoặc giá trị giữ cho vòng sau, không ra được kết quả.
    bool failedRound(const Node& out) const
    {
        for (int i = 0; i < maxGroupPorts; ++i)
            if (out.outputs()[i].visible && out.outputState(i) == OutputState::Waiting)
                return true;
        return std::any_of(kept.begin(), kept.end(), [&](const auto& k) {
            const Link* link = project.graph.linkTo(k.first, PreviousRoundNode::next);
            return link != nullptr && project.graph.nodes().at(link->from)->outputState(link->fromPort) == OutputState::Waiting;
        });
    }

    // Output này được ghép từ mọi vòng, thay vì lấy của vòng cuối.
    bool joins(int port) const
    {
        const OutputPort& output = project.graph.nodes().at(endOf(project.graph, project.nodes, group, GroupRole::Outputs))->outputs()[port];
        return plan.join && !isStrict(output.type);
    }

    // Ghép thêm giá trị của các vòng ngay sau những vòng đã có trong part.
    void add(Part& part, int port, const Bytes& value) const
    {
        const auto i = static_cast<std::size_t>(port);
        // Cắt text theo dòng thì kết quả cũng mỗi vòng một dòng.
        const Node& out = *project.graph.nodes().at(endOf(project.graph, project.nodes, group, GroupRole::Outputs));
        if (part.started[i] && plan.splitPort >= 0 && plan.blockSize == 0 && out.outputs()[port].type == ValueType::Text)
            part.values[i].push_back('\n');
        part.started[i] = true;
        part.values[i].insert(part.values[i].end(), value.begin(), value.end());
    }

    void append(Part& part, Part next) const
    {
        for (int i = 0; i < maxGroupPorts; ++i) {
            const auto slot = static_cast<std::size_t>(i);
            if (!joins(i)) {
                if (next.worked == 0)
                    continue;
                part.values[slot] = std::move(next.values[slot]);
                part.states[slot] = next.states[slot];
            } else if (next.started[slot]) {
                add(part, i, next.values[slot]);
            }
        }
        part.ran = next.ran;
        part.found = next.found;
        part.error = std::move(next.error);
        if (part.failed == 0)
            part.failure = std::move(next.failure);
        for (RoundTable::Row& row : next.table.rows)
            part.table.add(std::move(row));
        part.table.cut = part.table.cut || next.table.cut;
        part.worked += next.worked;
        part.failed += next.failed;
    }

    std::vector<RoundTable::Column> tableColumns() const
    {
        std::vector<RoundTable::Column> columns;
        if (plan.splitPort >= 0) {
            const InputPort& input = project.graph.nodes().at(endOf(project.graph, project.nodes, group, GroupRole::Inputs))->inputs()[plan.splitPort];
            columns.push_back({input.shownName(), input.type});
        }
        for (const OutputPort& output : project.graph.nodes().at(endOf(project.graph, project.nodes, group, GroupRole::Outputs))->outputs())
            if (output.visible)
                columns.push_back({output.shownName(), output.type == ValueType::State ? ValueType::Bytes : output.type});
        return columns;
    }

    RoundTable::Row tableRow(const Place& place, const Node& out, const std::string& error) const
    {
        RoundTable::Row row{place.round, {}, error};
        if (plan.splitPort >= 0) {
            const Piece piece = pieceAt(data(), plan, place.begin);
            row.cells.push_back(RoundTable::cell(Bytes(data().begin() + static_cast<std::ptrdiff_t>(piece.begin),
                                                       data().begin() + static_cast<std::ptrdiff_t>(piece.end))));
        }
        for (int i = 0; i < maxGroupPorts; ++i)
            if (out.outputs()[i].visible)
                row.cells.push_back(out.outputState(i) != OutputState::Ready ? RoundTable::Cell{}
                                    : out.outputs()[i].type == ValueType::State ? RoundTable::cell(stateData(out.outputValue(i)))
                                                                                : RoundTable::cell(out.outputValue(i)));
        return row;
    }

    // Chạy các vòng từ place tới trước last, dừng sớm khi pause() là true. Trả về vòng chạy tiếp theo.
    template <class Pause>
    Place runRounds(RepeatProgress& progress, Place place, std::int64_t last, Part& part, Pause pause)
    {
        const Node& out = endNode(project.graph, project.nodes, group, GroupRole::Outputs);
        while (place.round < last && !part.stopped() && !progress.cancel && !pause()) {
            ++progress.round;
            part.ran = place.round + 1;
            for (RoundNumberNode* counter : counters)
                counter->give(toBytes(std::to_string(place.round)));
            if (plan.splitPort >= 0) {
                const Piece piece = pieceAt(data(), plan, place.begin);
                split->give(share(Bytes(data().begin() + static_cast<std::ptrdiff_t>(piece.begin),
                                        data().begin() + static_cast<std::ptrdiff_t>(piece.end))));
            }
            settle(progress);
            const bool failed = failedRound(out);
            const std::string reason = failed ? firstError() : "";
            if (plan.table && !part.table.cut)
                part.table.add(tableRow(place, out, reason));
            if (failed) {
                const std::string failure = "Round " + std::to_string(place.round + 1) + ": " + reason;
                if (!plan.skip) {
                    part.error = failure;
                    return place;
                }
                // Các node Previous Round giữ giá trị cũ, như khi ở nhánh tắt.
                if (part.failed++ == 0)
                    part.failure = failure;
                place = after(place);
                continue;
            }
            ++part.worked;
            for (int i = 0; i < maxGroupPorts; ++i) {
                if (!out.outputs()[i].visible)
                    continue;
                if (!joins(i)) {
                    part.values[static_cast<std::size_t>(i)] = out.outputValue(i);
                    part.states[static_cast<std::size_t>(i)] = out.outputState(i);
                } else if (out.outputState(i) == OutputState::Ready) {  // vòng ở nhánh tắt thì không góp gì
                    add(part, i, out.outputValue(i));
                }
            }
            if (plan.stopPort >= 0 && out.outputState(plan.stopPort) == OutputState::Ready
                && out.outputValue(plan.stopPort) == boolBytes(true))
                part.found = place.round + 1;
            place = after(place);
            if (place.round == plan.rounds || part.found > 0)
                break;
            // Các node này chỉ đổi output ở lần tính sau, nên node này đọc từ node kia vẫn đúng giá trị của vòng này.
            for (std::size_t k = 0; k < kept.size(); ++k) {
                const auto& [id, previous] = kept[k];
                const Link* link = project.graph.linkTo(id, PreviousRoundNode::next);
                if (link == nullptr)
                    continue;
                const Node& source = *project.graph.find(link->from);
                const OutputState state = source.outputState(link->fromPort);
                if (state != OutputState::Ready)  // ở nhánh tắt thì vòng sau dùng lại giá trị cũ
                    continue;
                keptValues[k] = *convert(source.sharedOutput(link->fromPort), source.outputs()[link->fromPort].type,
                                         previous->inputs()[PreviousRoundNode::next].type);
                previous->give(keptValues[k]);
            }
        }
        return place;
    }

    // Chạy phần còn lại trên nhiều luồng, mỗi luồng một bản sao và mỗi lần lấy `size` vòng. Kết quả giống hệt chạy lần lượt.
    void runParallel(RepeatProgress& progress, Place next, std::int64_t size, int extra, Part& total)
    {
        std::mutex mutex;
        std::int64_t taken = 0;   // số đoạn đã giao
        std::int64_t merged = 0;  // số đoạn đã ghép vào total
        std::map<std::int64_t, Part> finished;
        std::atomic<std::int64_t> stopAt = std::numeric_limits<std::int64_t>::max();  // các đoạn sau đoạn này không cần nữa
        const auto work = [&](Copy& copy) {
            std::unique_lock lock(mutex);
            while (next.round < plan.rounds && stopAt == std::numeric_limits<std::int64_t>::max() && !progress.cancel) {
                const std::int64_t index = taken++;
                const Place first = next;
                const std::int64_t last = std::min(plan.rounds, first.round + size);
                while (next.round < last)
                    next = after(next);
                lock.unlock();
                Part part;
                copy.runRounds(progress, first, last, part, [&] { return stopAt < index; });
                lock.lock();
                if (part.stopped())
                    stopAt = std::min<std::int64_t>(stopAt, index);
                finished.emplace(index, std::move(part));
                for (auto it = finished.find(merged); it != finished.end() && !total.stopped(); it = finished.find(++merged)) {
                    append(total, std::move(it->second));
                    finished.erase(it);
                }
            }
        };
        std::vector<std::unique_ptr<Copy>> copies;
        for (int i = 0; i < extra; ++i) {
            copies.push_back(again());
            copies.back()->setUp();
        }
        std::vector<std::jthread> threads;
        for (const auto& copy : copies)
            threads.emplace_back([&work, &progress, &copy = *copy] {
                const BackgroundWork here([&] { return progress.cancel.load(); });
                work(copy);
            });
        work(*this);
    }

    // Xem RepeatRun::run.
    RepeatResult run(RepeatProgress& progress, std::int64_t view)
    {
        const BackgroundWork here([&] { return progress.cancel.load(); });
        const Node& in = endNode(project.graph, project.nodes, group, GroupRole::Inputs);
        RepeatResult result;
        if (plan.roundsPort >= 0 && (plan.rounds < 1 || plan.rounds > maxRounds)) {
            result.error = "\"" + in.inputs()[plan.roundsPort].shownName() + "\" must be 1 to " + std::to_string(maxRounds);
        } else if (plan.rounds > maxRounds) {
            result.error = std::to_string(plan.rounds) + (plan.blockSize > 0 ? " blocks" : " lines") + ", at most "
                           + std::to_string(maxRounds) + (plan.blockSize > 0 ? ": use a larger block size" : "");
        }
        Part part;
        if (result.error.empty()) {
            if (!prepared)
                setUp();
            // Không có gì phụ thuộc vào các vòng trước thì không cần chạy để xem một vòng.
            if (view == 0 || !kept.empty())
                runAll(progress, view > 0 ? view : plan.rounds, part);
            result.error = std::move(part.error);
            if (view == 0 && part.worked == 0 && part.failed > 0)
                result.error = "Every round failed. " + part.failure;
        }
        result.values = std::move(part.values);
        result.states = std::move(part.states);
        result.ran = part.ran;
        result.kept = std::move(keptValues);
        result.table = std::move(part.table);
        result.table.columns = tableColumns();
        if (view > 0 || !result.error.empty())
            return result;
        result.status = "Ran " + std::to_string(plan.rounds) + (plan.rounds == 1 ? " round" : " rounds");
        if (part.found > 0)
            result.status = "Found in round " + std::to_string(part.found) + " of " + std::to_string(plan.rounds);
        if (part.failed > 0)
            result.status += ", " + std::to_string(part.failed) + " failed";
        if (plan.stopPort >= 0 && part.found == 0)
            notFound(endNode(project.graph, project.nodes, group, GroupRole::Outputs), result);
        return result;
    }

    void runAll(RepeatProgress& progress, std::int64_t last, Part& part)
    {
        // Chạy ngắn thì xong luôn ở một luồng. Lâu hơn mới tốn công tạo thêm bản sao.
        const auto start = std::chrono::steady_clock::now();
        const Place place = runRounds(progress, {}, last, part, [&] {
            return kept.empty() && std::chrono::steady_clock::now() - start > std::chrono::milliseconds(20);
        });
        if (place.round >= last || part.stopped() || progress.cancel)
            return;
        const int extra = takeThreads();
        runParallel(progress, place, std::clamp<std::int64_t>(place.round / 2, 1, 8192), extra, part);
        spareThreads += extra;
    }

    // Không vòng nào đạt điều kiện: giá trị của vòng cuối không phải là kết quả, nên không đưa ra như thể đã tìm thấy.
    void notFound(const Node& out, RepeatResult& result) const
    {
        for (int i = 0; i < maxGroupPorts; ++i)
            if (!joins(i))
                result.states[static_cast<std::size_t>(i)] = OutputState::Inactive;
        const auto stop = static_cast<std::size_t>(plan.stopPort);
        result.values[stop] = boolBytes(false);
        result.states[stop] = OutputState::Ready;
        result.status += ", \"" + out.outputs()[plan.stopPort].shownName() + "\" was never true";
    }
};

// Bản sao chỉ có nội dung của nhóm, chưa có dữ liệu. Vị trí, thứ tự vẽ, tên và bảng test của nhóm không ảnh hưởng kết quả.
Copy copyGroup(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, NodeId group,
               const RepeatPlan& plan)
{
    Copy copy{{}, 0, plan, {}, types};
    std::vector<ProjectNode> nodes = placed;
    std::sort(nodes.begin(), nodes.end(), [](const ProjectNode& a, const ProjectNode& b) { return a.id < b.id; });
    for (ProjectNode& node : nodes)
        node.x = node.y = 0;
    copy.group = *copyNodes(graph, nodes, {group}, false, copy.project.graph, copy.project.nodes, 0, 0, types).begin();
    copy.project.graph.find(copy.group)->setName("");
    for (const auto& [id, node] : copy.project.graph.nodes())
        if (node->groupRole() == GroupRole::Shell)
            node->setStored({});
    GroupEndNode& in = endNode(copy.project.graph, copy.project.nodes, copy.group, GroupRole::Inputs);
    for (int i = 0; i < maxGroupPorts; ++i)
        in.setLocal(i, {});
    endNode(copy.project.graph, copy.project.nodes, copy.group, GroupRole::Outputs).setChoice(0, 0);
    return copy;
}

// Số vòng khi nó phụ thuộc vào dữ liệu.
void countRounds(RepeatPlan& plan, const std::vector<Given>& given)
{
    if (plan.splitPort >= 0) {
        const Bytes& data = *given[static_cast<std::size_t>(plan.splitPort)].value;
        plan.rounds = 0;
        for (std::size_t begin = 0; begin < data.size(); begin = pieceAt(data, plan, begin).next)
            ++plan.rounds;
    }
    if (plan.roundsPort >= 0)
        plan.rounds = parseNumber(*given[static_cast<std::size_t>(plan.roundsPort)].value).value.value_or(0);
}

RepeatRun prepare(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
                  NodeId group, const RepeatPlan& plan)
{
    const Node& in = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Inputs));
    const auto copy = std::make_shared<Copy>(copyGroup(graph, placed, types, group, plan));
    std::string values;
    for (int i = 0; i < maxGroupPorts; ++i) {
        copy->given.push_back({in.sharedInput(i), in.outputState(i), in.inputs()[i].type});
        const Given& given = copy->given.back();
        values += "\n" + std::to_string(static_cast<int>(given.state)) + " " + std::to_string(given.value->size()) + " "
                  + toString(*given.value);
    }
    countRounds(copy->plan, copy->given);
    const std::int64_t rounds = copy->plan.rounds;
    // Phần còn lại của plan suy ra được từ nội dung nhóm.
    std::string key = std::to_string(rounds) + " " + std::to_string(plan.splitPort) + " "
                      + std::to_string(plan.blockSize) + "\n" + exportProject(copy->project, types) + values;
    bool ready = true;
    for (int i = 0; i < maxGroupPorts; ++i)
        ready = ready && (!in.outputs()[i].visible || in.outputState(i) != OutputState::Waiting);
    return {std::move(key), rounds, ready, [copy](RepeatProgress& progress, std::int64_t view) { return copy->run(progress, view); }};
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

// Kết quả của nhóm có đi vòng về input của chính nó không. Bên trong nhóm có thể không có đường nào từ input đó
// tới output, nên dây vẫn nối được; nhưng nhóm lặp chạy lại cả khi chỉ một input đổi, và sẽ chạy mãi.
bool feedsItself(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group)
{
    const NodeId start = endOf(graph, placed, group, GroupRole::Inputs);
    const NodeId out = endOf(graph, placed, group, GroupRole::Outputs);
    std::set<NodeId> seen{out};
    std::vector<NodeId> next{out};
    while (!next.empty()) {
        const NodeId id = next.back();
        next.pop_back();
        if (id == start)
            return true;
        for (const Link& link : graph.linksFrom(id))
            if (!graph.nodes().at(link.to)->inputs()[link.toPort].nextRound && seen.insert(link.to).second)
                next.push_back(link.to);
        if (graph.nodes().at(id)->groupRole() != GroupRole::Inputs)
            continue;
        const auto at = std::find_if(placed.begin(), placed.end(), [&](const ProjectNode& p) { return p.id == id; });
        const NodeId end = endOf(graph, placed, at->group, GroupRole::Outputs);
        if (graph.nodes().at(end)->choices()[0].selected != 0 && seen.insert(end).second)
            next.push_back(end);
    }
    return false;
}

}  // namespace

GroupCall::GroupCall(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types, NodeId group)
{
    RepeatPlan plan = repeatPlan(graph, placed, group);
    error_ = plan.error;
    splits_ = plan.on && plan.splitPort >= 0;
    const bool once = !plan.on;
    if (once)
        plan.rounds = 1;
    const auto copy = std::make_shared<const Copy>(copyGroup(graph, placed, types, group, plan));
    const Node& in = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Inputs));
    std::vector<ValueType> kinds;
    for (const InputPort& input : in.inputs()) {
        kinds.push_back(input.type);
        key_ += std::to_string(static_cast<int>(input.type)) + " ";
    }
    for (const Choice& choice : graph.nodes().at(endOf(graph, placed, group, GroupRole::Outputs))->choices())
        key_ += std::to_string(choice.selected) + "\n";
    key_ += exportProject(copy->project, types);
    // Bản sao đã chạy xong, để lần gọi sau dùng lại: chép nhóm tốn nhiều hơn chạy nhóm nhỏ.
    struct Spare {
        std::mutex guard;
        std::vector<std::unique_ptr<Copy>> copies;
    };
    run_ = [copy, kinds, once, spare = std::make_shared<Spare>()](const std::vector<SharedBytes>& inputs, RepeatProgress& progress, std::int64_t keep) {
        std::vector<Given> given;
        for (std::size_t i = 0; i < kinds.size(); ++i) {
            const bool present = i < inputs.size() && inputs[i] != nullptr;
            given.push_back({present ? inputs[i] : share({}), present ? OutputState::Ready : OutputState::Waiting, kinds[i]});
        }
        std::unique_ptr<Copy> work;
        {
            const std::lock_guard lock(spare->guard);
            if (!spare->copies.empty()) {
                work = std::move(spare->copies.back());
                spare->copies.pop_back();
            }
        }
        if (work) {
            work->reuse(std::move(given));
            work->plan = copy->plan;
        } else {
            work = copy->again();
            work->given = std::move(given);
        }
        countRounds(work->plan, work->given);
        if (keep > 0) {
            work->plan.table = true;
            work->plan.rounds = std::min(work->plan.rounds, keep);
        }
        RepeatResult result = work->run(progress, 0);
        if (const std::string start = "Round 1: "; once && result.error.starts_with(start))
            result.error.erase(0, start.size());
        if (!progress.cancel) {
            const std::lock_guard lock(spare->guard);
            spare->copies.push_back(std::move(work));
        }
        return result;
    };
}

RepeatResult GroupCall::run(const std::vector<SharedBytes>& inputs, RepeatProgress& progress, std::int64_t keep) const
{
    if (error_.empty())
        return run_(inputs, progress, keep);
    return {.error = error_, .values = std::vector<Bytes>(maxGroupPorts), .states = std::vector<OutputState>(maxGroupPorts, OutputState::Waiting)};
}

void inParallel(std::int64_t count, const RepeatProgress& progress, const std::function<bool(std::int64_t)>& work)
{
    std::atomic<std::int64_t> next = 0;
    std::atomic<std::int64_t> last = count;
    const auto loop = [&] {
        for (std::int64_t i = next++; i < last && !progress.cancel; i = next++) {
            if (work(i))
                continue;
            for (std::int64_t before = last; i < before && !last.compare_exchange_weak(before, i);) {
            }
        }
    };
    const int extra = count > 1 ? takeThreads() : 0;
    {
        std::vector<std::jthread> threads;
        for (int i = 0; i < extra && i + 1 < count; ++i)
            threads.emplace_back(loop);
        loop();
    }
    spareThreads += extra;
}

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

    if (feedsItself(graph, placed, group))
        fail("the result goes back into an input of the same group");
    plan.skip = out.toggles()[3].on;
    plan.table = out.toggles()[4].on;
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

bool errorSkipped(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId id, NodeId group)
{
    const Node& node = *graph.nodes().at(id);
    const auto parent = [&](NodeId child) {
        return std::find_if(placed.begin(), placed.end(), [child](const ProjectNode& p) { return p.id == child; })->group;
    };
    // Lỗi trên node Outputs là lỗi của cả nhóm lặp, nên chỉ xét từ nhóm bên ngoài nó.
    NodeId at = parent(id);
    if (at != 0 && at != group && node.groupRole() == GroupRole::Outputs)
        at = parent(at);
    else if (node.groupRole() == GroupRole::Outputs)
        return false;
    for (; at != 0; at = parent(at)) {
        const Node& out = *graph.nodes().at(endOf(graph, placed, at, GroupRole::Outputs));
        if (out.choices()[0].selected != 0 && out.toggles()[3].on)
            return true;
        if (at == group)
            break;
    }
    return false;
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
    std::set<NodeId> running;  // nhóm lặp chạy được
    std::vector<GroupTestNode*> tests;
    for (const ProjectNode& p : placed) {
        if (auto* const round = dynamic_cast<RoundNode*>(graph.find(p.id)))
            round->setOwner(repeatedAround(graph, placed, p.id));
        if (auto* const test = dynamic_cast<GroupTestNode*>(graph.find(p.id))) {
            test->setSource([&graph, &placed, &types, test, id = p.id] { return prepareTest(graph, placed, types, id, *test); });
            tests.push_back(test);
        }
        if (graph.find(p.id)->groupRole() != GroupRole::Shell)
            continue;
        const RepeatPlan plan = repeatPlan(graph, placed, p.id);
        endNode(graph, placed, p.id, GroupRole::Inputs).setPlan(plan);
        GroupEndNode& out = endNode(graph, placed, p.id, GroupRole::Outputs);
        out.setPlan(plan);
        if (plan.on)
            out.setSource([&graph, &placed, &types, plan, group = p.id] { return prepare(graph, placed, types, group, plan); });
        groups.emplace_back(p.id, &out);
        if (plan.on && plan.error.empty())
            running.insert(p.id);
    }
    for (bool again = true; again;) {
        evaluate(graph);
        again = false;
        for (const auto& [group, out] : groups) {
            if (out->takeViewChange()) {
                showRound(graph, placed, group, out->viewed());
                again = true;
            }
            if (!running.contains(group))
                continue;
            std::uint64_t computed = 0;
            for (const NodeId id : withContents(placed, {group}))
                if (graph.find(id) != out)
                    computed = std::max(computed, graph.find(id)->computed());
            again = out->contentsChanged(computed) || again;
        }
        for (GroupTestNode* const test : tests) {
            std::uint64_t computed = 0;
            for (const int i : test->groupNumbers())
                if (const auto& group = test->numbers()[i].value; group && graph.find(static_cast<NodeId>(*group)) != nullptr)
                    for (const NodeId id : withContents(placed, {static_cast<NodeId>(*group)}))
                        computed = std::max(computed, graph.find(id)->computed());
            again = test->groupsChanged(computed) || again;
        }
    }
    for (GroupTestNode* const test : tests)
        test->setSource(nullptr);
    for (const auto& [group, out] : groups)
        out->setSource(nullptr);
}
