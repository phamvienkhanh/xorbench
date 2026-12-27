#include "core/round.h"
#include "nodes/nodes.h"

namespace {

template <class T>
std::unique_ptr<Node> make()
{
    return std::make_unique<T>();
}

}  // namespace

// Màu của node đi theo vị trí trong danh sách, xem Theme::accents.
// Thứ tự các nhóm nằm ở nodeGroups.
const std::vector<NodeType>& builtinNodes()
{
    static const std::vector<NodeType> types = {
        {"Read File", "Load a file", "Input / Output", NodeIcon::ReadFile, make<ReadFileNode>},
        {"Write File", "Save to a file", "Input / Output", NodeIcon::WriteFile, make<WriteFileNode>},
        {"Hex", "View or type bytes", "Input / Output", NodeIcon::Hex, make<HexNode>},
        {"Text", "View or type UTF-8", "Input / Output", NodeIcon::Text, make<TextNode>},
        {"Random", "Make a key or IV", "Tools", NodeIcon::Random, make<RandomNode>},
        {"Hash", "SHA-2, SHA-3, ...", "Hash", NodeIcon::Hash, make<HashNode>},
        {"HMAC", "Hash with a key", "Hash", NodeIcon::Hmac, make<HmacNode>},
        {"AES Encrypt", "GCM, CBC, CTR, ...", "AES", NodeIcon::Encrypt, make<AesEncryptNode>},
        {"AES Decrypt", "GCM, CBC, CTR, ...", "AES", NodeIcon::Decrypt, make<AesDecryptNode>},
        {"RSA Keygen", "Make a key pair", "RSA", NodeIcon::Keygen, make<RsaKeygenNode>},
        {"RSA Encrypt", "OAEP, PKCS#1 v1.5", "RSA", NodeIcon::Encrypt, make<RsaEncryptNode>},
        {"RSA Decrypt", "OAEP, PKCS#1 v1.5", "RSA", NodeIcon::Decrypt, make<RsaDecryptNode>},
        {"RSA Sign", "PSS, PKCS#1 v1.5", "RSA", NodeIcon::Sign, make<RsaSignNode>},
        {"RSA Verify", "Check a signature", "RSA", NodeIcon::Verify, make<RsaVerifyNode>},
        {"EC Keygen", "Make a key pair", "ECC", NodeIcon::Keygen, make<EcKeygenNode>},
        {"ECDH", "Shared secret", "ECC", NodeIcon::KeyExchange, make<EcdhNode>},
        {"ECDSA Sign", "Sign data", "ECC", NodeIcon::Sign, make<EcdsaSignNode>},
        {"ECDSA Verify", "Check a signature", "ECC", NodeIcon::Verify, make<EcdsaVerifyNode>},
        {"X25519 Keygen", "Make a key pair", "Curve25519", NodeIcon::Keygen,
         []() -> std::unique_ptr<Node> { return std::make_unique<RawKeygenNode>("X25519"); }},
        {"X25519 Derive", "Shared secret", "Curve25519", NodeIcon::KeyExchange, make<X25519Node>},
        {"Ed25519 Keygen", "Make a key pair", "Curve25519", NodeIcon::Keygen,
         []() -> std::unique_ptr<Node> { return std::make_unique<RawKeygenNode>("Ed25519"); }},
        {"Ed25519 Sign", "Sign data", "Curve25519", NodeIcon::Sign, make<Ed25519SignNode>},
        {"Ed25519 Verify", "Check a signature", "Curve25519", NodeIcon::Verify, make<Ed25519VerifyNode>},
        {"Compare", "Are a and b equal?", "Logic", NodeIcon::Compare, make<CompareNode>},
        {"Branch", "Send data one way", "Logic", NodeIcon::Branch, make<BranchNode>},
        {"Select", "Pick a or b", "Logic", NodeIcon::Select, make<SelectNode>},
        {"Check", "Test data", "Logic", NodeIcon::Check, make<CheckNode>},
        {"AND", "1 if both bits are 1", "Logic", NodeIcon::And,
         []() -> std::unique_ptr<Node> { return std::make_unique<GateNode>(Gate::And); }},
        {"OR", "1 if any bit is 1", "Logic", NodeIcon::Or,
         []() -> std::unique_ptr<Node> { return std::make_unique<GateNode>(Gate::Or); }},
        {"XOR", "1 if the bits differ", "Logic", NodeIcon::Xor,
         []() -> std::unique_ptr<Node> { return std::make_unique<GateNode>(Gate::Xor); }},
        {"NOT", "Flip every bit", "Logic", NodeIcon::Not,
         []() -> std::unique_ptr<Node> { return std::make_unique<GateNode>(Gate::Not); }},
        {"Concat", "Join pieces", "Bytes", NodeIcon::Concat, make<ConcatNode>},
        {"Slice", "Cut out a piece", "Bytes", NodeIcon::Slice, make<SliceNode>},
        {"Number to Bytes", "Little or big endian", "Convert", NodeIcon::NumberToBytes, make<NumberToBytesNode>},
        {"Bytes to Number", "Little or big endian", "Convert", NodeIcon::BytesToNumber, make<BytesToNumberNode>},
        {"Unpack", "Split data by a layout", "Bytes", NodeIcon::Unpack, make<UnpackNode>},
        {"Group", "", "", NodeIcon::Group, make<GroupNode>},
        {"Group Inputs", "", "", NodeIcon::GroupInputs,
         []() -> std::unique_ptr<Node> { return std::make_unique<GroupEndNode>(GroupRole::Inputs); }},
        {"Group Outputs", "", "", NodeIcon::GroupOutputs,
         []() -> std::unique_ptr<Node> { return std::make_unique<GroupEndNode>(GroupRole::Outputs); }},
        {"Encode", "Base64, Base64URL, hex", "Convert", NodeIcon::Encode, make<EncodeNode>},
        {"Decode", "Base64, Base64URL, hex", "Convert", NodeIcon::Decode, make<DecodeNode>},
        {"KDF", "HKDF, PBKDF2, scrypt, Argon2", "Hash", NodeIcon::Kdf, make<KdfNode>},
        {"ChaCha20 Encrypt", "ChaCha20-Poly1305", "ChaCha20", NodeIcon::Encrypt, make<ChaChaEncryptNode>},
        {"ChaCha20 Decrypt", "ChaCha20-Poly1305", "ChaCha20", NodeIcon::Decrypt, make<ChaChaDecryptNode>},
        {"Length", "Count bytes or characters", "Bytes", NodeIcon::Length, make<LengthNode>},
        {"Pack", "Build data by a layout", "Bytes", NodeIcon::Pack, make<PackNode>},
        {"Pad", "PKCS#7, ISO 7816-4, zero", "Bytes", NodeIcon::Pad, make<PadNode>},
        {"Unpad", "Remove padding", "Bytes", NodeIcon::Unpad, make<UnpadNode>},
        {"Note", "Text and a colored frame", "Tools", NodeIcon::Note, make<NoteNode>},
        {"Analyze", "Entropy, byte counts, repeats", "Analysis", NodeIcon::Analyze, make<AnalyzeNode>},
        {"XOR Crack", "Guess the key of XORed text", "Analysis", NodeIcon::XorCrack, make<XorCrackNode>},
        {"Crib Drag", "Try a word on two XORed texts", "Analysis", NodeIcon::CribDrag, make<CribDragNode>},
        {"Flip Bits", "Change one bit or byte", "Bytes", NodeIcon::FlipBits, make<FlipBitsNode>},
        {"Patch", "Overwrite, insert, remove", "Bytes", NodeIcon::Patch, make<PatchNode>},
        {"Previous Round", "Keep a value for the next round", "Logic", NodeIcon::PreviousRound, make<PreviousRoundNode>},
        {"Round Number", "Count rounds: 0, 1, 2, ...", "Logic", NodeIcon::RoundNumber, make<RoundNumberNode>},
        {"Math", "Add, multiply, mod, ...", "Logic", NodeIcon::Math, make<MathNode>},
        {"Shift", "Shift or rotate bits", "Logic", NodeIcon::Shift, make<ShiftNode>},
        {"Number to Text", "Decimal or hex digits", "Convert", NodeIcon::NumberToText, make<NumberToTextNode>},
        {"Find", "Bytes, text, hex with ??", "Analysis", NodeIcon::Find, make<FindNode>},
        {"Strings", "Readable text inside data", "Misc", NodeIcon::Strings, make<StringsNode>},
        {"Detect", "Guess the format of data", "Misc", NodeIcon::Detect, make<DetectNode>},
        {"Randomness", "Does data look random", "Analysis", NodeIcon::Randomness, make<RandomnessNode>},
        {"State", "Array or matrix of words", "Design", NodeIcon::State, make<StateNode>},
        {"Function", "Your own Python code", "Design", NodeIcon::Function, make<FunctionNode>},
    };
    return types;
}
