#include "common.h"

#include <cmath>
#include <numeric>
#include <random>

#include "core/crib.h"
#include "core/der.h"
#include "core/find_data.h"
#include "core/align.h"
#include "core/statistics.h"
#include "editor/hex_edit.h"
#include "project/group.h"

namespace {

void testDetect()
{
    Graph graph;
    const NodeId id = add<DetectNode>(graph);
    Node& node = *graph.find(id);
    const auto bytes = [&](const Bytes& data) {
        node.setLocal(0, data);
        evaluate(graph);
        return toString(node.outputValue(0));
    };
    const auto text = [&](const std::string& data) { return bytes(toBytes(data)); };
    CHECK(text("\x89PNG\r\n\x1A\n....") == "PNG image" && text(std::string("SQLite format 3\0", 16)) == "SQLite database");
    CHECK(text("RIFF....WEBPVP8 ") == "WebP image" && text("BM") == "BMP image" && text(std::string("\x78\x9C\x03\0\0\0\0\x01", 8)) == "Zlib data");
    CHECK(text("-----BEGIN PUBLIC KEY-----\nMCow\n-----END PUBLIC KEY-----\n") == "PEM, PUBLIC KEY");
    CHECK(text("eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxIn0.c2lnbmF0dXJl") == "JSON Web Token (JWT)");
    CHECK(text(" {\"a\": 1} ") == "JSON" && text("[1, 2]") == "JSON" && text("[]") == "JSON" && text("[note]") == "ASCII text" && text("{") == "ASCII text");
    CHECK(text("<?xml version='1.0'?><a/>") == "XML" && text("<!DOCTYPE html><p>") == "HTML");
    CHECK(text(std::string(64, 'a')) == "Hex of 32 bytes, as long as a SHA-256 hash" && text("DE AD\nBE EF") == "Hex of 4 bytes");
    CHECK(text("1234") == "Decimal number" && toString(node.outputValue(1)) == "Decimal number\nHex of 2 bytes\nASCII text\n");
    CHECK(text("SGVsbG8gd29ybGQh") == "Base64" && text("SGVsbG8gd29ybGQ=") == "Base64" && text("SGVs_G8gd29ybGQ") == "Base64URL");
    CHECK(text("password") == "ASCII text" && text("hello world") == "ASCII text" && text("ti\u1EBFng") == "UTF-8 text");
    CHECK(text("a%20b%2F") == "URL-encoded text" && text("100%") == "ASCII text" && text("%2") == "ASCII text" && text("5%zz") == "ASCII text");
    CHECK(text("\xFF\xFEh") == "UTF-16 text" && bytes({0x30, 0x03, 0x02, 0x01, 0x05}).starts_with("DER") && bytes({0x30, 0x04, 0x02, 0x01, 0x05}) == "Unknown");
    CHECK(bytes({0x30}) != "" && bytes({0x30, 0x84}) == "Unknown" && bytes({0x30, 0x81, 0x00}).starts_with("DER"));
    CHECK(text(" ") == "ASCII text" && text("") == "" && bytes({0}) == "Unknown");

    std::mt19937 random(3);
    Bytes noise(4096);
    std::generate(noise.begin(), noise.end(), [&] { return static_cast<std::uint8_t>(random()); });
    noise[0] = 1;
    CHECK(bytes(noise) == "Encrypted or random data, fits 16-byte blocks");
    noise.pop_back();
    CHECK(bytes(noise) == "Encrypted, compressed or random data" && bytes(Bytes(4096, 1)) == "Unknown");
    // Dữ liệu bất kỳ không làm hỏng gì.
    for (int i = 0; i < 20'000; ++i) {
        Bytes any(random() % 24);
        const bool readable = i % 2 == 0;
        std::generate(any.begin(), any.end(), [&] { return static_cast<std::uint8_t>(readable ? "%[]{}<>=.-eyJ0 \n\"a"[random() % 19] : random()); });
        bytes(any);
        CHECK(node.error().empty());
    }
}

void testRandomness()
{
    Graph graph;
    const NodeId id = add<RandomnessNode>(graph);
    Node& node = *graph.find(id);
    const auto run = [&](const Bytes& data) {
        node.setLocal(0, data);
        evaluate(graph);
        return node.error().empty() ? boolText(node.outputValue(0)) : "error";
    };
    const auto chances = [&] {
        std::vector<double> found;
        const std::string report = toString(node.outputValue(1));
        for (std::size_t at = report.find("p = "); at != std::string::npos; at = report.find("p = ", at + 1))
            found.push_back(std::stod(report.substr(at + 4)));
        return found;
    };
    // Giá trị tính riêng bằng Python với công thức đầy đủ, đã đối chiếu với ví dụ trong NIST SP 800-22.
    const std::vector<std::tuple<std::size_t, std::uint32_t, std::vector<double>>> known = {
        {128, 1, {0.3816, 0.7364, 0.2650}},
        {1000, 2, {0.2105, 0.5728, 0.2646}},
        {5000, 3, {0.7642, 0.3737, 0.6754, 0.7352, 0.5280}},
        {100'000, 4, {0.4378, 0.0526, 0.7966, 0.4357, 0.6970}}};
    for (const auto& [size, seed, expected] : known) {
        Bytes data(size);
        std::uint32_t x = seed;
        for (std::uint8_t& byte : data) {
            x = x * 1103515245U + 12345U;
            byte = static_cast<std::uint8_t>(x >> 16);
        }
        CHECK(run(data) == "true");
        const std::vector<double> found = chances();
        CHECK(found.size() == expected.size());
        for (std::size_t i = 0; i < std::min(found.size(), expected.size()); ++i)
            CHECK(std::abs(found[i] - expected[i]) < 0.003);
    }
    CHECK(run(Bytes(127)) == "error" && run(Bytes(5000)) == "false" && run(Bytes(5000, 0x55)) == "false" && run({}) == "" && node.error().empty());
    // Tăng đều: bit cân bằng nhưng byte cạnh nhau liên quan tới nhau.
    Bytes ramp(25'600);
    for (std::size_t i = 0; i < ramp.size(); ++i)
        ramp[i] = static_cast<std::uint8_t>(i);
    CHECK(run(ramp) == "false");
    std::string text;
    while (text.size() < 3000)
        text += "The quick brown fox. ";
    CHECK(run(toBytes(text)) == "false");
}

void testStatistics()
{
    CHECK(study({}).entropy.empty() && study({}).same.empty());
    const Statistics one = study({7});
    CHECK(one.entropy == std::vector<float>{0.0f} && one.window == 1 && one.same.empty() && one.counts[7] == 1);

    // Nửa đầu toàn số 0, nửa sau đủ mọi byte.
    Bytes data(100'000);
    for (std::size_t i = 50'000; i < data.size(); ++i)
        data[i] = static_cast<std::uint8_t>(i);
    const Statistics halves = study(data);
    CHECK(halves.entropy.size() > 500 && halves.entropy.size() <= 512 && halves.window == 256);
    CHECK(halves.entropy.front() == 0.0f && std::abs(halves.entropy.back() - 8.0f) < 0.001f);
    CHECK((halves.entropy.size() - 1) * halves.step + halves.window <= data.size());

    // Khóa XOR dài 7 làm text giống nhau nhất ở các bội của 7.
    Bytes text;
    const std::string words = "the quick brown fox jumps over the lazy dog and runs away from it ";
    std::mt19937 random(5);
    while (text.size() < 20'000) {
        const std::size_t at = random() % 50;
        text.insert(text.end(), words.begin() + static_cast<long>(at), words.begin() + static_cast<long>(at + 1 + random() % 15));
    }
    for (std::size_t i = 0; i < text.size(); ++i)
        text[i] ^= static_cast<std::uint8_t>("\x11\x5A\xC3\x07\x99\xE2\x38"[i % 7]);
    const std::vector<float> same = study(text).same;
    CHECK(same.size() == 256);
    for (std::size_t lag = 21; lag < 100; ++lag)
        CHECK(lag % 7 != 0 || (same[lag - 1] > same[lag] * 1.5f && same[lag - 1] > same[lag - 2] * 1.5f));
    CHECK(study(Bytes(10, 'x')).same == std::vector<float>(5, 1.0f));
}

void testBlockMap()
{
    CHECK(mapBlocks({}, 16).groups.empty() && mapBlocks(Bytes(15), 16).groups.empty());
    // a b a c b a + khối lẻ: a ba lần, b hai lần, c một lần.
    const BlockMap map = mapBlocks(toBytes("aabbaaccbbaaa"), 2);
    CHECK((map.groups == std::vector<std::uint32_t>{1, 2, 1, 0, 2, 1}) && map.repeated.size() == 2 && !map.cut);
    CHECK(map.repeated[0].first == 0 && map.repeated[0].count == 3 && map.repeated[1].first == 1 && map.repeated[1].count == 2);
    CHECK((mapBlocks(toBytes("bbaa"), 1).groups == std::vector<std::uint32_t>{1, 1, 2, 2}));
    const BlockMap large = mapBlocks(Bytes(1'000'005), 1);
    CHECK(large.cut && large.groups.size() == 1'000'000 && large.repeated[0].count == 1'000'000);
}

void testColumns()
{
    CHECK(studyColumns({}, 4).empty() && studyColumns(toBytes("abc"), 4).size() == 3);
    // Bản ghi 3 byte: cột đầu đứng yên, cột hai có hai giá trị đều nhau, bản ghi cuối thiếu cột ba.
    const std::vector<ColumnStats> columns = studyColumns(toBytes("A1xA2yA1zA2"), 3);
    CHECK(columns.size() == 3 && columns[0].rows == 4 && columns[2].rows == 3);
    CHECK(columns[0].distinct == 1 && columns[0].common == 'A' && columns[0].count == 4 && columns[0].entropy == 0);
    CHECK(columns[1].distinct == 2 && columns[1].common == '1' && columns[1].count == 2 && columns[1].entropy == 1);
    CHECK(columns[2].distinct == 3 && columns[2].count == 1);
    CHECK(studyColumns(Bytes(maxColumnBytes + 100), 1)[0].rows == maxColumnBytes);
}

void testDifferentBits()
{
    CHECK(differentBits({0x00, 0xFF}, {0x01, 0x0F}) == "5 of 16 bits differ (31.2%)" && differentBits({7}, {7}) == "0 of 8 bits differ (0.0%)");
    CHECK(bitsDiffer({0xff, 0x00}, {0x0f, 0x00}, 100) == 0.25 && bitsDiffer({0xff, 0x00}, {0x0f, 0x00}, 1) == 0.5 && bitsDiffer({1}, {1}, 9) == 0);
    CHECK(byteShares({1, 1, 2, 0xff})[1] == 0.5 && byteShares({1, 1, 2, 0xff})[0xff] == 0.25 && byteShares({})[0] == 0);
    CHECK(overlap(byteShares({1, 2}), byteShares({2, 1, 1, 2})) == 1 && overlap(byteShares({1, 2}), byteShares({2, 3})) == 0.5);
    CHECK(overlap(byteShares({1}), byteShares({2})) == 0 && overlap(byteShares({}), byteShares({2})) == 0);
}

void testTextRows()
{
    const auto shown = [](const std::string& text, std::size_t columns) {
        const Bytes data = toBytes(text);
        std::string all;
        for (const TextRow& row : textRows(data, columns))
            all += std::to_string(row.line) + ":" + rowText(data, row) + "|";
        return all;
    };
    CHECK(shown("", 10).empty() && shown("a\nb", 10) == "1:a|2:b|" && shown("a\n", 10) == "1:a|" && shown("\n\n", 10) == "1:|2:|");
    CHECK(shown("abcdef\r\ngh", 3) == "1:abc|0:def|0:|2:gh|" && shown("abc\n", 3) == "1:abc|");
    CHECK(shown("\tab", 5) == "1:    a|0:b|" && shown("\t\t", 2) == "1:    |0:    |");
    // Ký tự nhiều byte không bị cắt đôi, byte lẻ thành dấu thay thế.
    CHECK(shown("\xC3\xA9\xC3\xA9\xC3\xA9", 2) == "1:\xC3\xA9\xC3\xA9|0:\xC3\xA9|" && shown("a\xFF\x01", 9) == "1:a\xEF\xBF\xBD\xEF\xBF\xBD|");
    const std::vector<TextRow> large = textRows(Bytes(maxTextBytes + 9, 'x'), 1000);
    CHECK(large.back().begin + large.back().size == maxTextBytes);
}

void testInspect()
{
    const auto copied = [](const std::string& text, CopyFormat format) { return copyText(toBytes(text), format); };
    CHECK(copied("", CopyFormat::Base64).empty() && copied("f", CopyFormat::Base64) == "Zg==" && copied("fo", CopyFormat::Base64) == "Zm8=");
    CHECK(copied("foo", CopyFormat::Base64) == "Zm9v" && copied("foobar", CopyFormat::Base64) == "Zm9vYmFy" && copyText({0xFB, 0xFF}, CopyFormat::Base64) == "+/8=");
    CHECK(copied("ab", CopyFormat::Hex) == "6162" && copied("ab", CopyFormat::SpacedHex) == "61 62" && copied("ab", CopyFormat::Text) == "ab");
    CHECK(copied("ab", CopyFormat::Python) == "bytes.fromhex(\"6162\")");
    CHECK(copied("ab", CopyFormat::CArray) == "unsigned char data[2] = {\n    0x61, 0x62,\n};\n");
    CHECK(copied(std::string(13, 'a'), CopyFormat::CArray).find("0x61,\n    0x61,\n}") != std::string::npos);
    CHECK(parseHex("de ad BE,ef") == Bytes({0xDE, 0xAD, 0xBE, 0xEF}) && parseHex("0x01 0x02") == Bytes({1, 2}) && parseHex("00") == Bytes({0}));
    CHECK(!parseHex("") && !parseHex("abc") && !parseHex("xy") && !parseHex("0x"));
    CHECK(parseOffset(" 100 ") == 100U && parseOffset("0x64") == 100U && !parseOffset("") && !parseOffset("0x") && !parseOffset("12z") && !parseOffset("-1"));
    CHECK((findAll(toBytes("aaaa"), toBytes("aa"), 10) == std::vector<std::size_t>{0, 1, 2}) && findAll(toBytes("aaaa"), toBytes("aa"), 2).size() == 2);
    CHECK(findAll(toBytes("abc"), {}, 10).empty() && findAll({}, toBytes("a"), 10).empty() && findAll(toBytes("ab"), toBytes("abc"), 10).empty());
    const auto value = [](const Bytes& bytes, const std::string& name) {
        for (const auto& [key, text] : describe(bytes))
            if (key == name)
                return text;
        return std::string("none");
    };
    CHECK(value({0xFE}, "uint8") == "254" && value({0xFE}, "int8") == "-2" && value({0xFE}, "binary") == "11111110" && value({0xFE}, "text") == "none");
    CHECK(value({0x34, 0x12}, "uint16 LE") == "4660" && value({0x34, 0x12}, "uint16 BE") == "13330" && value({0x34, 0x12}, "int16 LE") == "none");
    CHECK(value({0, 0, 0x80, 0x3F}, "float LE") == "1" && value({0xC0, 0x49, 0x0F, 0xDB}, "float BE") == "-3.14159274");
    CHECK(value(Bytes(8, 0xFF), "uint64 LE") == "18446744073709551615" && value(Bytes(8, 0xFF), "int64 BE") == "-1");
    CHECK(value({0x3F, 0xF8, 0, 0, 0, 0, 0, 0}, "double BE") == "1.5" && value(toBytes("abc"), "text") == "abc" && value(toBytes("abc"), "uint16 LE") == "none");
    using Ranges = std::vector<std::pair<std::size_t, std::size_t>>;
    const Differences some = differences(toBytes("abcdefgh"), toBytes("aXYdefgZ!!"), 10);
    CHECK((some.ranges == Ranges{{1, 3}, {7, 10}}) && some.bytes == 5);
    CHECK(differences(toBytes("abc"), toBytes("abc"), 10).ranges.empty() && differences({}, {}, 10).bytes == 0);
    CHECK((differences({}, toBytes("ab"), 10).ranges == Ranges{{0, 2}}) && (differences(toBytes("abcd"), toBytes("ab"), 10).ranges == Ranges{{2, 4}}));
    const Differences cut = differences(toBytes("a.a.a."), toBytes("b.b.b."), 2);
    CHECK((cut.ranges == Ranges{{0, 1}, {2, 3}}) && cut.bytes == 3);
    CHECK(hexText({1, 0xAB}, " ") == "01 ab" && hexText({}).empty() && describe({}).empty());
}

void testFindAndStrings()
{
    Graph graph;
    const NodeId id = add<FindNode>(graph);
    Node& find = *graph.find(id);
    const auto run = [&](const std::string& data, int kind, const Bytes& pattern) {
        find.setLocal(0, toBytes(data));
        find.setChoice(0, kind);
        find.setLocal(1, pattern);
        evaluate(graph);
        return find.error().empty() ? boolText(find.outputValue(0)) + " " + toString(find.outputValue(1)) + " " + toString(find.outputValue(2)) + " " + toString(find.outputValue(3))
                                    : "error";
    };
    CHECK(run("abcabcab", 0, toBytes("abc")) == "true 2 0 0\n3\n" && run("aaaa", 1, toBytes("aa")) == "true 3 0 0\n1\n2\n");
    CHECK(run("abc", 0, toBytes("x")) == "false 0  " && find.outputState(2) == OutputState::Inactive && find.outputState(0) == OutputState::Ready);
    CHECK(run("abc", 0, toBytes("abcd")) == "false 0  " && run("", 0, toBytes("a")) == "false 0  ");
    CHECK(run("abc", 0, {}) == "   " && find.outputState(0) == OutputState::Waiting && find.error().empty());
    CHECK(run("a1c a2c abd", 2, toBytes("61 ?? 63")) == "true 2 0 0\n4\n" && run("abc", 2, toBytes("????")) == "true 2 0 0\n1\n");
    CHECK(run("abc", 2, toBytes("6")) == "error" && run("abc", 2, toBytes("6?")) == "error" && run("abc", 2, toBytes("0x61")) == "error");
    CHECK(run(std::string(20000, 'a'), 1, toBytes("a")).starts_with("true 20000 0 ") && find.status().find("first 10000 are listed") != std::string::npos);

    const NodeId reader = add<StringsNode>(graph);
    Node& strings = *graph.find(reader);
    const auto read = [&](const Bytes& data, int kind, const char* least, bool positions) {
        strings.setLocal(0, data);
        strings.setLocal(1, toBytes(least));
        strings.setChoice(0, kind);
        strings.setToggle(0, positions);
        evaluate(graph);
        return strings.error().empty() ? toString(strings.outputValue(0)) + toString(strings.outputValue(1)) : "error";
    };
    const Bytes mixed = toBytes(std::string("\x01hello\0\xFF" "ab\0world!", 17));
    CHECK(read(mixed, 0, "4", true) == "1: hello\n11: world!\n2" && read(mixed, 0, "2", false) == "hello\nab\nworld!\n3");
    CHECK(read(toBytes("ti\u1EBFng\x01"), 0, "2", false) == "ti\nng\n2" && read(toBytes("ti\u1EBFng\x01"), 1, "5", false) == "ti\u1EBFng\n1");
    CHECK(read({1, 'h', 0, 'i', 0, '!', 0, 9, 9}, 2, "3", true) == "1: hi!\n1" && read({0xC3}, 1, "1", true) == "0");
    CHECK(read({}, 0, "4", true) == "0" || strings.status() == "Enter data");
    CHECK(read(mixed, 0, "0", true) == "error" && read(mixed, 0, "x", true) == "error");
}

void testAnalyze()
{
    Graph graph;
    const NodeId id = add<AnalyzeNode>(graph);
    Node& node = *graph.find(id);
    const auto analyze = [&](const Bytes& data) {
        node.setLocal(0, data);
        evaluate(graph);
        CHECK(node.error().empty());
        return toString(node.outputValue(0)) + " " + toString(node.outputValue(1));
    };
    CHECK(analyze({}) == " " && !node.status().empty());
    CHECK(analyze(Bytes(5, 'a')) == "0.0000 0" && node.byteCounts()['a'] == 5 && node.byteCounts()['b'] == 0);
    CHECK(analyze({0, 1, 2, 3}) == "2.0000 0" && node.status().starts_with("Entropy 2.00 of 2.00"));
    CHECK(analyze({0, 0, 0, 1}) == "0.8113 0");
    Bytes all(256);
    std::iota(all.begin(), all.end(), std::uint8_t{0});
    CHECK(analyze(all) == "8.0000 0" && node.byteCounts()[255] == 1);

    // 5 khối 16 byte: A B A A B, thêm phần lẻ không tính.
    Bytes blocks;
    for (const std::uint8_t kind : {1, 2, 1, 1, 2})
        blocks.insert(blocks.end(), 16, kind);
    blocks.resize(blocks.size() + 7, 1);
    CHECK(analyze(blocks).ends_with(" 3") && node.status().ends_with("3 of 5 blocks repeat"));
    node.setChoice(0, 0);
    evaluate(graph);
    CHECK(toString(node.outputValue(1)) == "8");  // 10 khối 8 byte, 2 loại
    node.setChoice(0, 2);
    evaluate(graph);
    CHECK(toString(node.outputValue(1)) == "0");  // AB AA
}

void testCribDrag()
{
    Bench bench;
    Node& node = *bench.graph.find(bench.add("Crib Drag"));
    const auto drag = [&](const Bytes& data, const std::string& guess) {
        node.setLocal(0, data);
        node.setLocal(1, toBytes(guess));
        finishJobs(bench.graph);
        return toString(node.outputValue(1));
    };
    const std::string first = "Meet me at the old bridge before noon, and bring the map.";
    const std::string second = "The password for tonight is swordfish, tell nobody else!!";
    CHECK(first.size() == second.size());
    Bytes both = toBytes(first);
    for (std::size_t i = 0; i < both.size(); ++i)
        both[i] ^= static_cast<std::uint8_t>(second[i]);

    CHECK(drag({}, "x").empty() && node.error().empty());
    CHECK(drag(both, "").empty() && node.status() == "Enter a guess");
    // Đoán đúng một đoạn của bản này thì ra đoạn cùng chỗ của bản kia, từ cả hai phía.
    CHECK(drag(both, " password ") == first.substr(3, 10));
    CHECK(toString(node.outputValue(2)) == "3");
    CHECK(drag(both, first.substr(14, 12)) == second.substr(14, 12) && toString(node.outputValue(2)) == "14");
    drag(both, " the ");
    CHECK(toString(node.outputValue(0)).find("10: " + second.substr(10, 5) + "\n") != std::string::npos);
    CHECK(toString(node.outputValue(0)).find("48: " + second.substr(48, 5) + "\n") != std::string::npos);
    CHECK(drag(both, first + "!").empty() && node.error() == "The guess is longer than the data");
    CHECK(drag(Bytes(20, 0xFF), "abc").empty() && node.error().empty());
    CHECK(node.outputState(2) == OutputState::Inactive);
    // Dữ liệu dài: chỉ liệt kê 200 chỗ tốt nhất, đếm đủ.
    drag(Bytes(1000, 0), "abc");
    const Bytes list = node.outputValue(0);
    CHECK(std::count(list.begin(), list.end(), '\n') == 200 && toString(list).starts_with("0: abc\n1: abc\n"));
    CHECK(node.status() == "998 of 998 positions give text\nOnly the best 200 are listed");

    // Những byte đã đoán: ghi vào text nào thì text kia cũng ra, lưu và đọc lại được.
    drag(both, " the ");
    CHECK(node.outputState(3) == OutputState::Waiting && node.outputState(4) == OutputState::Waiting);
    CribNotes notes;
    for (std::size_t i = 0; i < 8; ++i)
        setCribByte(both, notes, 4 + i, true, static_cast<std::uint8_t>(second[4 + i]));
    setCribByte(both, notes, 0, false, static_cast<std::uint8_t>(first[0]));
    CHECK(cribByte(both, notes, 5, false) == static_cast<std::uint8_t>(first[5]) && !cribByte(both, notes, 1, true) && !cribByte(both, notes, 99, true));
    CHECK(readCribNotes(writeCribNotes(notes)) == notes);
    node.setStored(writeCribNotes(notes));
    finishJobs(bench.graph);
    CHECK(toString(node.outputValue(3)).starts_with("M___" + first.substr(4, 8) + "__") && node.outputValue(3).size() == both.size());
    CHECK(toString(node.outputValue(4)).starts_with("T___" + second.substr(4, 8) + "__"));
    setCribByte(both, notes, 11, false, std::nullopt);
    CHECK(readCribNotes(writeCribNotes(notes)).size() == 11 && writeCribNotes(CribNotes(5)).empty());
    // Dữ liệu ngắn lại, hoặc không còn từ đoán: phần đã đoán vẫn hiện.
    drag(Bytes(both.begin(), both.begin() + 6), "");
    CHECK(node.error().empty() && toString(node.outputValue(3)) == "M___" + first.substr(4, 2));
}

void testXorCrack()
{
    Bench bench;
    const NodeId id = bench.add("XOR Crack");
    const NodeId view = bench.add("Text");
    CHECK(bench.graph.connect(id, 0, view, 0));
    Node& node = *bench.graph.find(id);
    const auto crack = [&](const Bytes& data) {
        node.setLocal(0, data);
        finishJobs(bench.graph);
        return toString(node.outputValue(1));
    };
    const auto encrypt = [](const std::string& text, const std::string& key) {
        Bytes data = toBytes(text);
        for (std::size_t i = 0; i < data.size(); ++i)
            data[i] ^= static_cast<std::uint8_t>(key[i % key.size()]);
        return data;
    };
    const std::string poem = "Burning 'em, if you ain't quick and nimble\nI go crazy when I hear a cymbal";
    CHECK(crack({}).empty() && node.error().empty());
    CHECK(crack(encrypt(poem, "ICE")) == "ICE" && toString(node.outputValue(0)) == poem);
    CHECK(node.status() == "Key of 3 bytes, 100% readable");
    CHECK(bench.graph.find(view)->outputValue(0) == toBytes(poem));
    CHECK(toString(node.outputValue(2)).starts_with("1. 494345  \"ICE\"\n   100% readable: Burning"));
    CHECK(crack(unhex("1b37373331363f78151b7f2b783431333d78397828372d363c78373e783a393b3736")) == "X");

    const std::string text = "Mật mã học là ngành nghiên cứu các phương pháp giữ kín thông tin. Người gửi dùng khóa để biến "
                             "bản rõ thành bản mã, và người nhận dùng khóa để làm ngược lại. Ai không có khóa thì không đọc được.";
    CHECK(crack(encrypt(text, "secret!")) == "secret!" && toString(node.outputValue(0)) == text);
    // Khóa lặp lại chính nó thì rút gọn.
    CHECK(crack(encrypt(text, "abab")) == "ab");

    // Chọn ứng viên khác: đổi khóa mà không dò lại.
    const std::string first = toString(node.outputValue(2));
    node.setChoice(1, 1);
    evaluate(bench.graph);
    CHECK(!node.busy() && node.outputValue(1) != toBytes("ab") && toString(node.outputValue(2)) == first);
    node.setChoice(1, 0);

    // Khóa một byte: luôn có đủ 5 ứng viên.
    node.setChoice(0, 1);
    CHECK(crack(encrypt("attack at dawn", "\x5A")) == "\x5A" && toString(node.outputValue(2)).find("\n5. ") != std::string::npos);
    CHECK(crack({0xFF}).size() == 1 && node.error().empty());

    node.setChoice(0, 0);
    CHECK(crack({1}).size() == 1 && node.error().empty());
    node.setChoice(1, 4);
    evaluate(bench.graph);
    CHECK(node.error() == "Only 1 candidate found");
    node.setChoice(1, 0);
    for (const char* bad : {"0", "257", "", "x"}) {
        node.setLocal(1, toBytes(bad));
        evaluate(bench.graph);
        CHECK(node.error() == "max key length must be 1 to 256");
    }
    node.setLocal(1, toBytes("256"));

    // Đổi dữ liệu khi đang dò: kết quả cuối là của dữ liệu mới. Dữ liệu ngẫu nhiên thì nhắc là không giống text.
    std::mt19937 random(7);
    Bytes noise(20000);
    for (std::uint8_t& byte : noise)
        byte = static_cast<std::uint8_t>(random());
    node.setLocal(0, noise);
    evaluate(bench.graph);
    CHECK(node.busy() && node.outputValue(0).empty() && bench.graph.find(view)->waiting());
    CHECK(crack(encrypt(poem, "ICE")) == "ICE");
    crack(noise);
    CHECK(node.error().empty() && node.status().find("does not look like text") != std::string::npos);
}

void testDer()
{
    // openssl genpkey -algorithm ed25519
    const Bytes key = *parseHex("302e020100300506032b657004220420e174e9fb7f9a05a03836c16742dfe0ebbeaaf331d0931f61bdd785592032a720");
    const DerTree tree = readDer(key);
    CHECK(tree.error.empty() && tree.items.size() == 6);
    CHECK(tree.items[0].type == "SEQUENCE" && tree.items[0].size == 46 && tree.items[0].value.empty());
    CHECK(tree.items[1].type == "INTEGER" && tree.items[1].value == "0" && tree.items[1].depth == 1);
    CHECK(tree.items[3].type == "OBJECT ID" && tree.items[3].value == "1.3.101.112  Ed25519" && tree.items[3].depth == 2);
    CHECK(tree.items[4].type == "OCTET STRING" && tree.items[4].value.empty());  // chứa một OCTET STRING nữa
    CHECK(tree.items[5].begin == 14 && tree.items[5].header == 2 && tree.items[5].size == 32 && tree.items[5].depth == 2);
    CHECK(decodePem(toBytes("-----BEGIN PRIVATE KEY-----\nMC4CAQAwBQYDK2VwBCIEIOF06ft/mgWgODbBZ0Lf4Ou+qvMx0JMfYb3XhVkgMqcg\n-----END PRIVATE KEY-----")) == key);
    CHECK(!decodePem(toBytes("hello")) && !decodePem(toBytes("-----BEGIN X-----\n??\n-----END X-----")));

    const DerTree cut = readDer(Bytes(key.begin(), key.end() - 5));
    CHECK(cut.items.size() == 5 && cut.items[4].size == 29 && cut.error.find("5 bytes too early") != std::string::npos);
    CHECK(readDer({}).items.empty() && readDer(toBytes("hello world")).error.find("offset 0") != std::string::npos);
    const Bytes values = {0x02, 0x01, 0xFF, 0x02, 0x02, 0x01, 0x00, 0x01, 0x01, 0xFF, 0x0C, 0x02, 'h', 'i', 0x80, 0x01, 0xAB};
    const DerTree flat = readDer(values);
    CHECK(flat.items.size() == 5 && flat.items[0].value == "-1" && flat.items[1].value == "256" && flat.items[2].value == "true");
    CHECK(flat.items[3].value == "hi" && flat.items[4].type == "[0]" && flat.items[4].value == "ab");
    // Điểm trên đường cong tình cờ giống một OCTET STRING thì vẫn là các byte thường.
    Bytes point = {0x03, 0x42, 0x00, 0x04, 0x3F};
    point.resize(68, 0x55);
    CHECK(readDer(point).items.size() == 1 && readDer(point).error.empty());
    Bytes deep;
    for (int i = 0; i < 100'000; ++i)
        deep.insert(deep.end(), {0x30, 0x80});
    CHECK(!readDer(deep).error.empty());
}

void testLineUp()
{
    const auto lined = [](const char* a, const char* b) { return *lineUp(toBytes(a), toBytes(b), 100); };
    Alignment one = lined("the quick fox", "the very quick fox");
    CHECK(one.length == 18 && one.different.bytes == 5 && one.different.ranges.size() == 1);
    CHECK(one.source(17, false) == 12u && one.source(17, true) == 17u);  // chữ x cuối vẫn cạnh nhau
    const std::size_t hole = one.different.ranges[0].first;
    CHECK(!one.source(hole, false) && one.source(hole, true) == hole && one.sourceFrom(hole, false) == hole);
    CHECK(!one.source(18, false) && one.sourceFrom(18, true) == 18);
    one = lined("abcdef", "abXdef");  // thay một byte thì không cần chỗ trống
    CHECK(one.length == 6 && one.different.ranges == (std::vector<std::pair<std::size_t, std::size_t>>{{2, 3}}));
    CHECK(lined("same", "same").different.bytes == 0 && lined("", "ab").length == 2 && lined("ab", "").different.bytes == 2);

    const Alignment plain = byPosition(toBytes("abcd"), toBytes("abX"), 100);
    CHECK(plain.length == 4 && plain.different.bytes == 2 && plain.source(3, false) == 3u && !plain.source(3, true));

    // Chèn và xóa ngẫu nhiên: mọi byte của hai bên đều có mặt đúng thứ tự, và số chỗ khác đếm đúng.
    std::mt19937 random(7);
    for (int round = 0; round < 3000; ++round) {
        const unsigned letters = round % 2 == 0 ? 3 : 256;
        Bytes a(random() % 50);
        for (std::uint8_t& byte : a)
            byte = static_cast<std::uint8_t>(random() % letters);
        Bytes b = a;
        for (unsigned i = random() % 6; i > 0; --i) {
            const auto at = b.begin() + static_cast<std::ptrdiff_t>(random() % (b.size() + 1));
            if (random() % 2 == 0 || at == b.end())
                b.insert(at, static_cast<std::uint8_t>(random() % letters));
            else
                b.erase(at);
        }
        const Alignment result = *lineUp(a, b, 1000);
        Bytes fromA;
        Bytes fromB;
        std::size_t different = 0;
        for (std::size_t i = 0; i < result.length; ++i) {
            const auto x = result.source(i, false);
            const auto y = result.source(i, true);
            if (x)
                fromA.push_back(a[*x]);
            if (y)
                fromB.push_back(b[*y]);
            different += !x || !y || a[*x] != b[*y] ? 1 : 0;
        }
        CHECK(fromA == a && fromB == b && different == result.different.bytes);
    }
    // Quá khác nhau thì bỏ cuộc thay vì tính mãi.
    Bytes noise[2] = {Bytes(200000), Bytes(200000)};
    for (Bytes& data : noise)
        for (std::uint8_t& byte : data)
            byte = static_cast<std::uint8_t>(random());
    CHECK(!lineUp(noise[0], noise[1], 100));
}

void testFindNext()
{
    // So với cách tìm thô trên dữ liệu có nhiều đoạn giống nhau.
    std::mt19937 rng(7);
    for (int round = 0; round < 3000; ++round) {
        Bytes data(rng() % 60);
        Bytes pattern(rng() % 6);
        for (std::uint8_t& byte : data)
            byte = static_cast<std::uint8_t>(rng() % 2);
        for (std::uint8_t& byte : pattern)
            byte = static_cast<std::uint8_t>(rng() % 2);
        std::vector<std::size_t> expected;
        for (std::size_t i = 0; !pattern.empty() && i + pattern.size() <= data.size(); ++i)
            if (std::equal(pattern.begin(), pattern.end(), data.begin() + static_cast<std::ptrdiff_t>(i)))
                expected.push_back(i);
        CHECK(findAll(data, pattern, 1000) == expected);
        const std::size_t few = std::min<std::size_t>(expected.size(), 3);
        CHECK(findAll(data, pattern, 3).size() == few);
    }
    CHECK(!findNext({1, 2, 3}, {3}, 3) && !findNext({1}, {1}, 100) && findNext({1, 2, 3}, {3}, 1) == 2u);

    // Mẫu dài gồm một byte khác rồi toàn byte 0, trong dữ liệu toàn byte 0: trước đây mất hàng chục giây.
    Bytes pattern(2000, 0);
    pattern[0] = 1;
    CHECK(findAll(Bytes(std::size_t{20} << 20, 0), pattern, 10).empty());
}

void testFindData()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId text = bench.add("Text");
    const NodeId hash = bench.add("Hash");
    const NodeId aes = bench.add("AES Encrypt");
    graph.find(text)->setLocal(0, toBytes("beef and beef"));
    graph.find(aes)->setLocal(1, {0xBE, 0xEF});
    CHECK(graph.connect(text, 0, hash, 0));
    evaluate(graph);
    const std::vector<DataMatch> found = findData(graph, "beef");
    CHECK(found.size() == 2);
    CHECK(found[0].node == text && !found[0].input && found[0].asText && (found[0].at == std::vector<std::size_t>{0, 9}) && found[0].size == 4);
    CHECK(found[1].node == aes && found[1].input && found[1].port == 1 && !found[1].asText && found[1].size == 2);
    CHECK(findData(graph, "").empty() && findData(graph, "nothing here").empty());

    // Node trong nhóm thì tìm thấy, node chuyển tiếp của nhóm thì không kể lại.
    makeGroup(graph, bench.placed, {text}, builtinNodes());
    evaluate(graph);
    CHECK(findData(graph, "and").size() == 1);
}

void testHexEdit()
{
    Bytes data;
    HexCursor cursor;
    CHECK(!typeHex(data, cursor, 'a'));
    CHECK(data.empty());
    CHECK(typeHex(data, cursor, 'F'));
    CHECK((data == Bytes{0xaf}));
    CHECK(cursor.index == 1);
    CHECK(!typeHex(data, cursor, 'g'));

    typeHex(data, cursor, '1');
    CHECK(!backspaceHex(data, cursor));  // bỏ ký tự gõ dở
    CHECK(data.size() == 1);

    typeHex(data, cursor, '0');
    typeHex(data, cursor, '1');
    CHECK(backspaceHex(data, cursor));  // ô trống cuối: xóa byte cuối
    CHECK((data == Bytes{0xaf}));
    CHECK(cursor.index == 1);

    cursor = {0, -1};
    typeHex(data, cursor, '2');
    CHECK(typeHex(data, cursor, '2'));  // ghi đè ô có sẵn
    CHECK((data == Bytes{0x22}));

    cursor = {0, -1};
    CHECK(backspaceHex(data, cursor));
    CHECK(data.empty());
    CHECK(!backspaceHex(data, cursor));

    // Vùng chọn gồm cả hai đầu, chọn theo chiều nào cũng vậy.
    data = {0, 1, 2, 3, 4, 5};
    cursor = {4, -1};
    moveHex(data.size(), cursor, 2, true);
    CHECK(hexRange(data.size(), cursor) == std::pair(std::size_t{2}, std::size_t{5}));
    moveHex(data.size(), cursor, 99, true);
    CHECK(hexRange(data.size(), cursor) == std::pair(std::size_t{4}, std::size_t{6}));
    moveHex(data.size(), cursor, 1, false);
    CHECK(!cursor.anchor && cursor.index == 1);
    insertHex(data, cursor, {9, 9});  // không chọn gì: chèn
    CHECK((data == Bytes{0, 9, 9, 1, 2, 3, 4, 5}) && cursor.index == 3);
    cursor = {2, -1, 1};
    insertHex(data, cursor, {7});  // thay vùng chọn
    CHECK((data == Bytes{0, 7, 1, 2, 3, 4, 5}) && cursor.index == 2 && !cursor.anchor);
    cursor = {4, -1, 2};
    typeHex(data, cursor, 'a');
    CHECK(typeHex(data, cursor, 'b'));  // gõ đè từ ô đầu, không xóa phần còn lại
    CHECK((data == Bytes{0, 7, 0xab, 2, 3, 4, 5}) && cursor.index == 3);
    cursor = {99, -1, 5};
    CHECK(backspaceHex(data, cursor));
    CHECK((data == Bytes{0, 7, 0xab, 2, 3}) && cursor.index == 5);
    CHECK(!eraseHex(data, cursor));  // ô trống cuối
    cursor = {0, -1};
    CHECK(eraseHex(data, cursor) && data.size() == 4 && cursor.index == 0);
}

}  // namespace

void analysisTests()
{
    testDetect();
    testRandomness();
    testStatistics();
    testBlockMap();
    testColumns();
    testTextRows();
    testDifferentBits();
    testInspect();
    testFindAndStrings();
    testAnalyze();
    testCribDrag();
    testXorCrack();
    testLineUp();
    testDer();
    testFindNext();
    testFindData();
    testHexEdit();
}
