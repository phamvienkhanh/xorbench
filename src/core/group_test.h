#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/group_end.h"
#include "core/node.h"

struct GroupTestProgress {
    RepeatProgress repeat;  // chỉ dùng để hủy
    std::atomic<std::int64_t> done = 0;
    std::int64_t total = 0;
};

// Đổi một bit vào thì những bit nào của kết quả đổi theo. Bit 0 là bit cao nhất của byte đầu tiên.
struct Diffusion {
    struct Round {
        std::vector<std::uint16_t> changed;  // [bit vào * outputs + bit ra]: số lần bit ra đổi
        double average = 0;                  // tỉ lệ bit ra đổi, từ 0 tới 1
        int weakest = 0;                     // bit vào làm đổi ít bit ra nhất
        double weakestShare = 0;
        double linked = 0;  // tỉ lệ cặp bit vào, bit ra có ảnh hưởng, tức là đổi ít nhất một lần
    };
    int inputs = 0;
    int outputs = 0;
    int samples = 0;
    std::vector<Round> rounds{};  // sau từng vòng của nhóm lặp; nhóm không lặp thì chỉ có một

    // Số vòng ít nhất để mọi bit vào ảnh hưởng mọi bit ra, 0 = chưa đủ vòng.
    int full() const;
};

// "49.8%". Chưa đủ 100% thì không làm tròn thành 100%.
std::string shareText(double share);

// Hiệu ra hay gặp sau từng vòng, của node Differential Test.
struct OutputDifferences {
    struct Round {
        std::int64_t expected = 0;                            // số cặp ra đúng hiệu mong đợi
        std::vector<std::pair<Bytes, std::int64_t>> common;  // hay gặp nhất trước, tối đa 10
    };
    std::int64_t pairs = 0;
    std::vector<Round> rounds{};
};

// Xấp xỉ tuyến tính đúng bao nhiêu lần sau từng vòng, của node Linear Test.
struct LinearCounts {
    std::int64_t samples = 0;  // với mỗi khóa
    int keys = 0;
    std::vector<std::vector<std::int64_t>> holds{};  // [vòng][khóa]: số input mà mặt nạ vào và mặt nạ ra cùng tính chẵn lẻ

    double bias(std::size_t round, std::size_t key) const;  // từ -0.5 tới 0.5
};

// Điểm của từng khóa đoán, của node Last Round Attack. Cao hơn là giống khóa đúng hơn.
struct KeyRanking {
    std::vector<std::pair<Bytes, double>> keys;  // điểm cao nhất trước
    int realRank = 0;                            // thứ hạng của khóa đang nối vào nhóm lùi một vòng, đếm từ 1; 0 = không biết
};

// Tính chất của từng phần tử output sau từng vòng, của node Integral Test.
struct Integral {
    enum class Kind : char { Constant = 'C', All = 'A', Balanced = 'B', Unknown = '?' };
    std::int64_t inputs = 0;
    std::vector<std::vector<Kind>> rounds{};  // [vòng][phần tử]
};

// "268 of 10000 pairs, p = 0.0268 = 2^-5.22".
std::string probabilityText(std::int64_t count, std::int64_t total, const char* unit);

struct GroupTestResult {
    std::string error;
    std::string status{};
    std::vector<Bytes> values{};  // của từng output
    std::shared_ptr<const Diffusion> diffusion{};
    std::shared_ptr<const OutputDifferences> differences{};
    std::shared_ptr<const LinearCounts> linear{};
    std::shared_ptr<const KeyRanking> ranking{};
    std::shared_ptr<const Integral> integral{};
};

// Một lần chạy thử trên bản sao của các nhóm. Hai lần có cùng key thì cho cùng kết quả.
struct GroupTestRun {
    std::string error;  // khác rỗng thì không chạy được
    std::string key{};
    std::int64_t total = 0;
    std::function<GroupTestResult(GroupTestProgress&)> run{};
};

// Node chạy thử các nhóm khác nhiều lần ở nền. Nhóm được nhớ bằng id trong numbers(), xem project/group_test.h.
class GroupTestNode : public Node {
public:
    // Vị trí trong numbers() của các id nhóm.
    virtual const std::vector<int>& groupNumbers() const = 0;
    // Vị trí của các port thuộc nhóm ở number `group`. Đổi nhóm thì phải chọn lại.
    virtual const std::vector<int>& portNumbers(int group) const = 0;
    bool chosen() const;  // đã chọn đủ nhóm
    // Nhóm đổi id khi nạp hoặc chép; map trả về 0 nếu nhóm không còn.
    void mapGroups(const std::function<int(std::int64_t)>& map);

    // Tạo một lần chạy từ trạng thái hiện tại của graph. Chỉ dùng được trong một lần evaluate, nên phải gỡ ra sau đó.
    void setSource(std::function<GroupTestRun()> source) { source_ = std::move(source); }
    // Mốc tính mới nhất của các nhóm được thử. Khác lần trước thì tính lại. Trả về có phải tính lại không.
    bool groupsChanged(std::uint64_t computed);

    // Kết quả đang được đưa ra, nullptr nếu chưa chạy xong với nhóm hiện tại.
    std::shared_ptr<const GroupTestResult> result() const { return delivered_ ? done_ : nullptr; }

    const char* actionLabel() const override { return "New random data"; }
    bool actsInGroup() const override { return false; }
    bool canAct() const override { return chosen(); }
    std::string progress() const override;

protected:
    using Node::Node;
    virtual int seedNumber() const = 0;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string act() override;
    void jobDone(JobResult result) override;

    std::function<GroupTestRun()> source_;
    std::uint64_t groups_ = 0;
    std::shared_ptr<GroupTestProgress> progress_;
    std::shared_ptr<GroupTestResult> running_;
    std::string runningKey_;
    std::shared_ptr<const GroupTestResult> done_;
    std::string doneKey_;
    bool delivered_ = false;
};

// Mã hóa rồi giải mã có ra lại dữ liệu ban đầu không.
class DecryptionTestNode : public GroupTestNode {
public:
    // Các port là vị trí trong nhóm, trống = port đầu tiên.
    enum { EncryptGroup, DecryptGroup, Plaintext, Encrypted, Ciphertext, Decrypted, Tests, Seed };
    enum { Ok, Failure };

    DecryptionTestNode();
    const std::vector<int>& groupNumbers() const override;
    const std::vector<int>& portNumbers(int group) const override;

private:
    int seedNumber() const override { return Seed; }
};

// Mỗi bit của một input lan ra output nhanh tới đâu, sau từng vòng.
class DiffusionTestNode : public GroupTestNode {
public:
    enum { Group, Input, Output, Samples, Seed };

    DiffusionTestNode();
    const std::vector<int>& groupNumbers() const override;
    const std::vector<int>& portNumbers(int group) const override;

private:
    int seedNumber() const override { return Seed; }
};

// Một hiệu ở input đi tới những hiệu nào ở output, sau từng vòng.
class DifferentialTestNode : public GroupTestNode {
public:
    enum { Group, Input, Output, Pairs, Seed };
    enum { Difference, Expected };  // input
    enum { Probability, Best, Report };
    static constexpr int everyInput = 0;  // công tắc

    DifferentialTestNode();
    const std::vector<int>& groupNumbers() const override;
    const std::vector<int>& portNumbers(int group) const override;

private:
    int seedNumber() const override { return Seed; }
};

// Độ lệch của một xấp xỉ tuyến tính giữa input và output, sau từng vòng.
class LinearTestNode : public GroupTestNode {
public:
    enum { Group, Input, Output, Samples, Keys, Seed };
    enum { InputMask, OutputMask };  // input
    enum { Bias, Report };
    static constexpr int everyInput = 0;  // công tắc

    LinearTestNode();
    const std::vector<int>& groupNumbers() const override;
    const std::vector<int>& portNumbers(int group) const override;

private:
    int seedNumber() const override { return Seed; }
};

// Tìm một phần khóa của vòng cuối: đoán từng giá trị, lùi một vòng, rồi đếm cặp đúng hiệu hoặc đo độ lệch.
class LastRoundAttackNode : public GroupTestNode {
public:
    enum { EncryptGroup, Plaintext, Ciphertext, UndoGroup, UndoInput, UndoKey, UndoOutput, Pairs, Seed };
    enum { KeyBits, Difference, Expected, CheckMask, InputMask, OutputMask };  // input
    enum { Key, Ranking };
    enum { Differential, Linear };  // lựa chọn Method

    LastRoundAttackNode();
    const std::vector<int>& groupNumbers() const override;
    const std::vector<int>& portNumbers(int group) const override;

private:
    int seedNumber() const override { return Seed; }
    void choiceChanged() override;
};

// Cho vài phần tử của input chạy qua mọi giá trị rồi XOR mọi output lại (tấn công Square).
class IntegralTestNode : public GroupTestNode {
public:
    enum { Group, Input, Output, Seed };
    enum { Active };  // input
    enum { Report, LastBalanced };

    IntegralTestNode();
    const std::vector<int>& groupNumbers() const override;
    const std::vector<int>& portNumbers(int group) const override;

private:
    int seedNumber() const override { return Seed; }
};

// Chặn dưới số S-box hoạt động của mọi đường đi vi sai và tuyến tính, đếm theo từng phần tử của state như wide trail.
// Chỉ đọc nhóm dựng bằng S-box, Permutation theo phần tử, Matrix và XOR, không chạy nhóm.
class ActiveSboxesNode : public GroupTestNode {
public:
    enum { Group, Seed };
    enum { Report, Active };
    enum { Count };                  // choice
    enum { WholeElements, Bits };  // các giá trị của Count

    ActiveSboxesNode();
    const std::vector<int>& groupNumbers() const override;
    const std::vector<int>& portNumbers(int group) const override;
    const char* actionLabel() const override { return nullptr; }
    bool canAct() const override { return false; }

private:
    int seedNumber() const override { return Seed; }
};
