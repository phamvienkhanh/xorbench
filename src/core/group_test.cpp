#include "core/group_test.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <utility>

bool GroupTestNode::chosen() const
{
    return std::all_of(groupNumbers().begin(), groupNumbers().end(), [this](int i) { return numbers()[i].value.has_value(); });
}

void GroupTestNode::mapGroups(const std::function<int(std::int64_t)>& map)
{
    for (const int i : groupNumbers()) {
        const int id = numbers()[i].value ? map(*numbers()[i].value) : 0;
        setNumber(i, id == 0 ? std::nullopt : std::optional<std::int64_t>(id));
    }
}

bool GroupTestNode::groupsChanged(std::uint64_t computed)
{
    if (computed == groups_)
        return false;
    groups_ = computed;
    recompute();
    return true;
}

std::string GroupTestNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const bool delivered = std::exchange(delivered_, false);
    for (int i = 0; i < static_cast<int>(out.size()); ++i)
        setOutputState(i, OutputState::Waiting);
    const auto stop = [this] {
        if (busy())
            progress_->repeat.cancel = true;
    };
    if (!chosen()) {
        stop();
        setStatus("Choose a group in the panel");
        return {};
    }
    if (!source_) {
        recompute();
        return {};
    }
    GroupTestRun next = source_();
    if (!next.error.empty()) {
        stop();
        return next.error;
    }
    if (done_ && doneKey_ == next.key) {
        stop();
        for (std::size_t i = 0; i < done_->values.size(); ++i) {
            out[i] = done_->values[i];
            setOutputState(static_cast<int>(i), OutputState::Ready);
        }
        setStatus(done_->status);
        delivered_ = true;
        if (delivered)
            keepDependents();
        return done_->error;
    }
    if (busy()) {
        // Đang chạy với nhóm cũ thì dừng, xong sẽ tính lại, xem jobDone().
        if (runningKey_ != next.key)
            progress_->repeat.cancel = true;
        return {};
    }
    runningKey_ = std::move(next.key);
    running_ = std::make_shared<GroupTestResult>();
    progress_ = std::make_shared<GroupTestProgress>();
    progress_->total = next.total;
    startJob([run = std::move(next.run), result = running_, progress = progress_](const std::stop_token& token) {
        const std::stop_callback cancel(token, [&] { progress->repeat.cancel = true; });
        const BackgroundWork here([&] { return progress->repeat.cancel.load(); });
        *result = run(*progress);
        return JobResult{};
    });
    return {};
}

void GroupTestNode::jobDone(JobResult)
{
    if (!progress_->repeat.cancel) {
        done_ = std::move(running_);
        doneKey_ = std::move(runningKey_);
    }
    running_.reset();
    recompute();
}

std::string GroupTestNode::act()
{
    setNumber(seedNumber(), static_cast<std::int64_t>(std::random_device{}() & 0x7FFFFFFFU));
    return {};
}

std::string GroupTestNode::progress() const
{
    return busy() ? "Test " + std::to_string(std::min(progress_->done + 1, progress_->total)) + " of " + std::to_string(progress_->total) : "";
}

DecryptionTestNode::DecryptionTestNode()
    : GroupTestNode("Check Decryption", BodyKind::None, {}, {{"ok", ValueType::Bool}, {"failure", ValueType::Text}}, {}, {},
                    {{"encrypt group", -2, ""}, {"decrypt group", -2, ""}, {"plaintext", -2, ""}, {"encrypted", -2, ""},
                     {"ciphertext", -2, ""}, {"decrypted", -2, ""}, {"tests", -1, "100", 100}, {"seed", -2, "", 1}})
{
}

const std::vector<int>& DecryptionTestNode::groupNumbers() const
{
    static const std::vector<int> groups = {EncryptGroup, DecryptGroup};
    return groups;
}

const std::vector<int>& DecryptionTestNode::portNumbers(int group) const
{
    static const std::vector<int> encrypt = {Plaintext, Encrypted};
    static const std::vector<int> decrypt = {Ciphertext, Decrypted};
    return group == EncryptGroup ? encrypt : decrypt;
}

std::string shareText(double share)
{
    char text[16];
    std::snprintf(text, sizeof text, "%.1f%%", share < 1 ? std::min(share * 100, 99.9) : 100.0);
    return text;
}

int Diffusion::full() const
{
    const auto found = std::find_if(rounds.begin(), rounds.end(), [](const Round& round) { return round.linked == 1; });
    return found == rounds.end() ? 0 : static_cast<int>(found - rounds.begin()) + 1;
}

DiffusionTestNode::DiffusionTestNode()
    : GroupTestNode("Diffusion Test", BodyKind::None, {}, {{"report", ValueType::Text}}, {}, {},
                    {{"group", -2, ""}, {"input", -2, ""}, {"output", -2, ""}, {"samples", -1, "100", 100}, {"seed", -2, "", 1}})
{
}

const std::vector<int>& DiffusionTestNode::groupNumbers() const
{
    static const std::vector<int> groups = {Group};
    return groups;
}

const std::vector<int>& DiffusionTestNode::portNumbers(int) const
{
    static const std::vector<int> ports = {Input, Output};
    return ports;
}

std::string probabilityText(std::int64_t count, std::int64_t total, const char* unit)
{
    std::string text = std::to_string(count) + " of " + std::to_string(total) + " " + unit;
    if (count == 0 || total == 0)
        return text;
    const double p = static_cast<double>(count) / static_cast<double>(total);
    char number[48];
    std::snprintf(number, sizeof number, ", p = %.4g = 2^%.2f", p, std::log2(p));
    return text + number;
}

DifferentialTestNode::DifferentialTestNode()
    : GroupTestNode("Differential Test", BodyKind::None, {{"difference", ValueType::Bytes, InputKind::Hex}, {"expected", ValueType::Bytes, InputKind::Hex}},
                    {{"probability", ValueType::Text}, {"best difference", ValueType::Bytes}, {"report", ValueType::Text}}, {{"Every input"}}, {},
                    {{"group", -2, ""}, {"input", -2, ""}, {"output", -2, ""}, {"pairs", -1, "10000", 10000}, {"seed", -2, "", 1}})
{
}

const std::vector<int>& DifferentialTestNode::groupNumbers() const
{
    static const std::vector<int> groups = {Group};
    return groups;
}

const std::vector<int>& DifferentialTestNode::portNumbers(int) const
{
    static const std::vector<int> ports = {Input, Output};
    return ports;
}

double LinearCounts::bias(std::size_t round, std::size_t key) const
{
    return static_cast<double>(holds[round][key]) / static_cast<double>(samples) - 0.5;
}

LinearTestNode::LinearTestNode()
    : GroupTestNode("Linear Test", BodyKind::None,
                    {{"input mask", ValueType::Bytes, InputKind::Hex}, {"output mask", ValueType::Bytes, InputKind::Hex}},
                    {{"bias", ValueType::Text}, {"report", ValueType::Text}}, {{"Every input"}}, {},
                    {{"group", -2, ""}, {"input", -2, ""}, {"output", -2, ""}, {"samples", -1, "10000", 10000}, {"keys", -1, "1", 1},
                     {"seed", -2, "", 1}})
{
}

const std::vector<int>& LinearTestNode::groupNumbers() const
{
    static const std::vector<int> groups = {Group};
    return groups;
}

const std::vector<int>& LinearTestNode::portNumbers(int) const
{
    static const std::vector<int> ports = {Input, Output};
    return ports;
}

LastRoundAttackNode::LastRoundAttackNode()
    : GroupTestNode("Last Round Attack", BodyKind::None,
                    {{"key bits", ValueType::Bytes, InputKind::Hex},
                     {"difference", ValueType::Bytes, InputKind::Hex},
                     {"expected", ValueType::Bytes, InputKind::Hex},
                     {"check mask", ValueType::Bytes, InputKind::Hex},
                     {"input mask", ValueType::Bytes, InputKind::Hex, {}, false},
                     {"output mask", ValueType::Bytes, InputKind::Hex, {}, false}},
                    {{"key", ValueType::Bytes}, {"ranking", ValueType::Text}}, {}, {{"Method", {"Differential", "Linear"}}},
                    {{"encrypt group", -2, ""}, {"plaintext", -2, ""}, {"ciphertext", -2, ""}, {"undo group", -2, ""}, {"undo input", -2, ""},
                     {"undo key", -2, ""}, {"undo output", -2, ""}, {"pairs", -1, "5000", 5000}, {"seed", -2, "", 1}})
{
}

const std::vector<int>& LastRoundAttackNode::groupNumbers() const
{
    static const std::vector<int> groups = {EncryptGroup, UndoGroup};
    return groups;
}

const std::vector<int>& LastRoundAttackNode::portNumbers(int group) const
{
    static const std::vector<int> encrypt = {Plaintext, Ciphertext};
    static const std::vector<int> undo = {UndoInput, UndoKey, UndoOutput};
    return group == EncryptGroup ? encrypt : undo;
}

void LastRoundAttackNode::choiceChanged()
{
    const bool differential = choices()[0].selected == Differential;
    for (const int i : {Difference, Expected, CheckMask})
        showInput(i, differential);
    for (const int i : {InputMask, OutputMask})
        showInput(i, !differential);
}

IntegralTestNode::IntegralTestNode()
    : GroupTestNode("Integral Test", BodyKind::None, {{"active", ValueType::Text, InputKind::Line, toBytes("0")}},
                    {{"report", ValueType::Text}, {"last balanced round", ValueType::Number}}, {}, {{"Element size", {"1 bit", "2 bits", "3 bits", "4 bits", "5 bits", "6 bits", "7 bits", "8 bits", "16 bits"}, 7}},
                    {{"group", -2, ""}, {"input", -2, ""}, {"output", -2, ""}, {"seed", -2, "", 1}})
{
}

const std::vector<int>& IntegralTestNode::groupNumbers() const
{
    static const std::vector<int> groups = {Group};
    return groups;
}

const std::vector<int>& IntegralTestNode::portNumbers(int) const
{
    static const std::vector<int> ports = {Input, Output};
    return ports;
}

ActiveSboxesNode::ActiveSboxesNode()
    : GroupTestNode("Active S-boxes", BodyKind::None, {}, {{"report", ValueType::Text}, {"active", ValueType::Number}}, {}, {{"Count", {"Whole elements", "Bits"}}},
                    {{"group", -2, ""}, {"seed", -2, "", 1}})
{
}

const std::vector<int>& ActiveSboxesNode::groupNumbers() const
{
    static const std::vector<int> groups = {Group};
    return groups;
}

const std::vector<int>& ActiveSboxesNode::portNumbers(int) const
{
    static const std::vector<int> ports = {};
    return ports;
}
