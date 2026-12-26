#include "nodes/pkey.h"

#include <climits>

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

namespace {

struct FreeBio {
    void operator()(BIO* bio) const { BIO_free(bio); }
};
using Bio = std::unique_ptr<BIO, FreeBio>;

struct FreeMdCtx {
    void operator()(EVP_MD_CTX* ctx) const { EVP_MD_CTX_free(ctx); }
};
using MdCtx = std::unique_ptr<EVP_MD_CTX, FreeMdCtx>;

// Nếu không có hàm này, gặp khóa có mật khẩu OpenSSL sẽ hỏi trên terminal và làm treo app.
int noPassword(char*, int, int, void*)
{
    return -1;
}

Pkey readPem(const Bytes& pem, const char* type, bool isPrivate, std::string& error)
{
    const std::string what = isPrivate ? "private key" : "public key";
    if (pem.empty()) {
        error = "The " + what + " is empty";
        return nullptr;
    }
    if (pem.size() > INT_MAX) {
        error = "The " + what + " is too large";
        return nullptr;
    }
    const Bio bio(BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size())));
    Pkey key(isPrivate ? PEM_read_bio_PrivateKey(bio.get(), nullptr, noPassword, nullptr)
                       : PEM_read_bio_PUBKEY(bio.get(), nullptr, noPassword, nullptr));
    ERR_clear_error();
    if (!key) {
        const bool encrypted = toString(pem).find("ENCRYPTED") != std::string::npos;
        error = encrypted ? "Password-protected keys are not supported" : "Not a valid PEM " + what;
        return nullptr;
    }
    if (EVP_PKEY_is_a(key.get(), type) != 1) {
        error = "Not an " + std::string(type) + " key";
        return nullptr;
    }
    return key;
}

Bytes takeBio(const Bio& bio)
{
    char* data = nullptr;
    const long size = BIO_get_mem_data(bio.get(), &data);
    return size > 0 ? Bytes(data, data + size) : Bytes{};
}

bool checkRawSize(const Bytes& raw, const char* what, std::string& error)
{
    if (raw.size() == 32)
        return true;
    error = std::string("The ") + what + " key must be 32 bytes, got " + std::to_string(raw.size());
    return false;
}

const std::uint8_t* pointer(const Bytes& bytes)
{
    static const std::uint8_t none = 0;
    return bytes.empty() ? &none : bytes.data();
}

bool setPss(EVP_PKEY_CTX* ctx, bool pss, int saltLength)
{
    return !pss
           || (EVP_PKEY_CTX_set_rsa_padding(ctx, RSA_PKCS1_PSS_PADDING) == 1
               && EVP_PKEY_CTX_set_rsa_pss_saltlen(ctx, saltLength) == 1);
}

}  // namespace

Pkey readPrivatePem(const Bytes& pem, const char* type, std::string& error)
{
    return readPem(pem, type, true, error);
}

Pkey readPublicPem(const Bytes& pem, const char* type, std::string& error)
{
    return readPem(pem, type, false, error);
}

Bytes writePrivatePem(EVP_PKEY* key)
{
    const Bio bio(BIO_new(BIO_s_mem()));
    if (PEM_write_bio_PrivateKey(bio.get(), key, nullptr, nullptr, 0, nullptr, nullptr) != 1)
        return {};
    return takeBio(bio);
}

Bytes writePublicPem(EVP_PKEY* key)
{
    const Bio bio(BIO_new(BIO_s_mem()));
    if (PEM_write_bio_PUBKEY(bio.get(), key) != 1)
        return {};
    return takeBio(bio);
}

Pkey readRawPrivate(const Bytes& raw, const char* type, std::string& error)
{
    if (!checkRawSize(raw, "private", error))
        return nullptr;
    Pkey key(EVP_PKEY_new_raw_private_key_ex(nullptr, type, nullptr, raw.data(), raw.size()));
    if (!key)
        error = "Not a valid private key";
    ERR_clear_error();
    return key;
}

Pkey readRawPublic(const Bytes& raw, const char* type, std::string& error)
{
    if (!checkRawSize(raw, "public", error))
        return nullptr;
    Pkey key(EVP_PKEY_new_raw_public_key_ex(nullptr, type, nullptr, raw.data(), raw.size()));
    if (!key)
        error = "Not a valid public key";
    ERR_clear_error();
    return key;
}

Bytes writeRawPrivate(EVP_PKEY* key)
{
    Bytes raw(32);
    std::size_t size = raw.size();
    return EVP_PKEY_get_raw_private_key(key, raw.data(), &size) == 1 ? raw : Bytes{};
}

Bytes writeRawPublic(EVP_PKEY* key)
{
    Bytes raw(32);
    std::size_t size = raw.size();
    return EVP_PKEY_get_raw_public_key(key, raw.data(), &size) == 1 ? raw : Bytes{};
}

Pkey generateKey(const char* type, const char* curve)
{
    Pkey key(curve != nullptr ? EVP_PKEY_Q_keygen(nullptr, nullptr, type, curve)
                              : EVP_PKEY_Q_keygen(nullptr, nullptr, type));
    ERR_clear_error();
    return key;
}

std::string signData(EVP_PKEY* key, const char* digest, bool pss, const Bytes& data, Bytes& signature)
{
    const MdCtx ctx(EVP_MD_CTX_new());
    EVP_PKEY_CTX* keyCtx = nullptr;
    std::size_t size = 0;
    bool ok = EVP_DigestSignInit_ex(ctx.get(), &keyCtx, digest, nullptr, nullptr, key, nullptr) == 1
              && setPss(keyCtx, pss, RSA_PSS_SALTLEN_DIGEST)
              && EVP_DigestSign(ctx.get(), nullptr, &size, pointer(data), data.size()) == 1;
    if (ok) {
        signature.resize(size);
        ok = EVP_DigestSign(ctx.get(), signature.data(), &size, pointer(data), data.size()) == 1;
        signature.resize(size);  // chữ ký ECDSA có thể ngắn hơn mức tối đa
    }
    ERR_clear_error();
    return ok ? "" : "Signing failed: the key may be too small for this hash";
}

std::string verifyData(EVP_PKEY* key, const char* digest, bool pss, const Bytes& data, const Bytes& signature,
                       Bytes& result)
{
    if (signature.empty())
        return "The signature is empty";
    const MdCtx ctx(EVP_MD_CTX_new());
    EVP_PKEY_CTX* keyCtx = nullptr;
    if (EVP_DigestVerifyInit_ex(ctx.get(), &keyCtx, digest, nullptr, nullptr, key, nullptr) != 1
        || !setPss(keyCtx, pss, RSA_PSS_SALTLEN_AUTO)) {
        ERR_clear_error();
        return "This key cannot verify signatures";
    }
    const bool valid = EVP_DigestVerify(ctx.get(), signature.data(), signature.size(), pointer(data), data.size()) == 1;
    ERR_clear_error();
    result = boolBytes(valid);
    return {};
}

std::string deriveSecret(EVP_PKEY* key, EVP_PKEY* peer, Bytes& secret)
{
    const PkeyCtx ctx(EVP_PKEY_CTX_new_from_pkey(nullptr, key, nullptr));
    std::size_t size = 0;
    bool ok = ctx && EVP_PKEY_derive_init(ctx.get()) == 1 && EVP_PKEY_derive_set_peer(ctx.get(), peer) == 1
              && EVP_PKEY_derive(ctx.get(), nullptr, &size) == 1;
    if (ok) {
        secret.resize(size);
        ok = EVP_PKEY_derive(ctx.get(), secret.data(), &size) == 1;
        secret.resize(size);
    }
    ERR_clear_error();
    return ok ? "" : "Key exchange failed: the peer public key is not usable";
}
