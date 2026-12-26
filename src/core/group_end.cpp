#include "core/group_end.h"

#include <algorithm>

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
    return {{"Repeat", {"Off", "N times", "Each block"}}};
}

std::vector<Number> repeatNumbers(GroupRole role)
{
    if (role != GroupRole::Outputs)
        return {};
    // "block size" và "split" chỉ dùng khi lặp theo khối. Ba số cuối là vị trí của port;
    // "split" trống = port đầu tiên cắt được, hai số kia trống = không dùng.
    return {{"rounds", -1, "", 10}, {"block size", -2, "", 16}, {"split", -3, ""}, {"rounds from", -3, ""}, {"stop when", -3, ""}};
}

std::vector<Toggle> joinToggles(GroupRole role)
{
    if (role != GroupRole::Outputs)
        return {};
    return {{"Join all rounds", false, false, false}, {"Join all blocks", true, false, false}};
}

}  // namespace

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
        showToggle(i, choices()[0].selected == i + 1);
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
    recompute();
}

void GroupEndNode::provide(int port, Bytes value, OutputState state)
{
    given_[static_cast<std::size_t>(port)] = state;
    setLocal(port, std::move(value));
}

std::string GroupEndNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    for (int i = 0; i < maxGroupPorts; ++i) {
        const auto slot = static_cast<std::size_t>(i);
        out[slot] = inputValue(i);
        // Port chưa có dữ liệu thì node bên kia chờ, thay vì nhận dữ liệu rỗng như thể đã nối dây.
        const bool missing = !connected[slot] && inputValue(i).empty();
        setOutputState(i, given_[slot] ? *given_[slot] : missing ? OutputState::Waiting : inputState(i));
    }
    if (stored().empty()) {
        setStatus("Add a port in the panel");
        return {};
    }
    if (!plan_.on)
        return {};
    if (role_ == GroupRole::Outputs)
        return repeat(out);
    if (plan_.blockPort >= 0) {
        Bytes& data = out[static_cast<std::size_t>(plan_.blockPort)];
        data.resize(std::min(data.size(), plan_.blockSize));
    }
    return {};
}

std::string GroupEndNode::repeat(std::vector<Bytes>& out)
{
    bool waiting = false;
    for (int i = 0; i < maxGroupPorts; ++i) {
        waiting = waiting || (outputs()[i].visible && outputState(i) == OutputState::Waiting);
        out[static_cast<std::size_t>(i)].clear();
        setOutputState(i, OutputState::Waiting);
    }
    stopped_ = false;
    // Vòng đầu còn chưa ra kết quả thì chưa lặp.
    if (waiting || !plan_.error.empty()) {
        if (busy())
            progress_->cancel = true;
        return plan_.error;
    }
    if (!source_) {
        recompute();
        return {};
    }

    RepeatRun next = source_();
    if (done_ && doneKey_ == next.key) {
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = done_->values[i];
            setOutputState(static_cast<int>(i), done_->states[i]);
        }
        setStatus(done_->status);
        return done_->error;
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
    runningKey_ = std::move(next.key);
    running_ = std::make_shared<RepeatResult>();
    progress_ = std::make_shared<RepeatProgress>();
    progress_->rounds = next.rounds;
    startJob([run = std::move(next.run), result = running_, progress = progress_](const std::stop_token& stop) {
        const std::stop_callback cancel(stop, [&] { progress->cancel = true; });
        *result = run(*progress);
        return JobResult{};
    });
    return {};
}

void GroupEndNode::jobDone(JobResult)
{
    if (!progress_->cancel) {
        done_ = running_;
        doneKey_ = std::move(runningKey_);
    }
    running_.reset();
    recompute();
}

std::string GroupEndNode::act()
{
    if (busy()) {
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
