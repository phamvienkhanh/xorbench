#include "nodes/nodes.h"

#include <algorithm>
#include <memory>

#include <openssl/evp.h>

namespace {

struct Algorithm {
    const char* label;  // hiện cho người dùng và lưu trong project, không được đổi
    const char* name;   // tên trong OpenSSL
    std::size_t xofSize = 0;  // SHAKE không có độ dài cố định: lấy gấp đôi mức an toàn
};

constexpr Algorithm algorithms[] = {
    {"SHA-256", "SHA2-256"},
    {"SHA-224", "SHA2-224"},
    {"SHA-384", "SHA2-384"},
    {"SHA-512", "SHA2-512"},
    {"SHA-512/224", "SHA2-512/224"},
    {"SHA-512/256", "SHA2-512/256"},
    {"SHA3-224", "SHA3-224"},
    {"SHA3-256", "SHA3-256"},
    {"SHA3-384", "SHA3-384"},
    {"SHA3-512", "SHA3-512"},
    {"SHAKE128", "SHAKE-128", 32},
    {"SHAKE256", "SHAKE-256", 64},
    {"Keccak-224", "KECCAK-224"},
    {"Keccak-256", "KECCAK-256"},
    {"Keccak-384", "KECCAK-384"},
    {"Keccak-512", "KECCAK-512"},
    {"BLAKE2b-512", "BLAKE2B-512"},
    {"BLAKE2s-256", "BLAKE2S-256"},
    {"SM3", "SM3"},
    {"RIPEMD-160 (legacy)", "RIPEMD-160"},
    {"SHA-1 (legacy)", "SHA1"},
    {"MD5 (legacy)", "MD5"},
};

const Algorithm& findAlgorithm(const std::string& label)
{
    return *std::find_if(std::begin(algorithms), std::end(algorithms),
                         [&](const Algorithm& a) { return label == a.label; });
}

Choice algorithmChoice(bool withXof)
{
    Choice choice{"Algorithm", {}};
    for (const Algorithm& a : algorithms)
        if (withXof || a.xofSize == 0)
            choice.options.emplace_back(a.label);
    return choice;
}

struct FreeMd {
    void operator()(EVP_MD* md) const { EVP_MD_free(md); }
};
struct FreeMdCtx {
    void operator()(EVP_MD_CTX* ctx) const { EVP_MD_CTX_free(ctx); }
};

}  // namespace

HashNode::HashNode()
    : Node("Hash", BodyKind::Preview, {{"data", ValueType::Bytes, InputKind::Hex}}, {{"hash", ValueType::Bytes}}, {},
           {algorithmChoice(true)})
{
}

std::string HashNode::label() const
{
    return choices()[0].value();
}

std::string HashNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Algorithm& algorithm = findAlgorithm(choices()[0].value());
    const std::unique_ptr<EVP_MD, FreeMd> md(EVP_MD_fetch(nullptr, algorithm.name, nullptr));
    if (!md)
        return std::string(algorithm.label) + " is not supported by this OpenSSL";

    const std::unique_ptr<EVP_MD_CTX, FreeMdCtx> ctx(EVP_MD_CTX_new());
    const Bytes& data = inputValue(0);
    out[0].resize(algorithm.xofSize != 0 ? algorithm.xofSize : static_cast<std::size_t>(EVP_MD_get_size(md.get())));
    const bool ok = ctx && EVP_DigestInit_ex2(ctx.get(), md.get(), nullptr) == 1
                    && EVP_DigestUpdate(ctx.get(), data.data(), data.size()) == 1
                    && (algorithm.xofSize != 0 ? EVP_DigestFinalXOF(ctx.get(), out[0].data(), out[0].size())
                                               : EVP_DigestFinal_ex(ctx.get(), out[0].data(), nullptr))
                           == 1;
    return ok ? "" : "Hashing failed";
}

HmacNode::HmacNode()
    : Node("HMAC", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex}, {"key", ValueType::Bytes, InputKind::Hex}},
           {{"mac", ValueType::Bytes}}, {}, {algorithmChoice(false)})
{
}

std::string HmacNode::label() const
{
    return "HMAC " + choices()[0].value();
}

std::string HmacNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Algorithm& algorithm = findAlgorithm(choices()[0].value());
    const std::unique_ptr<EVP_MD, FreeMd> md(EVP_MD_fetch(nullptr, algorithm.name, nullptr));
    if (!md)
        return std::string(algorithm.label) + " is not supported by this OpenSSL";

    const Bytes& data = inputValue(0);
    const Bytes& key = inputValue(1);
    const std::uint8_t none = 0;  // OpenSSL coi con trỏ key null là "chưa đặt key", khác với key rỗng
    std::size_t size = 0;
    out[0].resize(EVP_MAX_MD_SIZE);
    if (EVP_Q_mac(nullptr, "HMAC", nullptr, algorithm.name, nullptr, key.empty() ? &none : key.data(), key.size(),
                  data.empty() ? &none : data.data(), data.size(), out[0].data(), out[0].size(), &size)
        == nullptr)
        return "HMAC failed";
    out[0].resize(size);
    if (key.empty())
        setStatus("Key is empty");
    return {};
}
