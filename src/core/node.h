#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

#include "core/function.h"
#include "core/value.h"

// Giá trị của input được lấy từ đâu khi port chưa nối.
enum class InputKind {
    Data,      // chỉ nhận qua dây
    Hex,       // người dùng nhập byte dạng hex
    Text,      // người dùng nhập text
    Line,      // text ngắn trên một dòng, ví dụ một con số
    OpenPath,  // đường dẫn file để đọc
    SavePath,  // đường dẫn file để ghi
};

// Phần thân node nên hiển thị gì. Editor lo việc vẽ.
enum class BodyKind {
    Preview,  // một dòng tóm tắt output
    Path,     // nút chọn đường dẫn
    Hex,      // lưới byte
    Text,     // đoạn text
    Group,    // nút mở nhóm
    Note,     // khung ghi chú nằm sau các node: name() là chữ, hai number là kích thước, choice là màu
    Chart,    // biểu đồ của byteCounts()
    None,
};

struct InputPort {
    std::string name;  // cố định, dùng để lưu giá trị và dây trong file project
    ValueType type;
    InputKind kind;
    Bytes local{};  // giá trị dùng khi port chưa nối
    bool visible = true;  // port không dùng với lựa chọn hiện tại thì ẩn
    bool renamable = false;
    std::string label{};  // tên người dùng đặt; rỗng thì hiện name
    bool nextRound = false;  // giữ giá trị cho vòng lặp sau nên được nối ngược; node không nhận giá trị này khi tính

    const std::string& shownName() const { return label.empty() ? name : label; }
};

// Node phía sau có dùng được output này không.
enum class OutputState {
    Ready,
    Waiting,   // chưa có giá trị: node đang lỗi, đang chờ hoặc chưa biết điều kiện
    Inactive,  // thuộc nhánh không được chọn; các node phía sau không chạy
};

struct OutputPort {
    std::string name;  // cố định, dùng để lưu dây trong file project
    ValueType type;
    bool visible = true;
    bool renamable = false;
    std::string label{};  // tên người dùng đặt; rỗng thì hiện name

    const std::string& shownName() const { return label.empty() ? name : label; }
};

struct Toggle {
    std::string label;
    bool on = false;
    bool actsOutside = false;  // khi bật, node tự tác động ra ngoài app (ví dụ ghi file)
    bool visible = true;
};

// Thuộc tính chọn một trong nhiều giá trị.
struct Choice {
    std::string label;
    std::vector<std::string> options;
    int selected = 0;
    bool visible = true;

    const std::string& value() const { return options[selected]; }
};

// Thuộc tính kiểu số nguyên của một output, chỉ sửa trong panel. Output ẩn thì số cũng ẩn.
struct Number {
    std::string label;
    int output;  // số âm = không thuộc output nào, chỉ hiện ở chỗ panel tự vẽ
    std::string hint;  // nghĩa của việc để trống
    std::optional<std::int64_t> value{};
};

// Vai trò trong một nhóm node, xem project/group.h.
enum class GroupRole {
    None,
    Shell,    // khung hiện bên ngoài nhóm
    Inputs,   // chuyển dữ liệu từ ngoài vào
    Outputs,  // chuyển dữ liệu từ trong ra
};

// Vai trò trong một giao thức, xem project/protocol.h.
enum class ProtocolRole {
    None,
    Party,    // khung chứa các node của một bên
    Send,     // đưa dữ liệu ra mạng
    Receive,  // lấy dữ liệu từ mạng
};

// Đánh dấu luồng này đang tính hộ ở nền trong lúc đối tượng còn tồn tại. compute() nào có thể chờ lâu thì
// hỏi stopAsked() để dừng sớm.
class BackgroundWork {
public:
    explicit BackgroundWork(std::function<bool()> stop) : stop_(std::move(stop)), outer_(std::exchange(current_, this)) {}
    ~BackgroundWork() { current_ = outer_; }
    BackgroundWork(const BackgroundWork&) = delete;
    BackgroundWork& operator=(const BackgroundWork&) = delete;

    static bool active() { return current_ != nullptr; }
    static bool stopAsked() { return current_ != nullptr && current_->stop_(); }

private:
    std::function<bool()> stop_;
    BackgroundWork* outer_;
    static inline thread_local BackgroundWork* current_ = nullptr;
};

// Lớp cha của mọi node: giữ port, giá trị, lỗi. Lớp con chỉ viết logic.
class Node {
public:
    // Kết quả của việc chạy nền: error rỗng thì value trở thành stored().
    struct JobResult {
        std::string error;
        Bytes value;
    };

    // Việc đang chạy nền được yêu cầu dừng, nhưng có việc không dừng giữa chừng được, nên không chờ ở đây.
    virtual ~Node()
    {
        stop_.request_stop();
        if (job_.valid())
            leaveJob(std::move(job_));
    }
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;

    const std::string& title() const { return title_; }  // tên loại node, không đổi
    virtual std::string label() const { return title_; }  // tên hiển thị, có thể kèm mode và cỡ khóa
    const std::string& name() const { return name_; }  // tên người dùng đặt cho node, hoặc chữ của ghi chú
    virtual bool isSource() const { return false; }  // nơi dữ liệu bắt đầu, tiêu đề kèm tên port mà nó nối tới
    virtual GroupRole groupRole() const { return GroupRole::None; }
    virtual ProtocolRole protocolRole() const { return ProtocolRole::None; }
    // Node nhận mọi kiểu dữ liệu, nhưng các input phải cùng kiểu và output theo kiểu đó. Kiểu theo dây, xem Graph.
    virtual bool adaptsType() const { return false; }
    virtual bool takesShort() const { return true; }  // false: node adaptsType() này chỉ nhận bytes và text
    BodyKind body() const { return body_; }
    virtual bool comparesInputs() const { return false; }  // xem được hai input đầu cạnh nhau
    const std::vector<InputPort>& inputs() const { return inputs_; }
    const std::vector<OutputPort>& outputs() const { return outputs_; }
    const std::vector<Toggle>& toggles() const { return toggles_; }
    const std::vector<Choice>& choices() const { return choices_; }
    const std::vector<Number>& numbers() const { return numbers_; }

    // Số lần xuất hiện của 256 giá trị byte, cho BodyKind::Chart.
    virtual const std::vector<std::size_t>& byteCounts() const
    {
        static const std::vector<std::size_t> none(256);
        return none;
    }

    // Node chạy code: những gì lần chạy gần nhất để lại. stored() khi đó là FunctionSetup, xem core/function.h.
    virtual const CodeRun* codeRun() const { return nullptr; }
    // Đoạn code của node là một đoạn đã được phép chạy, xem core/code_trust.h. codeKey() giống nhau khi code giống hệt.
    virtual std::string codeKey() const { return {}; }
    virtual bool codeAllowed() const { return true; }

    // Giá trị do nút hành động tạo ra (ví dụ byte ngẫu nhiên), được lưu cùng project.
    const Bytes& stored() const { return stored_; }

    // Giá trị input đang có hiệu lực (từ dây hoặc local) và output của lần tính gần nhất.
    const Bytes& inputValue(int i) const { return *inputValues_[i]; }
    const Bytes& outputValue(int i) const { return *outputValues_[i]; }
    const SharedBytes& sharedInput(int i) const { return inputValues_[i]; }  // giữ được sau khi node đổi hoặc bị xóa
    const SharedBytes& sharedOutput(int i) const { return outputValues_[i]; }
    const std::string& error() const { return error_; }
    const std::string& status() const { return status_; }
    unsigned revision() const { return revision_; }  // tăng mỗi khi output đổi
    std::uint64_t computed() const { return computed_; }  // mốc của lần tính gần nhất, lần sau luôn lớn hơn lần trước
    bool busy() const { return job_.valid(); }  // đang chạy nền
    double took() const { return took_; }  // thời gian của lần tính gần nhất, mili giây, kể cả phần chạy nền
    bool waiting() const { return waiting_; }  // node phía trước đang lỗi
    bool inactive() const { return inactive_; }  // nằm ở nhánh không được chọn
    virtual bool canAct() const { return !waiting_ && !inactive_ && !busy(); }
    OutputState outputState(int i) const { return error_.empty() ? outputStates_[i] : OutputState::Waiting; }

    void setLocal(int input, Bytes value)
    {
        inputs_[input].local = std::move(value);
        dirty_ = true;
    }

    void setToggle(int i, bool on)
    {
        toggles_[i].on = on;
        dirty_ = true;
    }

    // Undo/redo bật lại một công tắc: chỉ khôi phục trạng thái, không được tự tác động ra ngoài app.
    void restoreToggle(int i)
    {
        setToggle(i, true);
        toggleRestored();
    }

    void setChoice(int i, int selected)
    {
        choices_[i].selected = selected;
        choiceChanged();
        dirty_ = true;
    }

    void setName(std::string name) { name_ = std::move(name); }

    // Tạm bỏ qua node: output đầu tiên là chính input này, các output khác không hoạt động.
    // -1 = node không bỏ qua được, vì không có input nào cùng loại dữ liệu với output đầu tiên.
    int bypassInput() const
    {
        const auto kind = [](ValueType type) { return type == ValueType::Text ? ValueType::Bytes : type; };
        if (groupRole() != GroupRole::None || outputs_.empty() || !outputs_[0].visible)
            return -1;
        if (std::any_of(inputs_.begin(), inputs_.end(), [](const InputPort& input) { return input.nextRound; }))
            return -1;
        for (int i = 0; i < static_cast<int>(inputs_.size()); ++i)
            if (const InputPort& input = inputs_[i];
                input.visible && input.kind != InputKind::OpenPath && kind(input.type) == kind(outputs_[0].type))
                return i;
        return -1;
    }
    bool bypassed() const { return bypassed_; }
    void setBypassed(bool bypassed)
    {
        dirty_ = dirty_ || bypassed_ != bypassed;
        bypassed_ = bypassed;
    }

    void setInputLabel(int i, std::string label)
    {
        inputs_[i].label = std::move(label);
        if (forwards())
            outputs_[i].label = inputs_[i].label;
    }
    void setOutputLabel(int i, std::string label)
    {
        outputs_[i].label = std::move(label);
        if (forwards())
            inputs_[i].label = outputs_[i].label;
        // Tên có trong thông báo lỗi. Không lỗi thì không cần tính lại, để node phía sau (ví dụ RSA) giữ kết quả.
        dirty_ = dirty_ || !error_.empty();
    }

    void setNumber(int i, std::optional<std::int64_t> value)
    {
        numbers_[i].value = value;
        dirty_ = true;
    }

    void setStored(Bytes value)
    {
        stored_ = std::move(value);
        storedChanged();
        dirty_ = true;
    }

    // Tiến độ của việc chạy nền để hiện trên node, rỗng = không có gì để hiện.
    virtual std::string progress() const { return {}; }

    // Được gọi khoảng mỗi giây, để node nhận ra thứ nó đọc ngoài app đã đổi.
    virtual void checkOutside() {}

    // Nút hành động riêng của node; nullptr = không có.
    virtual const char* actionLabel() const { return nullptr; }
    // Hành động này tạo ra dữ liệu nên nút của nhóm cũng chạy nó. Nút chỉ để dừng hoặc chạy lại thì không.
    virtual bool actsInGroup() const { return actionLabel() != nullptr; }

    void runAction()
    {
        if (!canAct())
            return;
        status_.clear();
        error_ = act();
    }

protected:
    Node(std::string title, BodyKind body, std::vector<InputPort> inputs, std::vector<OutputPort> outputs,
         std::vector<Toggle> toggles = {}, std::vector<Choice> choices = {}, std::vector<Number> numbers = {})
        : title_(std::move(title)), body_(body), inputs_(std::move(inputs)), outputs_(std::move(outputs)),
          toggles_(std::move(toggles)), choices_(std::move(choices)), numbers_(std::move(numbers)), inputValues_(inputs_.size(), share({})), outputValues_(outputs_.size(), share({})),
          passed_(outputs_.size()),
          inputStates_(inputs_.size()), outputStates_(outputs_.size())
    {
    }

    // Tính output từ inputValue(). Trả về thông báo lỗi, rỗng = thành công.
    // connected[i] cho biết input i có dây hay không.
    virtual std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) = 0;
    virtual std::string act() { return {}; }

    // Node có compute() chỉ phụ thuộc vào thuộc tính và input thì trả về một node mới cùng loại, để dữ liệu dài
    // được tính ở nền. compute() khi đó không được đổi port hay thuộc tính.
    virtual std::unique_ptr<Node> makeTwin() const { return nullptr; }
    virtual bool longInput() const
    {
        std::size_t size = 0;
        for (const SharedBytes& value : inputValues_)
            size += value->size();
        return size >= std::size_t{1} << 20;
    }
    // Yêu cầu lần tính ở nền dừng sớm. Kết quả của nó vẫn được nhận.
    void stopCompute()
    {
        if (away_)
            away_->stop.request_stop();
    }
    // Lấy những gì compute() của bản song sinh để lại ngoài output, trạng thái và thông tin khóa.
    virtual void takeExtras(Node&) {}

    // Input không cần thì node vẫn chạy dù node phía trước nó đang chờ hoặc không hoạt động.
    // Được gọi khi inputValue() đã có giá trị mới.
    virtual bool needsInput(int) const { return true; }

    // Trạng thái của output đang nối vào input i. Dùng trong compute().
    OutputState inputState(int i) const { return inputStates_[i]; }

    // Gọi trong compute(). Mặc định mọi output là Ready.
    void setOutputState(int i, OutputState state) { outputStates_[i] = state; }

    // Được gọi khi một lựa chọn đổi, để ẩn hiện port và công tắc. Dây ở port bị ẩn sẽ tự ngắt khi tính lại.
    virtual void choiceChanged() {}
    virtual void toggleRestored() {}
    // Với node adaptsType(): dây cần node ở kiểu này. fixed = false thì người dùng tự chọn kiểu.
    virtual void adoptType(ValueType, bool /*fixed*/) {}
    // Được gọi khi stored() đổi từ bên ngoài (nạp project, undo, nhân bản), trước khi nối dây.
    virtual void storedChanged() {}
    void keepStored(Bytes value) { stored_ = std::move(value); }  // gọi trong compute()
    // Gọi trong compute() thay cho việc chép inputValue(input) vào out[output].
    void passInput(int input, int output) { passed_[output] = inputValues_[input]; }
    void passValue(SharedBytes value, int output) { passed_[output] = std::move(value); }
    // Gọi trong compute() khi output đổi chỗ: dây ở output i chuyển sang moves[i], -1 = ngắt.
    void moveOutputs(std::vector<int> moves) { outputMoves_ = std::move(moves); }
    // Như trên với input. Node được tính lại ngay với dây ở chỗ mới, kết quả của lần này bị bỏ.
    void moveInputs(std::vector<int> moves) { inputMoves_ = std::move(moves); }
    void setInputType(int i, ValueType type, InputKind kind)
    {
        inputs_[i].type = type;
        inputs_[i].kind = kind;
    }
    void setOutputType(int i, ValueType type) { outputs_[i].type = type; }
    void showInput(int i, bool visible) { inputs_[i].visible = visible; }
    void showOutput(int i, bool visible) { outputs_[i].visible = visible; }
    void showChoice(int i, bool visible) { choices_[i].visible = visible; }
    void showToggle(int i, bool visible) { toggles_[i].visible = visible; }

    // Chạy work ở luồng khác. work không được đụng tới node, và nên dừng sớm khi được yêu cầu.
    void startJob(std::function<JobResult(std::stop_token)> work)
    {
        jobTime_ = std::make_shared<double>(0.0);
        job_ = std::async(std::launch::async, [work = std::move(work), time = jobTime_](std::stop_token stop) {
            const auto start = std::chrono::steady_clock::now();
            JobResult result = work(std::move(stop));
            *time = millisecondsSince(start);
            return result;
        }, stop_.get_token());
    }

    // Được gọi khi việc chạy nền xong. Mặc định kết quả trở thành stored().
    virtual void jobDone(JobResult result)
    {
        error_ = std::move(result.error);
        if (error_.empty())
            setStored(std::move(result.value));
    }
    void recompute() { dirty_ = true; }
    // Gọi trong compute() khi mọi output giống hệt lần trước, để các node phía sau không phải tính lại.
    void keepDependents() { keepDependents_ = true; }

    // Thông tin về khóa đọc được trong compute(), dùng cho label(). Tự xóa trước mỗi lần tính.
    const std::string& keyInfo() const { return keyInfo_; }
    void setKeyInfo(std::string info) { keyInfo_ = std::move(info); }

    void setStatus(std::string status) { status_ = std::move(status); }

private:
    // Port i ở hai phía của node chuyển tiếp là một.
    bool forwards() const { return groupRole() == GroupRole::Inputs || groupRole() == GroupRole::Outputs; }

    friend class Graph;
    friend void evaluate(class Graph& graph);

    // Mọi thứ compute() đọc tới. Hai lần tính có cùng request thì cho cùng kết quả.
    struct Request {
        std::vector<SharedBytes> inputs;
        std::vector<OutputState> states;
        std::vector<bool> connected;
        std::vector<ValueType> types;
        std::vector<int> choices;
        std::vector<bool> toggles;
        std::vector<std::optional<std::int64_t>> numbers;
        Bytes stored;

        bool operator==(const Request&) const = default;
    };

    // Một lần tính ở luồng khác, trên bản song sinh của node.
    struct Away {
        std::unique_ptr<Node> twin;
        Request request;
        std::vector<Bytes> out;
        std::stop_source stop{};
    };

    Request request(const std::vector<bool>& connected) const
    {
        Request r{inputValues_, inputStates_, connected, {}, {}, {}, {}, stored_};
        for (const InputPort& input : inputs_)
            r.types.push_back(input.type);
        for (const Choice& choice : choices_)
            r.choices.push_back(choice.selected);
        for (const Toggle& toggle : toggles_)
            r.toggles.push_back(toggle.on);
        for (const Number& number : numbers_)
            r.numbers.push_back(number.value);
        return r;
    }

    // compute(), nhưng dữ liệu dài thì tính ở nền: output chờ, và node được tính lại khi xong.
    void computeOrStart(const std::vector<bool>& connected, std::vector<Bytes>& out)
    {
        std::unique_ptr<Node> twin = !away_ && !ready_ && !longInput() ? nullptr : makeTwin();
        if (twin == nullptr) {
            const auto start = std::chrono::steady_clock::now();
            error_ = compute(connected, out);
            // Ngay sau việc chạy nền, compute() chỉ đưa kết quả của việc đó ra.
            if (!std::exchange(jobDelivers_, false) && !busy())
                took_ = millisecondsSince(start);
            return;
        }
        Request wanted = request(connected);
        if (!ready_ && !away_) {
            twin->copySetup(*this);
            away_ = std::make_shared<Away>(Away{std::move(twin), std::move(wanted), std::vector<Bytes>(out.size())});
            startJob([away = away_](const std::stop_token& stop) {
                const std::stop_callback cancel(stop, [&] { away->stop.request_stop(); });
                const BackgroundWork here([&] { return away->stop.stop_requested(); });
                away->twin->error_ = away->twin->compute(away->request.connected, away->out);
                return JobResult{};
            });
            // Phần lớn xong ngay, chờ một chút để giao diện không nháy.
            if (job_.wait_for(std::chrono::milliseconds(5)) == std::future_status::ready) {
                job_.get();
                took_ = *jobTime_;
                ready_ = std::move(away_);
            }
            wanted = request(connected);
        }
        const std::shared_ptr<Away> ready = std::move(ready_);
        if (ready && ready->request == wanted) {
            out = std::move(ready->out);
            takeResult(*ready->twin);
            return;
        }
        if (!away_) {  // kết quả vừa xong là của dữ liệu cũ
            computeOrStart(connected, out);
            return;
        }
        if (!(away_->request == wanted))
            away_->stop.request_stop();  // kết quả sẽ bị bỏ
        status_ = "Working...";
        outputStates_.assign(outputStates_.size(), OutputState::Waiting);
    }

    void copySetup(const Node& node)
    {
        for (std::size_t i = 0; i < inputs_.size(); ++i) {
            const InputPort& from = node.inputs_[i];
            inputs_[i] = {from.name, from.type, from.kind, {}, from.visible, from.renamable, from.label, from.nextRound};
        }
        outputs_ = node.outputs_;
        toggles_ = node.toggles_;
        choices_ = node.choices_;
        numbers_ = node.numbers_;
        stored_ = node.stored_;
        inputValues_ = node.inputValues_;
        inputStates_ = node.inputStates_;
        outputStates_ = node.outputStates_;
    }

    void takeResult(Node& twin)
    {
        error_ = std::move(twin.error_);
        status_ = std::move(twin.status_);
        keyInfo_ = std::move(twin.keyInfo_);
        outputStates_ = std::move(twin.outputStates_);
        passed_ = std::move(twin.passed_);
        takeExtras(twin);
    }

    // Nhận kết quả nếu việc chạy nền đã xong.
    void pollJob()
    {
        if (!job_.valid() || job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        JobResult result = job_.get();
        took_ = *jobTime_;
        if (away_) {
            ready_ = std::move(away_);
            dirty_ = true;
            return;
        }
        status_.clear();
        jobDelivers_ = true;
        jobDone(std::move(result));
    }

    static double millisecondsSince(std::chrono::steady_clock::time_point start)
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }

    // Giữ việc của node đã xóa tới khi nó xong; lúc thoát app thì chờ.
    static void leaveJob(std::future<JobResult> job)
    {
        static std::vector<std::future<JobResult>> left;
        std::erase_if(left, [](const auto& j) { return j.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
        left.push_back(std::move(job));
    }

    std::string title_;
    std::string name_;
    bool bypassed_ = false;
    BodyKind body_;
    std::vector<InputPort> inputs_;
    std::vector<OutputPort> outputs_;
    std::vector<Toggle> toggles_;
    std::vector<Choice> choices_;
    std::vector<Number> numbers_;
    Bytes stored_;

    std::vector<SharedBytes> inputValues_;
    std::vector<SharedBytes> outputValues_;
    std::vector<SharedBytes> passed_;  // xem passInput(), chỉ có giá trị trong lúc tính
    std::vector<OutputState> inputStates_;
    std::vector<OutputState> outputStates_;
    std::vector<int> outputMoves_;
    std::vector<int> inputMoves_;
    std::string error_;
    std::string status_;
    std::string keyInfo_;
    unsigned revision_ = 0;
    std::uint64_t computed_ = 0;
    bool waiting_ = false;
    bool inactive_ = false;
    bool dirty_ = true;
    bool keepDependents_ = false;

    std::stop_source stop_;
    std::future<JobResult> job_;
    std::shared_ptr<double> jobTime_;  // đọc được khi job_ đã xong
    bool jobDelivers_ = false;
    double took_ = 0;
    std::shared_ptr<Away> away_;   // đang tính ở nền
    std::shared_ptr<Away> ready_;  // đã tính xong, chờ evaluate() nhận
};
