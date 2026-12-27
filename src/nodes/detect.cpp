#include "nodes/nodes.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "core/statistics.h"

using namespace std::string_view_literals;

namespace {

struct Signature {
    std::size_t offset;
    std::string_view bytes;
    const char* name;
};

constexpr Signature signatures[] = {
    {0, "\x89PNG\r\n\x1A\n"sv, "PNG image"},
    {0, "\xFF\xD8\xFF"sv, "JPEG image"},
    {0, "GIF87a"sv, "GIF image"},
    {0, "GIF89a"sv, "GIF image"},
    {0, "BM"sv, "BMP image"},
    {8, "WEBP"sv, "WebP image"},
    {8, "WAVE"sv, "WAV audio"},
    {8, "AVI "sv, "AVI video"},
    {4, "ftyp"sv, "MP4 or similar media"},
    {0, "ID3"sv, "MP3 audio"},
    {0, "OggS"sv, "Ogg media"},
    {0, "fLaC"sv, "FLAC audio"},
    {0, "%PDF-"sv, "PDF document"},
    {0, "PK\x03\x04"sv, "ZIP archive, or a DOCX, JAR, APK file"},
    {0, "PK\x05\x06"sv, "ZIP archive, empty"},
    {0, "\x1F\x8B\x08"sv, "Gzip data"},
    {0, "BZh"sv, "Bzip2 data"},
    {0, "\xFD"
        "7zXZ\0"sv, "XZ data"},
    {0, "\x28\xB5\x2F\xFD"sv, "Zstandard data"},
    {0, "7z\xBC\xAF\x27\x1C"sv, "7-Zip archive"},
    {0, "Rar!\x1A\x07"sv, "RAR archive"},
    {257, "ustar"sv, "TAR archive"},
    {0, "\x7F"
        "ELF"sv, "ELF program (Linux)"},
    {0, "\xCA\xFE\xBA\xBE"sv, "Java class or Mach-O program"},
    {0, "\xCF\xFA\xED\xFE"sv, "Mach-O program (macOS)"},
    {0, "SQLite format 3\0"sv, "SQLite database"},
    {0, "Salted__"sv, "File encrypted by openssl enc, with a salt"},
    {0, "openssh-key-v1\0"sv, "OpenSSH private key"},
};

bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool isDigit(char c)
{
    return c >= '0' && c <= '9';
}

bool isLetter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool isHexDigit(char c)
{
    return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool all(std::string_view text, bool (*test)(char))
{
    return std::all_of(text.begin(), text.end(), test);
}

bool isBase64Url(std::string_view text)
{
    return !text.empty() && text.size() % 4 != 1 && all(text, [](char c) { return isDigit(c) || isLetter(c) || c == '-' || c == '_'; });
}

bool isBase64(std::string_view text)
{
    if (text.empty() || text.size() % 4 != 0)
        return false;
    for (int i = 0; i < 2 && text.back() == '='; ++i)
        text.remove_suffix(1);
    return all(text, [](char c) { return isDigit(c) || isLetter(c) || c == '+' || c == '/'; });
}

// Từ thường như "password" cũng chỉ gồm các ký tự của Base64, nên cần thêm dấu hiệu.
bool looksEncoded(std::string_view text)
{
    const bool upper = std::any_of(text.begin(), text.end(), [](char c) { return c >= 'A' && c <= 'Z'; });
    const bool lower = std::any_of(text.begin(), text.end(), [](char c) { return c >= 'a' && c <= 'z'; });
    const bool other = std::any_of(text.begin(), text.end(), [](char c) { return !isLetter(c); });
    return text.size() >= 8 && upper && lower && (other || text.size() >= 32);
}

std::string hexGuess(std::size_t bytes)
{
    const char* hash = bytes == 16   ? "MD5"
                       : bytes == 20 ? "SHA-1"
                       : bytes == 28 ? "SHA-224"
                       : bytes == 32 ? "SHA-256"
                       : bytes == 48 ? "SHA-384"
                       : bytes == 64 ? "SHA-512"
                                     : nullptr;
    return "Hex of " + std::to_string(bytes) + " bytes" + (hash != nullptr ? std::string(", as long as a ") + hash + " hash" : "");
}

void guessText(std::string_view text, std::vector<std::string>& guesses)
{
    while (!text.empty() && isSpace(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back()))
        text.remove_suffix(1);
    if (text.empty())
        return;
    std::string start(text.substr(0, 16));
    std::transform(start.begin(), start.end(), start.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });

    constexpr std::string_view begin = "-----BEGIN ";
    if (text.starts_with(begin)) {
        const std::size_t end = text.find("-----", begin.size());
        if (end != std::string_view::npos && end < 80)
            guesses.push_back("PEM, " + std::string(text.substr(begin.size(), end - begin.size())));
    }
    if (start.starts_with("<?xml"))
        guesses.push_back("XML");
    if (start.starts_with("<!doctype html") || start.starts_with("<html"))
        guesses.push_back("HTML");
    if (text.size() >= 2 && ((text.front() == '{' && text.back() == '}') || (text.front() == '[' && text.back() == ']'))) {
        const char next = *std::find_if_not(text.begin() + 1, text.end(), isSpace);
        if (next == '"' || next == text.back() || (text.front() == '[' && (next == '{' || next == '[' || next == '-' || isDigit(next))))
            guesses.push_back("JSON");
    }

    std::string packed;  // dữ liệu mã hóa thành text hay được ngắt dòng
    std::copy_if(text.begin(), text.end(), std::back_inserter(packed), [](char c) { return !isSpace(c); });
    const std::size_t dot = packed.find('.');
    const std::size_t last = packed.rfind('.');
    if (packed.starts_with("eyJ") && dot < last && packed.find('.', dot + 1) == last && isBase64Url(std::string_view(packed).substr(0, dot))
        && isBase64Url(std::string_view(packed).substr(dot + 1, last - dot - 1))
        && (last + 1 == packed.size() || isBase64Url(std::string_view(packed).substr(last + 1))))
        guesses.push_back("JSON Web Token (JWT)");
    if (all(packed, isDigit))
        guesses.push_back("Decimal number");
    if (packed.size() % 2 == 0 && all(packed, isHexDigit))
        guesses.push_back(hexGuess(packed.size() / 2));
    else if (looksEncoded(packed) && isBase64(packed))
        guesses.push_back("Base64");
    else if (looksEncoded(packed) && isBase64Url(packed))
        guesses.push_back("Base64URL");
    if (packed.size() == text.size() && text.find('%') != std::string_view::npos) {
        bool valid = true;
        for (std::size_t i = text.find('%'); i != std::string_view::npos; i = text.find('%', i + 1))
            valid = valid && i + 2 < text.size() && isHexDigit(text[i + 1]) && isHexDigit(text[i + 2]);
        if (valid)
            guesses.push_back("URL-encoded text");
    }
}

std::vector<std::string> guessFormats(const Bytes& data)
{
    std::vector<std::string> guesses;
    const std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());
    for (const Signature& signature : signatures)
        if (text.size() >= signature.offset + signature.bytes.size() && text.substr(signature.offset, signature.bytes.size()) == signature.bytes)
            guesses.push_back(signature.name);
    if (text.starts_with("MZ") && text.size() >= 64)
        guesses.push_back("Windows program");
    // Zlib: 2 byte đầu chia hết cho 31.
    if (data.size() > 6 && data[0] == 0x78 && (data[0] * 256 + data[1]) % 31 == 0)
        guesses.push_back("Zlib data");
    // DER: độ dài ghi ở đầu phải đúng bằng phần còn lại.
    if (data.size() >= 2 && data[0] == 0x30) {
        std::size_t length = data[1];
        std::size_t header = 2;
        if (length > 0x80 && length <= 0x84 && data.size() >= 2 + (length - 0x80)) {
            header += length - 0x80;
            length = 0;
            for (std::size_t i = 2; i < header; ++i)
                length = length * 256 + data[i];
        }
        if (data.size() == header + length)
            guesses.push_back("DER, used for keys, certificates and signatures");
    }

    const bool plain = std::none_of(data.begin(), data.end(), [](std::uint8_t c) { return (c < 0x20 && !isSpace(static_cast<char>(c))) || c == 0x7F; });
    if (plain && isUtf8(data)) {
        guessText(text, guesses);
        guesses.push_back(std::all_of(data.begin(), data.end(), [](std::uint8_t c) { return c < 0x80; }) ? "ASCII text" : "UTF-8 text");
        return guesses;
    }
    if (text.starts_with("\xFF\xFE") || text.starts_with("\xFE\xFF"))
        guesses.push_back("UTF-16 text");
    if (!guesses.empty() || data.size() < 256)
        return guesses;
    // Dữ liệu ngẫu nhiên có entropy thấp hơn 8 một chút, càng ngắn càng thấp.
    std::vector<std::size_t> counts(256);
    for (const std::uint8_t byte : data)
        ++counts[byte];
    const double expected = 8 - 255 / (2 * static_cast<double>(data.size()) * std::log(2.0));
    if (entropyOf(counts, data.size()) > expected - 0.25)
        guesses.push_back(data.size() % 16 == 0 ? "Encrypted or random data, fits 16-byte blocks" : "Encrypted, compressed or random data");
    return guesses;
}

}  // namespace

DetectNode::DetectNode()
    : Node("Detect Format", BodyKind::Preview, {{"data", ValueType::Bytes, InputKind::Hex}},
           {{"format", ValueType::Text}, {"all guesses", ValueType::Text}})
{
}

std::string DetectNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    if (data.empty()) {
        setStatus(connected[0] ? "No data" : "Enter data");
        return {};
    }
    const std::vector<std::string> guesses = guessFormats(data);
    out[0] = toBytes(guesses.empty() ? "Unknown" : guesses[0]);
    std::string list;
    for (const std::string& guess : guesses)
        list += guess + "\n";
    out[1] = toBytes(list);
    if (guesses.size() > 1)
        setStatus("Could also be: " + guesses[1]);
    return {};
}
