#pragma once

#include <atomic>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/node.h"

inline constexpr int maxGroupPorts = 16;

// Nhóm được chạy lặp lại ra sao, tính từ các lựa chọn trên node Outputs. Xem project/repeat.h.
struct RepeatPlan {
    bool on = false;
    std::string error;
    std::int64_t rounds = 0;  // khi cắt khối thì tính theo dữ liệu lúc chạy
    int splitPort = -1;       // input được cắt ra, mỗi vòng một phần; -1 = không cắt
    std::size_t blockSize = 0;  // 0 = cắt theo dòng
    int roundsPort = -1;      // input cho số vòng, thay cho rounds; -1 = không dùng
    int stopPort = -1;        // output bool: vòng nào ra true thì dừng ở đó; -1 = chạy đủ số vòng
    bool join = false;    // ghép kết quả của mọi vòng, thay vì lấy của vòng cuối
    bool varies = false;  // bên trong có node Previous Round hoặc Round Number của nhóm này

    bool operator==(const RepeatPlan&) const = default;
};

// Phần dữ liệu của một vòng, và chỗ bắt đầu phần sau. Hết dữ liệu khi next == data.size().
struct Piece {
    std::size_t begin;
    std::size_t end;
    std::size_t next;
};
Piece pieceAt(const Bytes& data, const RepeatPlan& plan, std::size_t begin);

struct RepeatProgress {
    std::atomic<bool> cancel = false;
    std::atomic<std::int64_t> round = 0;
    std::int64_t rounds = 0;
};

struct RepeatResult {
    std::string error;
    std::vector<Bytes> values;
    std::vector<OutputState> states;
    std::string status{};
};

// Một lần chạy lặp trên bản sao của nhóm. Hai lần có cùng key thì cho cùng kết quả.
struct RepeatRun {
    std::string key;
    std::int64_t rounds;
    std::function<RepeatResult(RepeatProgress&)> run;
};

// Node chuyển tiếp ở ranh giới của nhóm. Khi nhóm được lặp, Inputs cho bên trong thấy dữ liệu của vòng đầu,
// còn Outputs chạy các vòng ở nền rồi đưa ra kết quả.
class GroupEndNode : public Node {
public:
    explicit GroupEndNode(GroupRole role);
    GroupRole groupRole() const override { return role_; }

    // Nút Stop khi đang lặp, Run again khi đã bị dừng.
    const char* actionLabel() const override { return busy() ? "Stop" : stopped_ ? "Run again" : nullptr; }
    bool canAct() const override { return true; }
    std::string progress() const override;

    void setPlan(RepeatPlan plan);
    // Tạo một lần chạy từ trạng thái hiện tại của graph. Chỉ dùng được trong một lần evaluate, nên phải gỡ ra sau đó.
    void setSource(std::function<RepeatRun()> source) { source_ = std::move(source); }
    // Đặt giá trị của một port mà không cần dây, kể cả giá trị rỗng.
    void provide(int port, Bytes value, OutputState state);
    // Mốc tính mới nhất của các node bên trong. Khác lần trước thì tính lại, vì có node chỉ ảnh hưởng tới vòng sau,
    // không nối tới đây. Trả về có phải tính lại không.
    bool contentsChanged(std::uint64_t computed);

private:
    bool needsInput(int) const override { return false; }
    void storedChanged() override;
    void choiceChanged() override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string repeat(std::vector<Bytes>& out);
    std::string act() override;
    void jobDone(JobResult result) override;

    GroupRole role_;
    std::array<std::optional<OutputState>, maxGroupPorts> given_;

    RepeatPlan plan_;
    std::function<RepeatRun()> source_;
    std::shared_ptr<RepeatProgress> progress_;
    std::shared_ptr<RepeatResult> running_;
    std::string runningKey_;
    std::shared_ptr<RepeatResult> done_;
    std::string doneKey_;
    std::string stoppedKey_;  // người dùng đã dừng lần chạy này, không tự chạy lại
    bool stopped_ = false;
    std::uint64_t contents_ = 0;
};
