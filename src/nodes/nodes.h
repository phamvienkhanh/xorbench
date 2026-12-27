#pragma once

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/group_end.h"
#include "core/node.h"
#include "core/python.h"
#include "core/state.h"
#include "core/registry.h"

class ReadFileNode : public Node {
public:
    ReadFileNode();
    bool isSource() const override { return true; }
    // Chỉ có nút khi file trên đĩa khác với lần đọc trước.
    const char* actionLabel() const override { return stale_ ? "Reload" : nullptr; }
    void checkOutside() override;

private:
    // Đủ để biết file đã bị sửa, tạo ra hay xóa đi mà không cần đọc nó.
    struct Stamp {
        std::filesystem::file_type type = std::filesystem::file_type::none;
        std::filesystem::perms permissions{};
        std::filesystem::file_time_type changed{};
        std::uintmax_t size = 0;

        bool operator==(const Stamp&) const = default;
    };
    Stamp stampOf(const std::string& path) const;

    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<ReadFileNode>(); }
    void takeExtras(Node& twin) override
    {
        stamp_ = static_cast<ReadFileNode&>(twin).stamp_;
        stale_ = false;
    }
    bool longInput() const override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string act() override;

    Stamp stamp_;  // của file ở lần đọc trước
    bool stale_ = false;
};

class WriteFileNode : public Node {
public:
    WriteFileNode();
    const char* actionLabel() const override { return "Write"; }

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string act() override;
    std::string write();
    // Dữ liệu chưa tới (ví dụ KDF đang tính lại) thì lần tới đầu tiên cũng là do khôi phục.
    void toggleRestored() override { skipNext_ = waiting(); }

    SharedBytes lastData_;  // dữ liệu từ port data ở lần tính trước, nullptr = chưa nối dây
    bool skipNext_ = false;
    bool hasData_ = false;
};

enum class Gate { And, Or, Xor, Not };

// AND, OR, XOR, NOT trên bytes, text, bool hoặc number, theo kiểu của dây nối vào.
class GateNode : public Node {
public:
    explicit GateNode(Gate gate);
    bool adaptsType() const override { return true; }

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<GateNode>(gate_); }
    void adoptType(ValueType type, bool fixed) override;
    void choiceChanged() override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string computeBool(const std::vector<bool>& connected, Bytes& result);
    std::string computeState(Bytes& result);
    std::string computeNumber(Bytes& result);

    Gate gate_;
};

// Số rộng bao nhiêu bit, dùng cho NOT và Shift.
Choice bitsChoice(bool visible);
int bitsOf(const Choice& choice);
std::string outsideBits(const std::string& name, int bits);

// Xếp bytes thành mảng hoặc ma trận các phần tử.
class StateNode : public Node {
public:
    // Các số này không thuộc output nào, panel hiện nhóm số hợp với hình dạng đang chọn.
    static constexpr int arrayNumbers = -1;
    static constexpr int matrixNumbers = -2;

    StateNode();
    std::string label() const override;
    bool isSource() const override { return true; }

private:
    StateShape shape() const;
    void choiceChanged() override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class HexNode : public Node {
public:
    HexNode();
    bool isSource() const override { return true; }

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class TextNode : public Node {
public:
    TextNode();
    bool isSource() const override { return true; }

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<TextNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Byte ngẫu nhiên chỉ đổi khi bấm nút, không đổi mỗi lần tính lại.
class RandomNode : public Node {
public:
    RandomNode();
    bool isSource() const override { return true; }
    const char* actionLabel() const override { return "Generate"; }

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string act() override;
};

class HashNode : public Node {
public:
    HashNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<HashNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class HmacNode : public Node {
public:
    HmacNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<HmacNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class AesEncryptNode : public Node {
public:
    AesEncryptNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<AesEncryptNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
};

class AesDecryptNode : public Node {
public:
    AesDecryptNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<AesDecryptNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
};

// ChaCha20-Poly1305 theo RFC 8439.
class ChaChaEncryptNode : public Node {
public:
    ChaChaEncryptNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<ChaChaEncryptNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class ChaChaDecryptNode : public Node {
public:
    ChaChaDecryptNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<ChaChaDecryptNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class RsaKeygenNode : public Node {
public:
    RsaKeygenNode();
    std::string label() const override;
    const char* actionLabel() const override { return "Generate"; }

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string act() override;
};

class RsaEncryptNode : public Node {
public:
    RsaEncryptNode();
    std::string label() const override;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
};

class RsaDecryptNode : public Node {
public:
    RsaDecryptNode();
    std::string label() const override;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
};

class RsaSignNode : public Node {
public:
    RsaSignNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<RsaSignNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class RsaVerifyNode : public Node {
public:
    RsaVerifyNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<RsaVerifyNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class EcKeygenNode : public Node {
public:
    EcKeygenNode();
    std::string label() const override;
    const char* actionLabel() const override { return "Generate"; }

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string act() override;
};

class EcdhNode : public Node {
public:
    EcdhNode();
    std::string label() const override;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class EcdsaSignNode : public Node {
public:
    EcdsaSignNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<EcdsaSignNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class EcdsaVerifyNode : public Node {
public:
    EcdsaVerifyNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<EcdsaVerifyNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Tạo khóa X25519 hoặc Ed25519, đều là 32 byte thô.
class RawKeygenNode : public Node {
public:
    explicit RawKeygenNode(const char* type);
    const char* actionLabel() const override { return "Generate"; }

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string act() override;

    const char* type_;
};

class X25519Node : public Node {
public:
    X25519Node();

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class Ed25519SignNode : public Node {
public:
    Ed25519SignNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<Ed25519SignNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class Ed25519VerifyNode : public Node {
public:
    Ed25519VerifyNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<Ed25519VerifyNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class CompareNode : public Node {
public:
    bool comparesInputs() const override { return choices()[0].selected != 2; }
    CompareNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<CompareNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string compareNumbers(Bytes& result);
    void choiceChanged() override;
};

// Đưa data sang một trong hai output; output kia không hoạt động.
class BranchNode : public Node {
public:
    BranchNode();

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Chọn a hoặc b. Input không được chọn có thể đang lỗi hoặc không hoạt động.
class SelectNode : public Node {
public:
    SelectNode();

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    bool needsInput(int i) const override;
};

class CheckNode : public Node {
public:
    CheckNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<CheckNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
};

// Nối 2 đến 8 input theo thứ tự, có thể chèn separator ở giữa.
class ConcatNode : public Node {
public:
    ConcatNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<ConcatNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
};

// Lấy 1 đến 8 đoạn của data, mỗi output một đoạn. Vượt quá dữ liệu là lỗi, không tự cắt ngắn.
class SliceNode : public Node {
public:
    SliceNode();
    std::string label() const override;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
};

class MathNode : public Node {
public:
    MathNode();
    std::string label() const override;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Dịch và xoay bit của số không dấu 8, 16, 32 hoặc 64 bit.
class ShiftNode : public Node {
public:
    ShiftNode();
    std::string label() const override;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class NumberToTextNode : public Node {
public:
    NumberToTextNode();

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Đếm số byte hoặc số ký tự UTF-8 của dữ liệu.
class LengthNode : public Node {
public:
    LengthNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<LengthNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
    bool countsCharacters() const { return choices()[1].visible && choices()[1].selected == 1; }
};

// Số nguyên thành byte, theo thứ tự, kích thước và dấu đang chọn. Không vừa là lỗi.
class NumberToBytesNode : public Node {
public:
    NumberToBytesNode();
    std::string label() const override;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class BytesToNumberNode : public Node {
public:
    BytesToNumberNode();
    std::string label() const override;

private:
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Đọc 1 đến 8 byte thành chữ số thập phân.
std::string readNumber(const Bytes& bytes, bool bigEndian, bool isSigned);

// Ghi chữ số thập phân thành size byte. Trả về thông báo lỗi nếu không phải số nguyên hoặc không vừa.
std::string writeNumber(const std::string& text, std::size_t size, bool bigEndian, bool isSigned, Bytes& bytes);

struct LayoutField;

// Chạy hàm transform() viết bằng Python, port do người dùng đặt. Xem core/function.h và core/python.h.
class FunctionNode : public Node {
public:
    FunctionNode();
    const CodeRun* codeRun() const override { return &run_; }
    const char* actionLabel() const override;
    bool actsInGroup() const override { return false; }
    bool canAct() const override { return (!waiting() && !inactive()) || !codeAllowed(); }
    std::string codeKey() const override;
    bool codeAllowed() const override;

private:
    // Mọi thứ quyết định kết quả của một lần gọi.
    struct Call {
        Bytes stored;
        std::optional<std::int64_t> limit;
        std::vector<SharedBytes> inputs;

        bool operator==(const Call& other) const;
    };
    struct Done {
        Call call;
        CodeResult result;
    };

    std::string missing() const;
    Call wantedCall() const;
    void storedChanged() override;
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<FunctionNode>(); }
    bool longInput() const override;
    void takeExtras(Node& twin) override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    std::string act() override;

    std::optional<Done> done_;  // lần gọi gần nhất
    mutable std::optional<Bytes> allowed_;  // stored() của lần gần nhất được phép, để không phải hash lại
    CodeRun run_;
};

// Tách data thành nhiều output theo layout nhận từ input. Layout sai thì giữ port và dây cũ.
class UnpackNode : public Node {
public:
    UnpackNode();

private:
    void applyLayout(const Bytes& layout, const std::vector<LayoutField>& fields);
    void storedChanged() override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Byte thành chữ Base64, Base64URL hoặc hex, và ngược lại.
class EncodeNode : public Node {
public:
    EncodeNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<EncodeNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class DecodeNode : public Node {
public:
    DecodeNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<DecodeNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Tạo khóa từ mật khẩu hoặc từ một khóa khác. Thuật toán cố ý chậm thì chạy nền, tự tính lại khi input đổi.
class KdfNode : public Node {
public:
    KdfNode();
    ~KdfNode() override;
    std::string label() const override;

private:
    struct Job;
    std::string readJob(Job& job) const;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
    void jobDone(JobResult result) override;

    std::unique_ptr<Job> running_;
    std::unique_ptr<Job> done_;  // tham số của result_
    JobResult result_;
};

// Ghép các input thành data theo layout, ngược với Unpack. Trường độ dài tự tính.
class PackNode : public Node {
public:
    PackNode();

private:
    void applyLayout(const Bytes& layout, const std::vector<LayoutField>& fields);
    bool needsInput(int i) const override;
    void storedChanged() override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Đệm data cho đủ khối, và ngược lại.
class PadNode : public Node {
public:
    PadNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<PadNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

class UnpadNode : public Node {
public:
    UnpadNode();
    std::string label() const override;

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<UnpadNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Tần suất byte, entropy và số khối lặp lại.
class AnalyzeNode : public Node {
public:
    AnalyzeNode();
    const std::vector<std::size_t>& byteCounts() const override { return counts_; }

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<AnalyzeNode>(); }
    void takeExtras(Node& twin) override { counts_ = std::move(static_cast<AnalyzeNode&>(twin).counts_); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;

    std::vector<std::size_t> counts_ = std::vector<std::size_t>(256);
};

// Mọi chỗ một mẫu xuất hiện trong dữ liệu.
class FindNode : public Node {
public:
    FindNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<FindNode>(); }
    void choiceChanged() override;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Các chuỗi đọc được nằm trong dữ liệu.
class StringsNode : public Node {
public:
    StringsNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<StringsNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Đoán dữ liệu là loại gì, dựa vào các byte đầu và cách viết.
class DetectNode : public Node {
public:
    DetectNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<DetectNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Dữ liệu có giống dữ liệu ngẫu nhiên không.
class RandomnessNode : public Node {
public:
    RandomnessNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<RandomnessNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};

// Đoán khóa XOR lặp của dữ liệu vốn là text. Dò ở nền.
class CribDragNode : public Node {
public:
    CribDragNode();
    bool keepsGuesses() const override { return true; }

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<CribDragNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
};
class XorCrackNode : public Node {
public:
    XorCrackNode();
    ~XorCrackNode() override;

private:
    struct Job;
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
    void jobDone(JobResult result) override;

    std::unique_ptr<Job> running_;
    std::unique_ptr<Job> done_;  // việc đã cho ra found_
    Bytes found_;
};

// Đảo một bit hoặc cả một byte, để thử xem thuật toán phản ứng ra sao với dữ liệu bị sửa.
class PatchNode : public Node {
public:
    PatchNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<PatchNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
};
class FlipBitsNode : public Node {
public:
    FlipBitsNode();

private:
    std::unique_ptr<Node> makeTwin() const override { return std::make_unique<FlipBitsNode>(); }
    std::string compute(const std::vector<bool>& connected, std::vector<Bytes>& out) override;
    void choiceChanged() override;
};

// Ghi chú trên canvas: một khung màu có chữ, không có port.
class NoteNode : public Node {
public:
    NoteNode();

private:
    std::string compute(const std::vector<bool>&, std::vector<Bytes>&) override { return {}; }
};

// Khung của một nhóm. Không có port riêng, xem project/group.h.
class GroupNode : public Node {
public:
    GroupNode();
    std::string label() const override;
    GroupRole groupRole() const override { return GroupRole::Shell; }

private:
    std::string compute(const std::vector<bool>&, std::vector<Bytes>&) override { return {}; }
};

// Node chuyển tiếp ở ranh giới của nhóm: input i đi thẳng ra output i, kèm trạng thái của nó.

const std::vector<NodeType>& builtinNodes();
