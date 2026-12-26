#include <openssl/err.h>
#include <openssl/rsa.h>

#include "nodes/nodes.h"
#include "nodes/pkey.h"

namespace {

const std::vector<std::string> signHashes = {"SHA-256", "SHA-384", "SHA-512"};
const std::vector<std::string> oaepHashes = {"SHA-256", "SHA-384", "SHA-512", "SHA-1"};  // SHA-1: để tương thích

int chosenBits(const Choice& choice)
{
    return std::stoi(choice.value());  // "2048 bit"
}

Node::JobResult generateRsa(int bits, std::stop_token stop)
{
    const PkeyCtx ctx(EVP_PKEY_CTX_new_from_name(nullptr, "RSA", nullptr));
    EVP_PKEY* raw = nullptr;
    // OpenSSL gọi hàm này liên tục trong lúc tìm số nguyên tố; trả về 0 để dừng.
    const auto keepGoing = [](EVP_PKEY_CTX* c) {
        return static_cast<const std::stop_token*>(EVP_PKEY_CTX_get_app_data(c))->stop_requested() ? 0 : 1;
    };
    bool ok = ctx && EVP_PKEY_keygen_init(ctx.get()) == 1 && EVP_PKEY_CTX_set_rsa_keygen_bits(ctx.get(), bits) == 1;
    if (ok) {
        EVP_PKEY_CTX_set_app_data(ctx.get(), &stop);
        EVP_PKEY_CTX_set_cb(ctx.get(), keepGoing);
        ok = EVP_PKEY_generate(ctx.get(), &raw) == 1;
    }
    const Pkey key(raw);
    ERR_clear_error();
    if (!ok)
        return {"Key generation failed", {}};
    return {"", writePrivatePem(key.get())};
}

// Chuẩn bị mã hóa hoặc giải mã. Trả về null nếu thất bại.
PkeyCtx cipherCtx(EVP_PKEY* key, bool encrypt, bool oaep, const std::string& hash)
{
    PkeyCtx ctx(EVP_PKEY_CTX_new_from_pkey(nullptr, key, nullptr));
    const bool ok = ctx && (encrypt ? EVP_PKEY_encrypt_init(ctx.get()) : EVP_PKEY_decrypt_init(ctx.get())) == 1
                    && EVP_PKEY_CTX_set_rsa_padding(ctx.get(), oaep ? RSA_PKCS1_OAEP_PADDING : RSA_PKCS1_PADDING) == 1
                    && (!oaep
                        || (EVP_PKEY_CTX_set_rsa_oaep_md_name(ctx.get(), hash.c_str(), nullptr) == 1
                            && EVP_PKEY_CTX_set_rsa_mgf1_md_name(ctx.get(), hash.c_str(), nullptr) == 1));
    ERR_clear_error();
    return ok ? std::move(ctx) : nullptr;
}

std::vector<Choice> encryptChoices()
{
    return {{"Padding", {"OAEP", "PKCS#1 v1.5"}}, {"OAEP hash", oaepHashes}};
}

std::vector<Choice> signChoices()
{
    return {{"Padding", {"PSS", "PKCS#1 v1.5"}}, {"Hash", signHashes}};
}

// "RSA-2048 OAEP"; chưa có khóa thì bỏ phần cỡ khóa.
std::string rsaName(const std::string& keyInfo, const Choice& padding)
{
    const std::string mode = padding.value() == "PKCS#1 v1.5" ? "PKCS1" : padding.value();
    return "RSA" + (keyInfo.empty() ? "" : "-" + keyInfo) + " " + mode;
}

std::string bitsText(EVP_PKEY* key)
{
    return std::to_string(EVP_PKEY_get_bits(key));
}

}  // namespace

RsaKeygenNode::RsaKeygenNode()
    : Node("RSA Keygen", BodyKind::Preview, {}, {{"private key", ValueType::Text}, {"public key", ValueType::Text}},
           {}, {{"Size", {"2048 bit", "3072 bit", "4096 bit"}}})
{
}

std::string RsaKeygenNode::label() const
{
    return "RSA-" + std::to_string(chosenBits(choices()[0])) + " Keygen";
}

std::string RsaKeygenNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (busy())
        setStatus("Generating...");
    else if (stored().empty())
        setStatus("Press Generate");
    if (stored().empty())
        return {};
    std::string error;
    const Pkey key = readPrivatePem(stored(), "RSA", error);
    if (!key)
        return error;
    if (!busy() && EVP_PKEY_get_bits(key.get()) != chosenBits(choices()[0]))
        setStatus("Size changed: press Generate");
    out[0] = stored();
    out[1] = writePublicPem(key.get());
    return {};
}

std::string RsaKeygenNode::act()
{
    startJob([bits = chosenBits(choices()[0])](std::stop_token stop) { return generateRsa(bits, std::move(stop)); });
    setStatus("Generating...");
    return {};
}

RsaEncryptNode::RsaEncryptNode()
    : Node("RSA Encrypt", BodyKind::Preview,
           {{"plaintext", ValueType::Bytes, InputKind::Hex}, {"public key", ValueType::Text, InputKind::Text}},
           {{"ciphertext", ValueType::Bytes}}, {}, encryptChoices())
{
}

void RsaEncryptNode::choiceChanged()
{
    showChoice(1, choices()[0].selected == 0);
}

std::string RsaEncryptNode::label() const
{
    return rsaName(keyInfo(), choices()[0]) + " Encrypt";
}

std::string RsaEncryptNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    if (data.empty() && inputValue(1).empty()) {
        setStatus("Enter data and a public key");
        return {};
    }
    std::string error;
    const Pkey key = readPublicPem(inputValue(1), "RSA", error);
    if (!key)
        return error;
    setKeyInfo(bitsText(key.get()));

    const bool oaep = choices()[0].selected == 0;
    const std::string& hash = choices()[1].value();
    const int overhead = oaep ? 2 * EVP_MD_get_size(EVP_get_digestbyname(hash.c_str())) + 2 : 11;
    const int limit = EVP_PKEY_get_size(key.get()) - overhead;
    if (limit < 0)
        return "The key is too small for this padding";
    if (data.size() > static_cast<std::size_t>(limit))
        return "Data is too long: this key and padding take at most " + std::to_string(limit) + " bytes, got "
               + std::to_string(data.size());

    const PkeyCtx ctx = cipherCtx(key.get(), true, oaep, hash);
    const std::uint8_t none = 0;
    out[0].resize(static_cast<std::size_t>(EVP_PKEY_get_size(key.get())));
    std::size_t size = out[0].size();
    const bool ok =
        ctx && EVP_PKEY_encrypt(ctx.get(), out[0].data(), &size, data.empty() ? &none : data.data(), data.size()) == 1;
    ERR_clear_error();
    return ok ? "" : "Encryption failed";
}

RsaDecryptNode::RsaDecryptNode()
    : Node("RSA Decrypt", BodyKind::Preview,
           {{"ciphertext", ValueType::Bytes, InputKind::Hex}, {"private key", ValueType::Text, InputKind::Text}},
           {{"plaintext", ValueType::Bytes}}, {}, encryptChoices())
{
}

void RsaDecryptNode::choiceChanged()
{
    showChoice(1, choices()[0].selected == 0);
}

std::string RsaDecryptNode::label() const
{
    return rsaName(keyInfo(), choices()[0]) + " Decrypt";
}

std::string RsaDecryptNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    if (data.empty() && inputValue(1).empty()) {
        setStatus("Enter data and a private key");
        return {};
    }
    std::string error;
    const Pkey key = readPrivatePem(inputValue(1), "RSA", error);
    if (!key)
        return error;
    setKeyInfo(bitsText(key.get()));
    const auto keySize = static_cast<std::size_t>(EVP_PKEY_get_size(key.get()));
    if (data.size() != keySize)
        return "Ciphertext must be " + std::to_string(keySize) + " bytes for this key, got "
               + std::to_string(data.size());

    const bool oaep = choices()[0].selected == 0;
    const PkeyCtx ctx = cipherCtx(key.get(), false, oaep, choices()[1].value());
    out[0].resize(keySize);
    std::size_t size = keySize;
    const bool ok = ctx && EVP_PKEY_decrypt(ctx.get(), out[0].data(), &size, data.data(), data.size()) == 1;
    ERR_clear_error();
    if (!ok)
        return "Decryption failed: wrong key, padding or hash, or damaged data";
    out[0].resize(size);
    // OpenSSL mới cố ý trả về dữ liệu ngẫu nhiên thay vì báo lỗi, để chống tấn công Bleichenbacher.
    if (!oaep)
        setStatus("PKCS#1 v1.5 may give random bytes instead of an error if the key is wrong");
    return {};
}

RsaSignNode::RsaSignNode()
    : Node("RSA Sign", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex}, {"private key", ValueType::Text, InputKind::Text}},
           {{"signature", ValueType::Bytes}}, {}, signChoices())
{
}

std::string RsaSignNode::label() const
{
    return rsaName(keyInfo(), choices()[0]) + " Sign";
}

std::string RsaSignNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(0).empty() && inputValue(1).empty()) {
        setStatus("Enter data and a private key");
        return {};
    }
    std::string error;
    const Pkey key = readPrivatePem(inputValue(1), "RSA", error);
    if (!key)
        return error;
    setKeyInfo(bitsText(key.get()));
    return signData(key.get(), choices()[1].value().c_str(), choices()[0].selected == 0, inputValue(0), out[0]);
}

RsaVerifyNode::RsaVerifyNode()
    : Node("RSA Verify", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex},
            {"signature", ValueType::Bytes, InputKind::Hex},
            {"public key", ValueType::Text, InputKind::Text}},
           {{"result", ValueType::Bool}}, {}, signChoices())
{
}

std::string RsaVerifyNode::label() const
{
    return rsaName(keyInfo(), choices()[0]) + " Verify";
}

std::string RsaVerifyNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    if (inputValue(1).empty() && inputValue(2).empty()) {
        setStatus("Enter a signature and a public key");
        return {};
    }
    std::string error;
    const Pkey key = readPublicPem(inputValue(2), "RSA", error);
    if (!key)
        return error;
    setKeyInfo(bitsText(key.get()));
    return verifyData(key.get(), choices()[1].value().c_str(), choices()[0].selected == 0, inputValue(0),
                      inputValue(1), out[0]);
}
