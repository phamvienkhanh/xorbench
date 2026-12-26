#include "nodes/nodes.h"

#include <charconv>
#include <memory>
#include <mutex>

#include <openssl/core_names.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>

namespace {

enum Algorithm { Hkdf, Pbkdf2, Scrypt, Argon2id };

enum Input { Secret, Salt, Info, Iterations, N, R, P, Passes, Memory, Lanes, Length };

constexpr std::uint64_t maxLength = 1024;
// Giới hạn khối lượng tính: mức cao nhất mất khoảng vài giây và 1 GiB RAM.
constexpr std::uint64_t maxPbkdf2Work = 20'000'000;  // số vòng nhân số khối
constexpr std::uint64_t maxMemory = 1024 * 1024;     // KiB
constexpr std::uint64_t maxMemoryWork = 4 * maxMemory;  // scrypt chậm hơn nên chỉ được một nửa

struct FreeKdf {
    void operator()(EVP_KDF* kdf) const { EVP_KDF_free(kdf); }
};
struct FreeKdfCtx {
    void operator()(EVP_KDF_CTX* ctx) const { EVP_KDF_CTX_free(ctx); }
};

std::unique_ptr<EVP_KDF, FreeKdf> fetchKdf(int algorithm)
{
    constexpr const char* names[] = {"HKDF", "PBKDF2", "SCRYPT", "ARGON2ID"};
    std::unique_ptr<EVP_KDF, FreeKdf> kdf(EVP_KDF_fetch(nullptr, names[algorithm], nullptr));
    ERR_clear_error();
    return kdf;
}

// Tên hash trong lựa chọn có thể kèm "(legacy)".
std::string digestName(const Choice& hash)
{
    return hash.value().substr(0, hash.value().find(' '));
}

std::size_t digestSize(const std::string& digest)
{
    return static_cast<std::size_t>(EVP_MD_get_size(EVP_get_digestbyname(digest.c_str())));
}

}  // namespace

// Mọi thứ quyết định kết quả. Tham số không dùng để là 0.
struct KdfNode::Job {
    int algorithm;
    std::string digest;
    Bytes secret;
    Bytes salt;
    Bytes info;
    std::uint64_t cost;    // iterations, N hoặc passes
    std::uint64_t block;   // r hoặc memory
    std::uint64_t lanes;   // p hoặc lanes
    std::uint64_t length;

    bool operator==(const Job&) const = default;

    JobResult run() const
    {
        const auto kdf = fetchKdf(algorithm);
        const std::unique_ptr<EVP_KDF_CTX, FreeKdfCtx> ctx(EVP_KDF_CTX_new(kdf.get()));
        std::uint8_t none = 0;
        const auto octets = [&](const char* name, const Bytes& bytes) {
            return OSSL_PARAM_construct_octet_string(
                name, bytes.empty() ? &none : const_cast<std::uint8_t*>(bytes.data()), bytes.size());
        };
        std::uint64_t costValue = cost;
        std::uint64_t memoryLimit = 2 * maxMemory * 1024;
        auto cost32 = static_cast<std::uint32_t>(cost);
        auto block32 = static_cast<std::uint32_t>(block);
        auto lanes32 = static_cast<std::uint32_t>(lanes);
        int noLowerBounds = 1;

        std::vector<OSSL_PARAM> params;
        params.push_back(octets(algorithm == Hkdf ? OSSL_KDF_PARAM_KEY : OSSL_KDF_PARAM_PASSWORD, secret));
        params.push_back(octets(OSSL_KDF_PARAM_SALT, salt));
        if (algorithm == Hkdf || algorithm == Pbkdf2)
            params.push_back(OSSL_PARAM_construct_utf8_string(OSSL_KDF_PARAM_DIGEST, const_cast<char*>(digest.c_str()), 0));
        if (algorithm == Hkdf) {
            params.push_back(octets(OSSL_KDF_PARAM_INFO, info));
        } else if (algorithm == Pbkdf2) {
            params.push_back(OSSL_PARAM_construct_uint64(OSSL_KDF_PARAM_ITER, &costValue));
            params.push_back(OSSL_PARAM_construct_int(OSSL_KDF_PARAM_PKCS5, &noLowerBounds));
        } else if (algorithm == Scrypt) {
            params.push_back(OSSL_PARAM_construct_uint64(OSSL_KDF_PARAM_SCRYPT_N, &costValue));
            params.push_back(OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_SCRYPT_R, &block32));
            params.push_back(OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_SCRYPT_P, &lanes32));
            params.push_back(OSSL_PARAM_construct_uint64(OSSL_KDF_PARAM_SCRYPT_MAXMEM, &memoryLimit));
        } else {
            // Viết thẳng tên: OpenSSL trước 3.2 chưa có Argon2 và các hằng số này.
            params.push_back(OSSL_PARAM_construct_uint32("iter", &cost32));
            params.push_back(OSSL_PARAM_construct_uint32("memcost", &block32));
            params.push_back(OSSL_PARAM_construct_uint32("lanes", &lanes32));
        }
        params.push_back(OSSL_PARAM_construct_end());

        Bytes key(length);
        const bool ok = ctx && EVP_KDF_derive(ctx.get(), key.data(), key.size(), params.data()) == 1;
        ERR_clear_error();
        return ok ? JobResult{"", std::move(key)} : JobResult{"Key derivation failed", {}};
    }
};

KdfNode::KdfNode()
    : Node("KDF", BodyKind::Preview,
           {{"secret", ValueType::Bytes, InputKind::Hex},
            {"salt", ValueType::Bytes, InputKind::Hex},
            {"info", ValueType::Text, InputKind::Text},
            {"iterations", ValueType::Number, InputKind::Line, toBytes("600000")},
            {"N", ValueType::Number, InputKind::Line, toBytes("16384")},
            {"r", ValueType::Number, InputKind::Line, toBytes("8")},
            {"p", ValueType::Number, InputKind::Line, toBytes("1")},
            {"passes", ValueType::Number, InputKind::Line, toBytes("3")},
            {"memory KiB", ValueType::Number, InputKind::Line, toBytes("65536")},
            {"lanes", ValueType::Number, InputKind::Line, toBytes("4")},
            {"length", ValueType::Number, InputKind::Line, toBytes("32")}},
           {{"key", ValueType::Bytes}}, {},
           {{"Algorithm", {"HKDF", "PBKDF2", "scrypt", "Argon2id"}},
            {"Hash", {"SHA-256", "SHA-384", "SHA-512", "SHA-1 (legacy)"}}})
{
    choiceChanged();
}

KdfNode::~KdfNode() = default;

void KdfNode::choiceChanged()
{
    const int algorithm = choices()[0].selected;
    // Mật khẩu thường được gõ bằng chữ, còn khóa của HKDF là byte.
    const bool bytes = algorithm == Hkdf;
    setInputType(Secret, bytes ? ValueType::Bytes : ValueType::Text, bytes ? InputKind::Hex : InputKind::Text);
    showInput(Info, algorithm == Hkdf);
    showInput(Iterations, algorithm == Pbkdf2);
    for (const int i : {N, R, P})
        showInput(i, algorithm == Scrypt);
    for (const int i : {Passes, Memory, Lanes})
        showInput(i, algorithm == Argon2id);
    showChoice(1, algorithm == Hkdf || algorithm == Pbkdf2);
}

std::string KdfNode::label() const
{
    const std::string& name = choices()[0].value();
    return choices()[1].visible ? name + " " + digestName(choices()[1]) : name;
}

// Đọc các tham số. Trả về thông báo lỗi nếu có số không hợp lệ.
std::string KdfNode::readJob(Job& job) const
{
    std::string error;
    const auto number = [&](int input, std::uint64_t min, std::uint64_t max) {
        const std::string text = toString(inputValue(input));
        std::uint64_t value = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
        const bool ok = parsed.ec == std::errc() && parsed.ptr == text.data() + text.size() && value >= min && value <= max;
        if (!ok && error.empty())
            error = inputs()[input].name + " must be " + std::to_string(min) + " to " + std::to_string(max);
        return value;
    };
    job.algorithm = choices()[0].selected;
    job.secret = inputValue(Secret);
    job.salt = inputValue(Salt);
    if (choices()[1].visible)
        job.digest = digestName(choices()[1]);
    job.length = number(Length, 1, maxLength);
    if (job.algorithm == Hkdf) {
        job.info = inputValue(Info);
    } else if (job.algorithm == Pbkdf2) {
        const std::size_t size = digestSize(job.digest);
        const std::uint64_t blocks = error.empty() ? (job.length + size - 1) / size : 1;
        job.cost = number(Iterations, 1, maxPbkdf2Work / blocks);
    } else if (job.algorithm == Scrypt) {
        job.cost = number(N, 2, maxMemory);
        job.block = number(R, 1, 1024);
        job.lanes = number(P, 1, 1024);
        if (error.empty() && (job.cost & (job.cost - 1)) != 0)
            return "N must be a power of 2";
        if (error.empty() && job.cost * job.block / 8 > maxMemory)  // 128 * N * r byte
            return "N and r need more than 1 GiB of memory";
        if (error.empty() && job.cost * job.block / 8 * job.lanes > maxMemoryWork / 2)
            return "N, r and p together are too large";
    } else {
        job.cost = number(Passes, 1, 1024);
        job.lanes = number(Lanes, 1, 64);
        job.block = number(Memory, 8 * (error.empty() ? job.lanes : 1), maxMemory);
        if (error.empty() && job.length < 4)
            return "Argon2 length must be at least 4";
        if (error.empty() && job.salt.size() < 8)
            return "Argon2 salt must be at least 8 bytes, got " + std::to_string(job.salt.size());
        if (error.empty() && job.cost * job.block > maxMemoryWork)
            return "passes and memory together are too large";
    }
    return error;
}

std::string KdfNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    if (inputValue(Secret).empty() && inputValue(Salt).empty() && !connected[Secret] && !connected[Salt]) {
        setStatus(choices()[0].selected == Hkdf ? "Enter a secret" : "Enter a password and a salt");
        return {};
    }
    Job job{};
    if (std::string error = readJob(job); !error.empty())
        return error;
    if (!fetchKdf(job.algorithm))
        return choices()[0].value() + " is not supported by this OpenSSL";

    // HKDF tính xong ngay. Các thuật toán khác cố ý chậm nên chạy nền.
    if (job.algorithm == Hkdf) {
        JobResult result = job.run();
        out[0] = std::move(result.value);
        return result.error;
    }
    if (done_ && *done_ == job) {
        out[0] = result_.value;
        return result_.error;
    }
    if (!busy()) {
        running_ = std::make_unique<Job>(job);
        startJob([job](const std::stop_token& stop) {
            // Lần lượt từng việc, để nhiều node không cùng lúc chiếm nhiều RAM.
            static std::mutex oneAtATime;
            const std::lock_guard lock(oneAtATime);
            return stop.stop_requested() ? JobResult{} : job.run();
        });
    }
    // Đang tính với tham số cũ thì chờ xong rồi tính lại, xem jobDone().
    setStatus("Deriving...");
    setOutputState(0, OutputState::Waiting);
    return {};
}

void KdfNode::jobDone(JobResult result)
{
    done_ = std::move(running_);
    result_ = std::move(result);
    recompute();
}
