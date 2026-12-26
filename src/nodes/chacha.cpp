#include "nodes/nodes.h"

#include <climits>
#include <memory>

#include <openssl/err.h>
#include <openssl/evp.h>

namespace {

constexpr std::size_t keySize = 32;
constexpr std::size_t nonceSize = 12;
constexpr std::size_t tagSize = 16;

// Thứ tự port, dùng chung cho hai node.
enum Input { Data, Key, Nonce, Aad, Tag };

struct FreeCtx {
    void operator()(EVP_CIPHER_CTX* ctx) const { EVP_CIPHER_CTX_free(ctx); }
};

std::string checkSize(const char* name, const Bytes& value, std::size_t size)
{
    if (value.size() == size)
        return {};
    return std::string(name) + " must be " + std::to_string(size) + " bytes, got " + std::to_string(value.size());
}

// tag: đầu ra khi mã hóa, đầu vào khi giải mã.
std::string crypt(bool encrypt, const Bytes& data, const Bytes& key, const Bytes& nonce, const Bytes& aad, Bytes& out,
                  Bytes& tag)
{
    std::string error = checkSize("Key", key, keySize);
    if (error.empty())
        error = checkSize("Nonce", nonce, nonceSize);
    if (error.empty() && !encrypt)
        error = checkSize("Tag", tag, tagSize);
    if (error.empty() && (data.size() > INT_MAX || aad.size() > INT_MAX))
        error = "Data is too large (2 GB max)";
    if (!error.empty())
        return error;

    const std::unique_ptr<EVP_CIPHER_CTX, FreeCtx> owner(EVP_CIPHER_CTX_new());
    EVP_CIPHER_CTX* ctx = owner.get();
    int length = 0;
    int tail = 0;
    Bytes result(data.size());
    bool ok = ctx != nullptr
              && EVP_CipherInit_ex2(ctx, EVP_chacha20_poly1305(), key.data(), nonce.data(), encrypt ? 1 : 0, nullptr) == 1;
    if (!encrypt)
        ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, tagSize, tag.data()) == 1;
    if (!aad.empty())
        ok = ok && EVP_CipherUpdate(ctx, nullptr, &length, aad.data(), static_cast<int>(aad.size())) == 1;
    length = 0;
    if (!data.empty())
        ok = ok && EVP_CipherUpdate(ctx, result.data(), &length, data.data(), static_cast<int>(data.size())) == 1;
    std::uint8_t none = 0;
    ok = ok && EVP_CipherFinal_ex(ctx, data.empty() ? &none : result.data() + length, &tail) == 1;
    if (encrypt) {
        tag.resize(tagSize);
        ok = ok && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_GET_TAG, tagSize, tag.data()) == 1;
    }
    ERR_clear_error();
    if (!ok)
        return encrypt ? "Encryption failed" : "Authentication failed: wrong key, nonce, AAD or tag";
    out = std::move(result);
    return {};
}

}  // namespace

ChaChaEncryptNode::ChaChaEncryptNode()
    : Node("ChaCha20 Encrypt", BodyKind::Preview,
           {{"plaintext", ValueType::Bytes, InputKind::Hex},
            {"key", ValueType::Bytes, InputKind::Hex},
            {"nonce", ValueType::Bytes, InputKind::Hex},
            {"aad", ValueType::Bytes, InputKind::Hex}},
           {{"ciphertext", ValueType::Bytes}, {"tag", ValueType::Bytes}})
{
}

std::string ChaChaEncryptNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(Key).empty() && inputValue(Data).empty()) {
        setStatus("Enter data and a key");
        return {};
    }
    return crypt(true, inputValue(Data), inputValue(Key), inputValue(Nonce), inputValue(Aad), out[0], out[1]);
}

ChaChaDecryptNode::ChaChaDecryptNode()
    : Node("ChaCha20 Decrypt", BodyKind::Preview,
           {{"ciphertext", ValueType::Bytes, InputKind::Hex},
            {"key", ValueType::Bytes, InputKind::Hex},
            {"nonce", ValueType::Bytes, InputKind::Hex},
            {"aad", ValueType::Bytes, InputKind::Hex},
            {"tag", ValueType::Bytes, InputKind::Hex}},
           {{"plaintext", ValueType::Bytes}})
{
}

std::string ChaChaDecryptNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(Key).empty() && inputValue(Data).empty()) {
        setStatus("Enter data and a key");
        return {};
    }
    Bytes tag = inputValue(Tag);
    return crypt(false, inputValue(Data), inputValue(Key), inputValue(Nonce), inputValue(Aad), out[0], tag);
}
