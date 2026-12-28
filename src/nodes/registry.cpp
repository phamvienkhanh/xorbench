#include "core/group_test.h"
#include "core/round.h"
#include "nodes/cipher_tables.h"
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
        {"Read File", "Load a file", "Data", NodeIcon::ReadFile, make<ReadFileNode>},
        {"Write File", "Save to a file", "Data", NodeIcon::WriteFile, make<WriteFileNode>},
        {"Hex", "View or type bytes", "Data", NodeIcon::Hex, make<HexNode>},
        {"Text", "View or type UTF-8", "Data", NodeIcon::Text, make<TextNode>},
        {"Random Bytes", "Make a key or IV", "Data", NodeIcon::Random, make<RandomNode>},
        {"Hash", "SHA-2, SHA-3, ...", "Hash & Key Derivation", NodeIcon::Hash, make<HashNode>},
        {"HMAC", "Hash with a key", "Hash & Key Derivation", NodeIcon::Hmac, make<HmacNode>},
        {"AES Encrypt", "GCM, CBC, CTR, ...", "Symmetric Ciphers", NodeIcon::Encrypt, make<AesEncryptNode>},
        {"AES Decrypt", "GCM, CBC, CTR, ...", "Symmetric Ciphers", NodeIcon::Decrypt, make<AesDecryptNode>},
        {"RSA Keygen", "Make a key pair", "Public Key", NodeIcon::Keygen, make<RsaKeygenNode>},
        {"RSA Encrypt", "OAEP, PKCS#1 v1.5", "Public Key", NodeIcon::Encrypt, make<RsaEncryptNode>},
        {"RSA Decrypt", "OAEP, PKCS#1 v1.5", "Public Key", NodeIcon::Decrypt, make<RsaDecryptNode>},
        {"RSA Sign", "PSS, PKCS#1 v1.5", "Public Key", NodeIcon::Sign, make<RsaSignNode>},
        {"RSA Verify", "Check a signature", "Public Key", NodeIcon::Verify, make<RsaVerifyNode>},
        {"EC Keygen", "Make an ECC key pair", "Public Key", NodeIcon::Keygen, make<EcKeygenNode>},
        {"ECDH", "Shared secret, ECC", "Public Key", NodeIcon::KeyExchange, make<EcdhNode>},
        {"ECDSA Sign", "Sign data, ECC", "Public Key", NodeIcon::Sign, make<EcdsaSignNode>},
        {"ECDSA Verify", "Check an ECC signature", "Public Key", NodeIcon::Verify, make<EcdsaVerifyNode>},
        {"X25519 Keygen", "Make a Curve25519 key pair", "Public Key", NodeIcon::Keygen,
         []() -> std::unique_ptr<Node> { return std::make_unique<RawKeygenNode>("X25519"); }},
        {"X25519 Derive", "Shared secret, Curve25519", "Public Key", NodeIcon::KeyExchange, make<X25519Node>},
        {"Ed25519 Keygen", "Make a Curve25519 key pair", "Public Key", NodeIcon::Keygen,
         []() -> std::unique_ptr<Node> { return std::make_unique<RawKeygenNode>("Ed25519"); }},
        {"Ed25519 Sign", "Sign data, Curve25519", "Public Key", NodeIcon::Sign, make<Ed25519SignNode>},
        {"Ed25519 Verify", "Check a Curve25519 signature", "Public Key", NodeIcon::Verify, make<Ed25519VerifyNode>},
        {"Compare", "Are a and b equal?", "Conditions", NodeIcon::Compare, make<CompareNode>},
        {"Branch", "Send data one way", "Conditions", NodeIcon::Branch, make<BranchNode>},
        {"Select", "Pick a or b", "Conditions", NodeIcon::Select, make<SelectNode>},
        {"Test Data", "Empty, contains, length, ...", "Conditions", NodeIcon::Check, make<CheckNode>},
        {"AND", "1 if both bits are 1", "Bits & Math", NodeIcon::And,
         []() -> std::unique_ptr<Node> { return std::make_unique<GateNode>(Gate::And); }},
        {"OR", "1 if any bit is 1", "Bits & Math", NodeIcon::Or,
         []() -> std::unique_ptr<Node> { return std::make_unique<GateNode>(Gate::Or); }},
        {"XOR", "1 if the bits differ", "Bits & Math", NodeIcon::Xor,
         []() -> std::unique_ptr<Node> { return std::make_unique<GateNode>(Gate::Xor); }},
        {"NOT", "Flip every bit", "Bits & Math", NodeIcon::Not,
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
        {"KDF", "HKDF, PBKDF2, scrypt, Argon2", "Hash & Key Derivation", NodeIcon::Kdf, make<KdfNode>},
        {"ChaCha20 Encrypt", "ChaCha20-Poly1305", "Symmetric Ciphers", NodeIcon::Encrypt, make<ChaChaEncryptNode>},
        {"ChaCha20 Decrypt", "ChaCha20-Poly1305", "Symmetric Ciphers", NodeIcon::Decrypt, make<ChaChaDecryptNode>},
        {"Length", "Count bytes or characters", "Bytes", NodeIcon::Length, make<LengthNode>},
        {"Pack", "Build data by a layout", "Bytes", NodeIcon::Pack, make<PackNode>},
        {"Pad", "PKCS#7, ISO 7816-4, zero", "Bytes", NodeIcon::Pad, make<PadNode>},
        {"Unpad", "Remove padding", "Bytes", NodeIcon::Unpad, make<UnpadNode>},
        {"Note", "Text and a colored frame", "Misc", NodeIcon::Note, make<NoteNode>},
        {"Byte Statistics", "Entropy, byte counts, repeats", "Analysis", NodeIcon::Analyze, make<AnalyzeNode>},
        {"XOR Crack", "Guess the key of XORed text", "Analysis", NodeIcon::XorCrack, make<XorCrackNode>},
        {"Crib Drag", "Try a word on two XORed texts", "Analysis", NodeIcon::CribDrag, make<CribDragNode>},
        {"Flip Bits", "Change one bit or byte", "Bytes", NodeIcon::FlipBits, make<FlipBitsNode>},
        {"Patch", "Overwrite, insert, remove", "Bytes", NodeIcon::Patch, make<PatchNode>},
        {"State", "Array or matrix of words", "Cipher Design", NodeIcon::State, make<StateNode>},
        {"Function", "Your own Python code", "Cipher Design", NodeIcon::Function, make<FunctionNode>},
        {"S-box", "Replace elements by a table", "Cipher Design", NodeIcon::SBox, make<SboxNode>},
        {"Permutation", "Reorder elements or bits", "Cipher Design", NodeIcon::Permutation, make<PermutationNode>},
        {"Math", "Add, multiply, mod, ...", "Bits & Math", NodeIcon::Math, make<MathNode>},
        {"Shift / Rotate", "Shift or rotate bits", "Bits & Math", NodeIcon::Shift, make<ShiftNode>},
        {"Number to Text", "Decimal or hex digits", "Convert", NodeIcon::NumberToText, make<NumberToTextNode>},
        {"Find Pattern", "Bytes, text, hex with ??", "Analysis", NodeIcon::Find, make<FindNode>},
        {"Strings", "Readable text inside data", "Misc", NodeIcon::Strings, make<StringsNode>},
        {"Detect Format", "Guess the format of data", "Misc", NodeIcon::Detect, make<DetectNode>},
        {"Randomness Test", "Does data look random", "Analysis", NodeIcon::Randomness, make<RandomnessNode>},
        {"Previous Round", "Keep a value for the next round", "Cipher Design", NodeIcon::PreviousRound, make<PreviousRoundNode>},
        {"Round Number", "Count rounds: 0, 1, 2, ...", "Cipher Design", NodeIcon::RoundNumber, make<RoundNumberNode>},
        {"Check Decryption", "Does a group undo another", "Cipher Design", NodeIcon::CheckDecryption, make<DecryptionTestNode>},
        {"Diffusion Test", "How far one bit spreads", "Cipher Design", NodeIcon::Diffusion, make<DiffusionTestNode>},
        {"Differential Test", "Where an input difference goes", "Analysis", NodeIcon::Differential, make<DifferentialTestNode>},
        {"Linear Test", "How biased a linear approximation is", "Analysis", NodeIcon::Linear, make<LinearTestNode>},
        {"Last Round Attack", "Guess part of the last round key", "Analysis", NodeIcon::LastRound, make<LastRoundAttackNode>},
        {"Integral Test", "Square attack: sums over all values", "Analysis", NodeIcon::Integral, make<IntegralTestNode>},
        {"Matrix", "Multiply by a matrix over GF(2^n)", "Cipher Design", NodeIcon::Matrix, make<MatrixNode>},
        {"Active S-boxes", "Fewest active S-boxes of any trail", "Analysis", NodeIcon::ActiveSboxes, make<ActiveSboxesNode>},
    };
    return types;
}
