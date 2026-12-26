#include "nodes/nodes.h"

#include <algorithm>
#include <climits>
#include <memory>

#include <openssl/err.h>
#include <openssl/evp.h>

namespace {

struct Mode {
    const char* label;  // hiện cho người dùng, lưu trong project và là phần cuối của tên trong OpenSSL
    std::size_t minIv;
    std::size_t maxIv;
    bool padded = false;         // mã hóa theo khối, cần PKCS#7
    bool authenticated = false;  // có AAD và tag
};

constexpr Mode modes[] = {
    {"GCM", 1, 128, false, true},
    {"CCM", 7, 13, false, true},
    {"OCB", 1, 15, false, true},
    {"CBC", 16, 16, true},
    {"CTR", 16, 16},
    {"CFB", 16, 16},
    {"CFB8", 16, 16},
    {"OFB", 16, 16},
    {"XTS", 16, 16},
    {"ECB", 0, 0, true},
};

constexpr std::size_t blockSize = 16;
constexpr std::size_t tagSize = 16;

// Thứ tự port, dùng chung cho hai node.
enum Input { Data, Key, Iv, Aad, Tag };

const Mode& findMode(const Choice& choice)
{
    return *std::find_if(std::begin(modes), std::end(modes),
                         [&](const Mode& mode) { return choice.value() == mode.label; });
}

Choice modeChoice()
{
    Choice choice{"Mode", {}};
    for (const Mode& mode : modes)
        choice.options.emplace_back(mode.label);
    return choice;
}

// "AES-256-GCM"; key chưa hợp lệ thì bỏ phần cỡ khóa.
std::string aesName(const std::string& keyInfo, const Choice& mode)
{
    return "AES-" + (keyInfo.empty() ? "" : keyInfo + "-") + mode.value();
}

// Cỡ khóa AES tính bằng bit, rỗng nếu độ dài key không hợp lệ. XTS dùng hai khóa.
std::string keyBits(std::size_t keySize, const Mode& mode)
{
    if (std::string(mode.label) == "XTS")
        return keySize == 32 || keySize == 64 ? std::to_string(keySize * 4) : "";
    return keySize == 16 || keySize == 24 || keySize == 32 ? std::to_string(keySize * 8) : "";
}

struct FreeCipher {
    void operator()(EVP_CIPHER* cipher) const { EVP_CIPHER_free(cipher); }
};
struct FreeCtx {
    void operator()(EVP_CIPHER_CTX* ctx) const { EVP_CIPHER_CTX_free(ctx); }
};

struct Job {
    const Mode& mode;
    bool encrypt;
    bool padding;
    const Bytes& data;
    const Bytes& key;
    const Bytes& iv;
    const Bytes& aad;
};

std::string bytesText(std::size_t n)
{
    return std::to_string(n) + (n == 1 ? " byte" : " bytes");
}

// Lỗi nhập liệu mà ta giải thích được rõ hơn OpenSSL.
std::string checkInputs(const Job& job, const Bytes& tag)
{
    const std::string name = job.mode.label;
    const std::size_t keySize = job.key.size();
    if (name == "XTS") {
        if (keySize != 32 && keySize != 64)
            return "XTS key must be 32 or 64 bytes, got " + std::to_string(keySize);
        if (std::equal(job.key.begin(), job.key.begin() + static_cast<std::ptrdiff_t>(keySize / 2),
                       job.key.begin() + static_cast<std::ptrdiff_t>(keySize / 2)))
            return "The two halves of an XTS key must differ";
        if (job.data.size() < blockSize)
            return "XTS needs at least 16 bytes of data, got " + std::to_string(job.data.size());
    } else if (keySize != 16 && keySize != 24 && keySize != 32) {
        return "Key must be 16, 24 or 32 bytes, got " + std::to_string(keySize);
    }

    const std::size_t ivSize = job.iv.size();
    if (job.mode.maxIv != 0 && (ivSize < job.mode.minIv || ivSize > job.mode.maxIv)) {
        const std::string range = job.mode.minIv == job.mode.maxIv
                                      ? bytesText(job.mode.minIv)
                                      : std::to_string(job.mode.minIv) + " to " + bytesText(job.mode.maxIv);
        return name + " IV must be " + range + ", got " + std::to_string(ivSize);
    }

    if (job.data.size() > INT_MAX - blockSize || job.aad.size() > INT_MAX)
        return "Data is too large (2 GB max)";
    // CCM dùng 15 - n byte để ghi độ dài dữ liệu.
    if (name == "CCM" && ivSize > 11 && (job.data.size() >> (8 * (15 - ivSize))) != 0)
        return "Data is too long for a " + std::to_string(ivSize) + "-byte CCM IV: use a shorter IV";

    if (job.mode.padded && (!job.encrypt || !job.padding) && job.data.size() % blockSize != 0)
        return name + " data must be a multiple of 16 bytes, got " + std::to_string(job.data.size());
    if (job.mode.padded && !job.encrypt && job.padding && job.data.empty())
        return "Ciphertext is empty";
    if (job.mode.authenticated && !job.encrypt && tag.size() != tagSize)
        return "Tag must be 16 bytes, got " + std::to_string(tag.size());
    return {};
}

// tag: đầu ra khi mã hóa, đầu vào khi giải mã.
std::string crypt(const Job& job, Bytes& out, Bytes& tag)
{
    if (std::string error = checkInputs(job, tag); !error.empty())
        return error;

    const std::string modeName = job.mode.label;
    const std::size_t bits = job.key.size() * 8 / (modeName == "XTS" ? 2 : 1);
    const std::string name = "AES-" + std::to_string(bits) + "-" + modeName;
    const std::unique_ptr<EVP_CIPHER, FreeCipher> cipher(EVP_CIPHER_fetch(nullptr, name.c_str(), nullptr));
    const std::unique_ptr<EVP_CIPHER_CTX, FreeCtx> owner(EVP_CIPHER_CTX_new());
    EVP_CIPHER_CTX* ctx = owner.get();
    if (!cipher || ctx == nullptr) {
        ERR_clear_error();
        return name + " is not supported by this OpenSSL";
    }

    const bool ccm = modeName == "CCM";
    const auto dataSize = static_cast<int>(job.data.size());
    const std::uint8_t none = 0;  // OpenSSL hiểu con trỏ null theo nghĩa khác với dữ liệu rỗng
    const std::uint8_t* data = job.data.empty() ? &none : job.data.data();
    int length = 0;
    int tail = 0;
    Bytes result(job.data.size() + blockSize);

    bool ok = EVP_CipherInit_ex2(ctx, cipher.get(), nullptr, nullptr, job.encrypt ? 1 : 0, nullptr) == 1;
    if (job.mode.authenticated) {
        ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, static_cast<int>(job.iv.size()), nullptr) == 1;
        // Khi mã hóa chỉ cần báo trước độ dài tag, và GCM không cho báo.
        if (!job.encrypt || modeName != "GCM")
            ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, tagSize, job.encrypt ? nullptr : tag.data()) == 1;
    }
    ok = ok && EVP_CipherInit_ex2(ctx, nullptr, job.key.data(), job.mode.maxIv == 0 ? nullptr : job.iv.data(),
                                  job.encrypt ? 1 : 0, nullptr) == 1;
    if (job.mode.padded)
        ok = ok && EVP_CIPHER_CTX_set_padding(ctx, job.padding ? 1 : 0) == 1;
    if (ccm)  // CCM phải biết trước tổng độ dài
        ok = ok && EVP_CipherUpdate(ctx, nullptr, &length, nullptr, dataSize) == 1;
    if (job.mode.authenticated && !job.aad.empty())
        ok = ok && EVP_CipherUpdate(ctx, nullptr, &length, job.aad.data(), static_cast<int>(job.aad.size())) == 1;
    if (!ok) {
        ERR_clear_error();
        return name + " could not be set up";
    }

    ok = EVP_CipherUpdate(ctx, result.data(), &length, data, dataSize) == 1;
    // CCM kiểm tra tag ngay trong Update và không có bước Final khi giải mã.
    if (ok && !(ccm && !job.encrypt))
        ok = EVP_CipherFinal_ex(ctx, result.data() + length, &tail) == 1;
    if (ok && job.mode.authenticated && job.encrypt) {
        tag.resize(tagSize);
        ok = EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_GET_TAG, tagSize, tag.data()) == 1;
    }
    if (!ok) {
        ERR_clear_error();
        if (job.encrypt)
            return "Encryption failed";
        if (job.mode.authenticated)
            return "Authentication failed: wrong key, IV, AAD or tag";
        return job.mode.padded ? "Bad padding: wrong key or IV, or damaged data" : "Decryption failed";
    }
    result.resize(static_cast<std::size_t>(length + tail));
    out = std::move(result);
    return {};
}

}  // namespace

AesEncryptNode::AesEncryptNode()
    : Node("AES Encrypt", BodyKind::Preview,
           {{"plaintext", ValueType::Bytes, InputKind::Hex},
            {"key", ValueType::Bytes, InputKind::Hex},
            {"iv", ValueType::Bytes, InputKind::Hex},
            {"aad", ValueType::Bytes, InputKind::Hex}},
           {{"ciphertext", ValueType::Bytes}, {"tag", ValueType::Bytes}}, {{"PKCS#7 padding", true}}, {modeChoice()})
{
    choiceChanged();
}

void AesEncryptNode::choiceChanged()
{
    const Mode& mode = findMode(choices()[0]);
    showInput(Iv, mode.maxIv != 0);
    showInput(Aad, mode.authenticated);
    showOutput(1, mode.authenticated);
    showToggle(0, mode.padded);
}

std::string AesEncryptNode::label() const
{
    return aesName(keyInfo(), choices()[0]) + " Encrypt";
}

std::string AesEncryptNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Mode& mode = findMode(choices()[0]);
    setKeyInfo(keyBits(inputValue(Key).size(), mode));
    if (inputValue(Key).empty() && inputValue(Data).empty()) {
        setStatus("Enter data and a key");
        return {};
    }
    if (mode.maxIv == 0)
        setStatus("ECB is not secure: equal blocks look equal");
    return crypt({mode, true, toggles()[0].on, inputValue(Data), inputValue(Key), inputValue(Iv), inputValue(Aad)},
                 out[0], out[1]);
}

AesDecryptNode::AesDecryptNode()
    : Node("AES Decrypt", BodyKind::Preview,
           {{"ciphertext", ValueType::Bytes, InputKind::Hex},
            {"key", ValueType::Bytes, InputKind::Hex},
            {"iv", ValueType::Bytes, InputKind::Hex},
            {"aad", ValueType::Bytes, InputKind::Hex},
            {"tag", ValueType::Bytes, InputKind::Hex}},
           {{"plaintext", ValueType::Bytes}}, {{"PKCS#7 padding", true}}, {modeChoice()})
{
    choiceChanged();
}

void AesDecryptNode::choiceChanged()
{
    const Mode& mode = findMode(choices()[0]);
    showInput(Iv, mode.maxIv != 0);
    showInput(Aad, mode.authenticated);
    showInput(Tag, mode.authenticated);
    showToggle(0, mode.padded);
}

std::string AesDecryptNode::label() const
{
    return aesName(keyInfo(), choices()[0]) + " Decrypt";
}

std::string AesDecryptNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    setKeyInfo(keyBits(inputValue(Key).size(), findMode(choices()[0])));
    if (inputValue(Key).empty() && inputValue(Data).empty()) {
        setStatus("Enter data and a key");
        return {};
    }
    Bytes tag = inputValue(Tag);
    return crypt({findMode(choices()[0]), false, toggles()[0].on, inputValue(Data), inputValue(Key), inputValue(Iv),
                  inputValue(Aad)},
                 out[0], tag);
}
