#include "core/der.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <utility>

#include "core/inspect.h"

namespace {

constexpr int maxDepth = 40;

constexpr std::pair<const char*, const char*> knownIds[] = {
    {"1.2.840.113549.1.1.1", "rsaEncryption"},
    {"1.2.840.113549.1.1.7", "RSAES-OAEP"},
    {"1.2.840.113549.1.1.8", "mgf1"},
    {"1.2.840.113549.1.1.10", "RSASSA-PSS"},
    {"1.2.840.113549.1.1.5", "sha1WithRSAEncryption"},
    {"1.2.840.113549.1.1.11", "sha256WithRSAEncryption"},
    {"1.2.840.113549.1.1.12", "sha384WithRSAEncryption"},
    {"1.2.840.113549.1.1.13", "sha512WithRSAEncryption"},
    {"1.2.840.10045.2.1", "ecPublicKey"},
    {"1.2.840.10045.3.1.7", "P-256"},
    {"1.3.132.0.34", "P-384"},
    {"1.3.132.0.35", "P-521"},
    {"1.3.132.0.10", "secp256k1"},
    {"1.2.840.10045.4.3.2", "ecdsa-with-SHA256"},
    {"1.2.840.10045.4.3.3", "ecdsa-with-SHA384"},
    {"1.2.840.10045.4.3.4", "ecdsa-with-SHA512"},
    {"1.3.101.110", "X25519"},
    {"1.3.101.111", "X448"},
    {"1.3.101.112", "Ed25519"},
    {"1.3.101.113", "Ed448"},
    {"1.3.14.3.2.26", "sha1"},
    {"2.16.840.1.101.3.4.2.1", "sha256"},
    {"2.16.840.1.101.3.4.2.2", "sha384"},
    {"2.16.840.1.101.3.4.2.3", "sha512"},
    {"2.16.840.1.101.3.4.1.2", "aes-128-cbc"},
    {"2.16.840.1.101.3.4.1.22", "aes-192-cbc"},
    {"2.16.840.1.101.3.4.1.42", "aes-256-cbc"},
    {"1.2.840.113549.1.5.13", "PBES2"},
    {"1.2.840.113549.1.5.12", "PBKDF2"},
    {"1.2.840.113549.2.9", "hmacWithSHA256"},
    {"1.2.840.113549.1.7.1", "pkcs7-data"},
    {"1.2.840.113549.1.7.2", "pkcs7-signedData"},
    {"1.2.840.113549.1.9.1", "emailAddress"},
    {"2.5.4.3", "commonName"},
    {"2.5.4.5", "serialNumber"},
    {"2.5.4.6", "countryName"},
    {"2.5.4.7", "localityName"},
    {"2.5.4.8", "stateOrProvinceName"},
    {"2.5.4.10", "organizationName"},
    {"2.5.4.11", "organizationalUnitName"},
    {"2.5.29.14", "subjectKeyIdentifier"},
    {"2.5.29.15", "keyUsage"},
    {"2.5.29.17", "subjectAltName"},
    {"2.5.29.19", "basicConstraints"},
    {"2.5.29.31", "cRLDistributionPoints"},
    {"2.5.29.32", "certificatePolicies"},
    {"2.5.29.35", "authorityKeyIdentifier"},
    {"2.5.29.37", "extKeyUsage"},
    {"1.3.6.1.5.5.7.1.1", "authorityInfoAccess"},
    {"1.3.6.1.5.5.7.3.1", "serverAuth"},
    {"1.3.6.1.5.5.7.3.2", "clientAuth"},
};

std::string objectId(const std::uint8_t* p, std::size_t size)
{
    std::string text;
    std::uint64_t part = 0;
    for (std::size_t i = 0; i < size; ++i) {
        if (part >> 57 != 0)
            return "";
        part = part << 7 | (p[i] & 0x7Fu);
        if (p[i] & 0x80)
            continue;
        if (text.empty()) {
            const std::uint64_t first = std::min<std::uint64_t>(part / 40, 2);
            text = std::to_string(first) + "." + std::to_string(part - first * 40);
        } else {
            text += "." + std::to_string(part);
        }
        part = 0;
    }
    if (size == 0 || p[size - 1] & 0x80)
        return "";
    for (const auto& [id, name] : knownIds)
        if (text == id)
            return text + "  " + name;
    return text;
}

std::string shortHex(const std::uint8_t* p, std::size_t size)
{
    constexpr std::size_t most = 32;
    return hexText(Bytes(p, p + std::min(size, most)), " ") + (size > most ? " ..." : "");
}

const char* universalName(unsigned tag)
{
    switch (tag) {
    case 1: return "BOOLEAN";
    case 2: return "INTEGER";
    case 3: return "BIT STRING";
    case 4: return "OCTET STRING";
    case 5: return "NULL";
    case 6: return "OBJECT ID";
    case 10: return "ENUMERATED";
    case 12: return "UTF8String";
    case 16: return "SEQUENCE";
    case 17: return "SET";
    case 18: return "NumericString";
    case 19: return "PrintableString";
    case 20: return "T61String";
    case 22: return "IA5String";
    case 23: return "UTCTime";
    case 24: return "GeneralizedTime";
    case 26: return "VisibleString";
    case 28: return "UniversalString";
    case 30: return "BMPString";
    default: return nullptr;
    }
}

bool isText(unsigned tag)
{
    return tag == 12 || (tag >= 18 && tag <= 20) || (tag >= 22 && tag <= 24) || tag == 26;
}

class Reader {
public:
    explicit Reader(const Bytes& data) : data_(data) {}

    // Đọc mọi phần tử trong [at, end). strict: chỉ chấp nhận khi khớp hoàn toàn.
    bool read(std::size_t at, std::size_t end, int depth, bool strict)
    {
        while (at < end) {
            if (tree.items.size() >= maxDerItems)
                return fail(at, "there are too many elements");
            if (depth > maxDepth)
                return fail(at, "elements are nested too deeply");
            const std::size_t begin = at;
            const unsigned first = data_[at++];
            unsigned long tag = first & 0x1F;
            if (tag == 0x1F) {
                tag = 0;
                do {
                    if (at == end || tag >> 21 != 0)
                        return fail(begin, "the tag is not valid");
                    tag = tag << 7 | (data_[at] & 0x7Fu);
                } while (data_[at++] & 0x80);
            }
            const unsigned kind = first >> 6;
            const char* name = kind == 0 ? universalName(static_cast<unsigned>(tag)) : nullptr;
            // Phần tử đầu tiên luôn là loại chuẩn, nhờ vậy text thường không bị coi là DER.
            if (name == nullptr && (kind == 0 || begin == 0))
                return fail(begin, "the tag is not known");
            if (at == end)
                return fail(begin, "the length is missing");
            std::size_t size = data_[at++];
            if (size >= 0x80) {
                std::size_t count = size & 0x7F;
                if (count == 0 || count > 8 || count > end - at)
                    return fail(begin, "the length is not valid");
                size = 0;
                for (; count > 0; --count)
                    size = size << 8 | data_[at++];
            }
            const std::size_t missing = size > end - at ? size - (end - at) : 0;
            if (missing > 0 && strict)
                return false;
            size -= missing;

            const char* const kinds[] = {"", "APPLICATION ", "", "PRIVATE "};
            const std::size_t index = tree.items.size();
            tree.items.push_back({begin, at - begin, size, depth,
                                  name != nullptr ? name : "[" + (kinds[kind] + std::to_string(tag)) + "]", ""});
            if (first & 0x20) {
                if (!read(at, at + size, depth + 1, strict))
                    return false;
            } else if (missing > 0 || !contains(kind, tag, at, size, depth)) {
                tree.items[index].value = valueOf(kind == 0 ? static_cast<unsigned>(tag) : 0, at, size);
            }
            if (missing > 0)
                return fail(begin, "the data ends " + std::to_string(missing) + " bytes too early");
            at += size;
        }
        return true;
    }

    DerTree tree;

private:
    bool fail(std::size_t at, const std::string& reason)
    {
        if (tree.error.empty())
            tree.error = "Stops at offset " + std::to_string(at) + ": " + reason;
        return false;
    }

    // OCTET STRING và BIT STRING hay chứa một cấu trúc khác, ví dụ khóa RSA trong PKCS#8.
    bool contains(unsigned kind, unsigned long tag, std::size_t at, std::size_t size, int depth)
    {
        const std::size_t skip = tag == 3 ? 1 : 0;
        if (kind != 0 || (tag != 3 && tag != 4) || size < skip + 2 || (skip == 1 && data_[at] != 0))
            return false;
        // Dữ liệu ngẫu nhiên cũng có lúc giống DER, ví dụ điểm trên đường cong bắt đầu bằng 04.
        const std::uint8_t first = data_[at + skip];
        if (first != 0x30 && (tag == 3 || (first != 0x03 && first != 0x04)))
            return false;
        const std::size_t before = tree.items.size();
        const std::string error = tree.error;
        if (read(at + skip, at + size, depth + 1, true))
            return true;
        tree.items.resize(before);
        tree.error = error;
        return false;
    }

    std::string valueOf(unsigned tag, std::size_t at, std::size_t size) const
    {
        const std::uint8_t* p = data_.data() + at;
        if (tag == 1 && size == 1)
            return *p != 0 ? "true" : "false";
        if ((tag == 2 || tag == 10) && size > 0 && size <= 8) {
            std::uint64_t value = p[0] & 0x80 ? ~std::uint64_t{0} : 0;
            for (std::size_t i = 0; i < size; ++i)
                value = value << 8 | p[i];
            return std::to_string(static_cast<std::int64_t>(value));
        }
        if (tag == 6)
            if (std::string id = objectId(p, size); !id.empty())
                return id;
        if (isText(tag))
            return rowText(data_, {static_cast<std::uint32_t>(at), static_cast<std::uint32_t>(std::min<std::size_t>(size, 200))});
        return shortHex(p, size);
    }

    const Bytes& data_;
};

}  // namespace

DerTree readDer(const Bytes& data)
{
    Reader reader(data);
    reader.read(0, data.size(), 0, false);
    return std::move(reader.tree);
}

std::optional<Bytes> decodePem(const Bytes& text)
{
    const std::string_view all(reinterpret_cast<const char*>(text.data()), text.size());
    const std::size_t begin = all.find("-----BEGIN ");
    const std::size_t line = begin == std::string_view::npos ? begin : all.find('\n', begin);
    const std::size_t end = line == std::string_view::npos ? line : all.find("-----END ", line);
    if (end == std::string_view::npos)
        return std::nullopt;

    constexpr std::string_view digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    Bytes decoded;
    unsigned bits = 0;
    int count = 0;
    for (const char c : all.substr(line, end - line)) {
        if (c == '\n' || c == '\r' || c == ' ' || c == '=')
            continue;
        const std::size_t digit = digits.find(c);
        if (digit == std::string_view::npos)
            return std::nullopt;
        bits = (bits << 6 | static_cast<unsigned>(digit)) & 0xFFFFFF;
        count += 6;
        if (count >= 8) {
            count -= 8;
            decoded.push_back(static_cast<std::uint8_t>(bits >> count));
        }
    }
    return decoded;
}
