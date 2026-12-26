#pragma once

#include <memory>
#include <string>

#include <openssl/evp.h>

#include "core/node.h"

// Phần dùng chung của các node khóa công khai.

struct FreePkey {
    void operator()(EVP_PKEY* key) const { EVP_PKEY_free(key); }
};
struct FreePkeyCtx {
    void operator()(EVP_PKEY_CTX* ctx) const { EVP_PKEY_CTX_free(ctx); }
};
using Pkey = std::unique_ptr<EVP_PKEY, FreePkey>;
using PkeyCtx = std::unique_ptr<EVP_PKEY_CTX, FreePkeyCtx>;

// Đọc khóa PEM và kiểm tra loại ("RSA" hoặc "EC"). Trả về null và đặt error nếu hỏng.
Pkey readPrivatePem(const Bytes& pem, const char* type, std::string& error);
Pkey readPublicPem(const Bytes& pem, const char* type, std::string& error);

// Rỗng nếu thất bại.
Bytes writePrivatePem(EVP_PKEY* key);
Bytes writePublicPem(EVP_PKEY* key);

// Khóa thô 32 byte của X25519 và Ed25519.
Pkey readRawPrivate(const Bytes& raw, const char* type, std::string& error);
Pkey readRawPublic(const Bytes& raw, const char* type, std::string& error);
Bytes writeRawPrivate(EVP_PKEY* key);
Bytes writeRawPublic(EVP_PKEY* key);

Pkey generateKey(const char* type, const char* curve = nullptr);

// digest = nullptr với Ed25519. pss chỉ dùng cho RSA. Trả về thông báo lỗi.
std::string signData(EVP_PKEY* key, const char* digest, bool pss, const Bytes& data, Bytes& signature);

// result là Bool. Chữ ký sai không phải là lỗi.
std::string verifyData(EVP_PKEY* key, const char* digest, bool pss, const Bytes& data, const Bytes& signature,
                       Bytes& result);

std::string deriveSecret(EVP_PKEY* key, EVP_PKEY* peer, Bytes& secret);
