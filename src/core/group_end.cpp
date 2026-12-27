#include "core/group_end.h"

#include <algorithm>
#include <utility>

namespace {

template <class Port>
std::vector<Port> slots()
{
    std::vector<Port> ports(maxGroupPorts);
    for (int i = 0; i < maxGroupPorts; ++i) {
        Port& port = ports[static_cast<std::size_t>(i)];
        port.name = "port " + std::to_string(i + 1);
        port.type = ValueType::None;
        port.visible = false;
        port.renamable = true;
    }
    return ports;
}

std::vector<Choice> repeatChoice(GroupRole role)
{
    if (role != GroupRole::Outputs)
        return {};
    return {{"Repeat", {"Off", "N times", "Each block", "Each line"}}};
}

std::vector<Number> repeatNumbers(GroupRole role)
{
    if (role != GroupRole::Outputs)
        return {};
    // "block size" chỉ dùng khi lặp theo khối, "split" khi lặp theo khối hoặc dòng. Ba số cuối là vị trí của port;
    // "split" trống = port đầu tiên cắt được, hai số kia trống = không dùng.
    return {{"rounds", -1, "", 10}, {"block size", -2, "", 16}, {"split", -3, ""}, {"rounds from", -3, ""}, {"stop when", -3, ""}};
}

std::vector<Toggle> joinToggles(GroupRole role)
{
    if (role != GroupRole::Outputs)
        return {};
    return {{"Join all rounds", false, false, false}, {"Join all blocks", true, false, false},
            {"Join all lines", true, false, false}, {"Skip failed rounds", false, false, false},
            {"Keep a table of rounds", false, false, false}};
}

}  // namespace

Piece pieceAt(const Bytes& data, const RepeatPlan& plan, std::size_t begin)
{
    if (plan.blockSize > 0) {
        const std::size_t end = std::min(data.size(), begin + plan.blockSize);
        return {begin, end, end};
    }
    const auto start = data.begin() + static_cast<std::ptrdiff_t>(begin);
    const auto line = static_cast<std::size_t>(std::find(start, data.end(), '\n') - data.begin());
    const std::size_t end = line > begin && line < data.size() && data[line - 1] == '\r' ? line - 1 : line;
    return {begin, end, std::min(data.size(), line + 1)};
}

GroupEndNode::GroupEndNode(GroupRole role)
    : Node(role == GroupRole::Inputs ? "Inputs" : "Outputs", BodyKind::None, slots<InputPort>(), slots<OutputPort>(), joinToggles(role),
           repeatChoice(role), repeatNumbers(role)),
      role_(role)
{
}

// stored() là danh sách các port đang dùng.
void GroupEndNode::storedChanged()
{
    for (int i = 0; i < maxGroupPorts; ++i) {
        const bool used = std::find(stored().begin(), stored().end(), i) != stored().end();
        showInput(i, used);
        showOutput(i, used);
    }
}

void GroupEndNode::choiceChanged()
{
    for (int i = 0; i < static_cast<int>(toggles().size()); ++i)
        showToggle(i, i < 3 ? choices()[0].selected == i + 1 : choices()[0].selected != 0);
}

bool GroupEndNode::contentsChanged(std::uint64_t computed)
{
    if (computed == contents_)
        return false;
    contents_ = computed;
    recompute();
    return true;
}

void GroupEndNode::setPlan(RepeatPlan plan)
{
    if (plan == plan_)
        return;
    plan_ = std::move(plan);
    if (!plan_.on) {
        wanted_ = 0;
        show({});
    }
    recompute();
}

void GroupEndNode::provide(int port, SharedBytes value, OutputState state)
{
    given_[static_cast<std::size_t>(port)] = {std::move(value), state};
    recompute();
}

std::string GroupEndNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const bool delivered = std::exchange(delivered_, false);
    for (int i = 0; i < maxGroupPorts; ++i) {
        const auto slot = static_cast<std::size_t>(i);
        if (given_[slot]) {
            passValue(given_[slot]->value, i);
            setOutputState(i, given_[slot]->state);
            continue;
        }
        if (!plan_.on || (role_ == GroupRole::Inputs && i != plan_.splitPort))
            passInput(i, i);
        // Port chưa có dữ liệu thì node bên kia chờ, thay vì nhận dữ liệu rỗng như thể đã nối dây.
        const bool missing = !connected[slot] && inputValue(i).empty();
        setOutputState(i, missing ? OutputState::Waiting : inputState(i));
    }
    if (stored().empty()) {
        setStatus("Add a port in the panel");
        return {};
    }
    if (!plan_.on)
        return {};
    if (role_ == GroupRole::Outputs)
        return repeat(out, delivered);
    if (plan_.splitPort >= 0) {
        const Bytes& data = inputValue(plan_.splitPort);
        Piece piece = pieceAt(data, plan_, 0);
        for (std::int64_t i = 0; i < piece_ && piece.next < data.size(); ++i)
            piece = pieceAt(data, plan_, piece.next);
        out[static_cast<std::size_t>(plan_.splitPort)] =
            Bytes(data.begin() + static_cast<std::ptrdiff_t>(piece.begin),
                  data.begin() + static_cast<std::ptrdiff_t>(piece.end));
    }
    return {};
}

std::string GroupEndNode::repeat(std::vector<Bytes>& out, bool delivered)
{
    bool waiting = false;
    for (int i = 0; i < maxGroupPorts; ++i) {
        waiting = waiting || (outputs()[i].visible && outputState(i) == OutputState::Waiting);
        setOutputState(i, OutputState::Waiting);
    }
    stopped_ = false;
    if (!source_) {
        recompute();
        return plan_.error;
    }
    RepeatRun next;
    if (plan_.error.empty())
        next = source_();
    if (done_ && plan_.error.empty() && doneKey_ == next.key) {
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = done_->values[i];
            setOutputState(static_cast<int>(i), done_->states[i]);
        }
        setStatus(done_->status);
        delivered_ = true;
        if (delivered)
            keepDependents();
        if (busy()) {
            if (runningKey_ != next.key || runningView_ != wanted_)
                progress_->cancel = true;
        } else if (wanted_ == 0) {
            show({});
        } else if (wanted_ != shown_.round) {
            start(std::move(next), wanted_);
        }
        return done_->error;
    }

    // Dữ liệu đã đổi: vòng đang xem là của dữ liệu cũ. Bên trong phải về vòng đầu rồi mới biết có chạy được không.
    wanted_ = 0;
    if (shown_.round != 0) {
        show({});
        recompute();
        return plan_.error;
    }
    // Vòng đầu còn chưa ra kết quả thì chưa lặp, trừ khi vòng lỗi được bỏ qua.
    if ((waiting && !(plan_.skip && next.ready)) || !plan_.error.empty()) {
        if (busy())
            progress_->cancel = true;
        return plan_.error;
    }
    if (busy()) {
        // Đang chạy với dữ liệu cũ thì dừng, xong sẽ tính lại, xem jobDone().
        if (runningKey_ != next.key)
            progress_->cancel = true;
        return {};
    }
    if (stoppedKey_ == next.key) {
        stopped_ = true;
        setStatus("Stopped");
        return {};
    }
    stoppedKey_.clear();
    start(std::move(next), 0);
    return {};
}

void GroupEndNode::start(RepeatRun next, std::int64_t view)
{
    runningKey_ = std::move(next.key);
    runningView_ = view;
    running_ = std::make_shared<RepeatResult>();
    progress_ = std::make_shared<RepeatProgress>();
    progress_->rounds = view > 0 ? view : next.rounds;
    startJob([run = std::move(next.run), result = running_, progress = progress_, view](const std::stop_token& stop) {
        const std::stop_callback cancel(stop, [&] { progress->cancel = true; });
        *result = run(*progress, view);
        return JobResult{};
    });
}

void GroupEndNode::jobDone(JobResult)
{
    if (!progress_->cancel && runningView_ > 0) {
        show({runningView_, std::move(running_->kept)});
    } else if (!progress_->cancel) {
        done_ = running_;
        doneKey_ = std::move(runningKey_);
    }
    running_.reset();
    recompute();
}

void GroupEndNode::view(std::int64_t round)
{
    wanted_ = std::clamp<std::int64_t>(round, 0, std::max<std::int64_t>(viewable() - 1, 0));
    recompute();
}

void GroupEndNode::show(RoundView view)
{
    if (view.round == shown_.round)
        return;
    shown_ = std::move(view);
    viewChanged_ = true;
}

void GroupEndNode::showPiece(std::int64_t round)
{
    piece_ = round;
    recompute();
}

std::string GroupEndNode::act()
{
    if (busy() && runningView_ > 0) {
        wanted_ = shown_.round;
        progress_->cancel = true;
    } else if (busy()) {
        stoppedKey_ = runningKey_;
        progress_->cancel = true;
    } else {
        stoppedKey_.clear();
        recompute();
    }
    return {};
}

std::string GroupEndNode::progress() const
{
    if (!busy())
        return {};
    return "Round " + std::to_string(progress_->round) + " of " + std::to_string(progress_->rounds);
}
