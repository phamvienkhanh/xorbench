#pragma once

#include <atomic>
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

struct GroupTestResult {
    std::string error;
    std::string status{};
    std::vector<Bytes> values{};  // của từng output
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
