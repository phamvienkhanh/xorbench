#pragma once

#include <memory>
#include <string>

#include "core/node.h"

// Biểu tượng của node. Editor lo việc vẽ.
enum class NodeIcon {
    ReadFile,
    WriteFile,
    Xor,
    Hex,
    Text,
    Random,
    Hash,
    Hmac,
    Encrypt,
    Decrypt,
    Keygen,
    Sign,
    Verify,
    KeyExchange,
    Compare,
    Branch,
    Select,
    Check,
    And,
    Or,
    Not,
    Shift,
    Concat,
    Slice,
    NumberToBytes,
    BytesToNumber,
    Unpack,
    Encode,
    Decode,
    Kdf,
    Length,
    Pack,
    Pad,
    Unpad,
    Note,
    Analyze,
    XorCrack,
    FlipBits,
    PreviousRound,
    RoundNumber,
    Math,
    NumberToText,
    Find,
    Strings,
    Detect,
    Randomness,
    CribDrag,
    Patch,
    Group,
    GroupInputs,
    GroupOutputs,
};

// Một loại node mà người dùng có thể thêm vào.
// Thứ tự các nhóm trong thư viện.
inline constexpr const char* nodeGroups[] = {"Input / Output", "Bytes", "Convert",  "Logic", "Analysis", "Tools",
                                             "Hash",           "AES",   "ChaCha20", "RSA",   "ECC",      "Curve25519",
                                             "Misc"};

struct NodeType {
    std::string name;
    std::string description;
    std::string group;  // rỗng = không có trong thư viện, chỉ app tự tạo
    NodeIcon icon;
    std::unique_ptr<Node> (*make)();
};
