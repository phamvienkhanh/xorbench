#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <string>
#include <thread>

#include <csignal>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>
#include <openssl/sha.h>

#include "core/crib.h"
#include "core/der.h"
#include "core/find_data.h"
#include "core/evaluator.h"
#include "core/inspect.h"
#include "core/png.h"
#include "core/align.h"
#include "core/node_search.h"
#include "core/port_help.h"
#include "core/round.h"
#include "core/statistics.h"
#include "editor/hex_edit.h"
#include "editor/wire.h"
#include "nodes/nodes.h"
#include "project/arrange.h"
#include "project/change_type.h"
#include "project/drafts.h"
#include "project/group.h"
#include "project/history.h"
#include "project/library.h"
#include "project/project.h"
#include "project/repeat.h"
#include "project/report.h"
#include "project/samples.h"
#include "project/settings.h"
#include "key_vectors.h"

namespace fs = std::filesystem;

namespace {

int failures = 0;

#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            std::printf("%s:%d: FAILED %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                   \
        }                                                                 \
    } while (false)

template <class T>
NodeId add(Graph& graph)
{
    return graph.add(std::make_unique<T>());
}

fs::path tempDir()
{
    static const fs::path dir = [] {
        // Kèm pid để hai bản build chạy test cùng lúc không xóa file của nhau.
        const fs::path d = fs::temp_directory_path() / ("xorbench_tests_" + std::to_string(getpid()));
        fs::remove_all(d);
        fs::create_directories(d);
        return d;
    }();
    return dir;
}

void writeFile(const fs::path& path, const std::string& content)
{
    std::ofstream(path, std::ios::binary) << content;
}

std::string readFile(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

void testXor()
{
    Graph graph;
    const NodeId id = graph.add(std::make_unique<GateNode>(Gate::Xor));
    Node& node = *graph.find(id);

    node.setLocal(0, {0x0f, 0xf0, 0xaa});
    node.setLocal(1, {0xff, 0xff, 0xaa});
    evaluate(graph);
    CHECK(node.error().empty());
    CHECK((node.outputValue(0) == Bytes{0xf0, 0x0f, 0x00}));

    node.setLocal(1, {0xff});
    evaluate(graph);
    CHECK(!node.error().empty());
    CHECK(node.outputValue(0).empty());

    node.setToggle(0, true);  // lấy độ dài ngắn hơn
    evaluate(graph);
    CHECK(node.error().empty());
    CHECK((node.outputValue(0) == Bytes{0xf0}));
}

void testReadFileErrors()
{
    Graph graph;
    Node& node = *graph.find(add<ReadFileNode>(graph));

    evaluate(graph);
    CHECK(node.error().empty());  // chưa chọn file không phải lỗi

    node.setLocal(0, toBytes((tempDir() / "missing").string()));
    evaluate(graph);
    CHECK(node.error().find("not found") != std::string::npos);

    node.setLocal(0, toBytes(tempDir().string()));
    evaluate(graph);
    CHECK(!node.error().empty());

    writeFile(tempDir() / "in.bin", std::string("a\0b", 3));
    node.setLocal(0, toBytes((tempDir() / "in.bin").string()));
    evaluate(graph);
    CHECK(node.error().empty());
    CHECK((node.outputValue(0) == Bytes{'a', 0, 'b'}));
}

void testReadFileReload()
{
    const auto path = tempDir() / "reload.bin";
    const auto change = [&](const std::string& text) {
        const auto before = std::filesystem::exists(path) ? std::filesystem::last_write_time(path) : std::filesystem::file_time_type{};
        writeFile(path, text);
        std::filesystem::last_write_time(path, before + std::chrono::seconds(2));
    };
    const auto settle = [](Graph& graph, const Node& node) {
        do
            evaluate(graph);
        while (node.busy());
        evaluate(graph);
    };
    for (const std::size_t size : {std::size_t{3}, std::size_t{2} << 20}) {  // file dài thì đọc ở nền
        change(std::string(size, 'a'));
        Graph graph;
        const NodeId id = add<ReadFileNode>(graph);
        const NodeId text = add<TextNode>(graph);
        Node& node = *graph.find(id);
        CHECK(graph.connect(id, 0, text, 0));
        node.checkOutside();
        CHECK(node.actionLabel() == nullptr);  // chưa chọn file
        node.setLocal(0, toBytes(path.string()));
        settle(graph, node);
        node.checkOutside();
        CHECK(node.actionLabel() == nullptr && node.outputValue(0).size() == size);

        change(std::string(size, 'b'));
        settle(graph, node);
        CHECK(node.outputValue(0)[0] == 'a' && node.actionLabel() == nullptr);
        node.checkOutside();
        settle(graph, node);
        CHECK(node.outputValue(0)[0] == 'a' && node.actionLabel() != nullptr && !node.status().empty());
        node.runAction();
        settle(graph, node);
        node.checkOutside();
        CHECK(node.outputValue(0)[0] == 'b' && node.actionLabel() == nullptr);
        CHECK(graph.find(text)->inputValue(0)[0] == 'b');

        node.setToggle(0, true);
        settle(graph, node);
        change(std::string(size, 'c'));
        node.checkOutside();
        settle(graph, node);
        CHECK(node.outputValue(0)[0] == 'c' && node.actionLabel() == nullptr);

        // File bị xóa rồi có lại.
        std::filesystem::remove(path);
        node.checkOutside();
        settle(graph, node);
        CHECK(!node.error().empty() && node.outputValue(0).empty());
        change(std::string(size, 'd'));
        node.checkOutside();
        settle(graph, node);
        CHECK(node.error().empty() && node.outputValue(0)[0] == 'd');
    }

    // Nội dung không đổi thì node phía sau không tính lại.
    change("same");
    Graph graph;
    const NodeId id = add<ReadFileNode>(graph);
    const NodeId text = add<TextNode>(graph);
    Node& node = *graph.find(id);
    node.setLocal(0, toBytes(path.string()));
    node.setToggle(0, true);
    CHECK(graph.connect(id, 0, text, 0));
    evaluate(graph);
    const std::uint64_t computed = graph.find(text)->computed();
    const std::uint64_t read = node.computed();
    change("same");
    node.checkOutside();
    evaluate(graph);
    CHECK(node.computed() > read && graph.find(text)->computed() == computed);
}

void testPropagation()
{
    Graph graph;
    const NodeId text = add<TextNode>(graph);
    const NodeId hex = add<HexNode>(graph);
    const NodeId xorId = graph.add(std::make_unique<GateNode>(Gate::Xor));
    CHECK(graph.connect(xorId, 0, hex, 0));  // node sau được tạo sau, dây đi ngược thứ tự id
    CHECK(graph.connect(text, 0, xorId, 0));  // Text -> Bytes
    graph.find(xorId)->setLocal(1, {0x01, 0x01});
    graph.find(text)->setLocal(0, toBytes("AB"));
    evaluate(graph);
    CHECK((graph.find(hex)->outputValue(0) == Bytes{'A' ^ 1, 'B' ^ 1}));

    graph.find(text)->setLocal(0, toBytes("CD"));
    evaluate(graph);
    CHECK((graph.find(hex)->outputValue(0) == Bytes{'C' ^ 1, 'D' ^ 1}));

    // Lỗi phía trước: node sau chờ, không báo lỗi lan.
    graph.find(text)->setLocal(0, toBytes("C"));
    evaluate(graph);
    CHECK(!graph.find(xorId)->error().empty());
    CHECK(graph.find(hex)->waiting());
    CHECK(graph.find(hex)->error().empty());

    graph.disconnect(hex, 0);
    graph.find(hex)->setLocal(0, {0x42});
    evaluate(graph);
    CHECK(!graph.find(hex)->waiting());
    CHECK((graph.find(hex)->outputValue(0) == Bytes{0x42}));

    CHECK(graph.connect(xorId, 0, hex, 0));
    graph.remove(xorId);
    evaluate(graph);
    CHECK(graph.links().empty());
    CHECK((graph.find(hex)->outputValue(0) == Bytes{0x42}));  // quay về giá trị local
}

void testConnectRules()
{
    Graph graph;
    const NodeId a = add<HexNode>(graph);
    const NodeId b = add<HexNode>(graph);
    const NodeId c = add<HexNode>(graph);

    CHECK(!graph.connect(a, 0, a, 0));  // vòng lặp tự thân
    CHECK(graph.connect(a, 0, b, 0));
    CHECK(graph.connect(b, 0, c, 0));
    CHECK(!graph.connect(c, 0, a, 0));  // vòng lặp qua nhiều node
    CHECK(!graph.canConnect(c, 0, a, 0));
    CHECK(graph.canConnect(a, 0, c, 0));  // chỉ hỏi, không nối
    CHECK(graph.linkTo(c, 0)->from == b);
    CHECK(!graph.connect(a, 1, b, 0));
    CHECK(graph.links().size() == 2);

    CHECK(graph.connect(a, 0, c, 0));  // mỗi input một dây: dây cũ bị thay
    CHECK(graph.links().size() == 2);
    CHECK(graph.linkTo(c, 0)->from == a);
}

void testUtf8()
{
    CHECK(toUtf8(toBytes("Tiếng Việt €😀")) == "Tiếng Việt €😀");
    const std::string bad = "\uFFFD";
    CHECK(toUtf8({'a', 0xff, 'b', 0}) == "a" + bad + "b" + bad);
    CHECK(toUtf8({0xc0, 0x80}) == bad + bad);              // mã hóa thừa
    CHECK(toUtf8({0xed, 0xa0, 0x80}) == bad + bad + bad);  // surrogate
    CHECK(toUtf8({0xe2, 0x82}) == bad + bad);              // bị cắt giữa chừng
}

void testBytesToText()
{
    Graph graph;
    const NodeId hex = add<HexNode>(graph);
    const NodeId text = add<TextNode>(graph);
    const NodeId reader = add<ReadFileNode>(graph);
    CHECK(graph.connect(hex, 0, text, 0));
    graph.find(hex)->setLocal(0, toBytes("chữ"));
    evaluate(graph);
    CHECK(graph.find(text)->outputValue(0) == toBytes("chữ"));
    CHECK(graph.find(text)->status().empty());

    graph.find(hex)->setLocal(0, {'a', 0xff});  // không phải UTF-8: báo, nhưng không mất byte
    evaluate(graph);
    CHECK(graph.find(text)->error().empty());
    CHECK(!graph.find(text)->status().empty());
    CHECK((graph.find(text)->outputValue(0) == Bytes{'a', 0xff}));

    // Byte 0 trong đường dẫn không được làm mở nhầm file có tên bị cắt.
    writeFile(tempDir() / "cut", "x");
    Bytes path = toBytes((tempDir() / "cut").string());
    path.insert(path.end(), {0, 'z'});
    graph.find(hex)->setLocal(0, path);
    CHECK(graph.connect(hex, 0, reader, 0));
    evaluate(graph);
    CHECK(!graph.find(reader)->error().empty());
}

void testWriteFile()
{
    const fs::path out = tempDir() / "out.bin";
    Graph graph;
    const NodeId source = add<HexNode>(graph);
    const NodeId id = add<WriteFileNode>(graph);
    Node& writer = *graph.find(id);
    Node& data = *graph.find(source);

    writer.setLocal(1, toBytes(out.string()));
    data.setLocal(0, toBytes("one"));
    evaluate(graph);
    writer.runAction();
    CHECK(!writer.error().empty());  // chưa nối data
    CHECK(!fs::exists(out));

    CHECK(graph.connect(source, 0, id, 0));
    evaluate(graph);
    CHECK(!fs::exists(out));  // tự ghi mặc định tắt

    writer.runAction();
    CHECK(writer.error().empty());
    CHECK(readFile(out) == "one");

    writeFile(out, "keep");
    writer.setToggle(0, true);
    evaluate(graph);
    CHECK(readFile(out) == "keep");  // bật công tắc không tự ghi đè

    data.setLocal(0, toBytes("two"));
    evaluate(graph);
    CHECK(readFile(out) == "two");

    writeFile(out, "keep");
    graph.disconnect(id, 0);
    evaluate(graph);
    CHECK(readFile(out) == "keep");  // rút dây không ghi file rỗng

    writer.setLocal(1, toBytes((tempDir() / "no_dir" / "x").string()));
    CHECK(graph.connect(source, 0, id, 0));
    evaluate(graph);
    CHECK(!writer.error().empty());
}

int typeNamed(const std::string& name)
{
    const auto& types = builtinNodes();
    return static_cast<int>(std::find_if(types.begin(), types.end(), [&](const NodeType& t) { return t.name == name; })
                            - types.begin());
}

// Mỗi tên trong bảng chú thích phải là tên port có thật, và các port khó hiểu đều có chú thích.
void testNodeSearch()
{
    const auto& types = builtinNodes();
    const NodeSearch finder(types);
    const auto names = [&](const std::string& query) {
        std::vector<std::string> found;
        for (const int type : finder.matches(query))
            found.push_back(types[static_cast<std::size_t>(type)].name);
        return found;
    };
    const auto finds = [&](const std::string& query, const std::string& name) { return std::ranges::count(names(query), name) == 1; };
    const auto option = [&](const std::string& query, const std::string& name) {
        const auto hit = finder.find(typeNamed(name), query);
        return hit ? hit->optionText() : "none";
    };
    CHECK(names("").size() == types.size() && names("zzzz").empty() && names("hash")[0] == "Hash" && names("aes")[0] == "AES Encrypt");
    CHECK(finds("sha-256", "Hash") && finds("SHA256", "HMAC") && !finds("sha256", "Text") && finds("base64", "Encode") && finds("entropy", "Analyze"));
    CHECK(option("sha512", "Hash") == "SHA-512" && option("gcm", "AES Encrypt") == "GCM" && option("aes ctr", "AES Decrypt") == "CTR");
    CHECK(option("pbkdf2 sha512", "KDF") == "PBKDF2, SHA-512" && option("argon", "KDF") == "Argon2id" && option("hash", "Hash").empty());
    CHECK(!finds("aes sha512", "AES Encrypt") && !finds("q", "Hash") && finds("curve25519", "Ed25519 Sign"));

    const auto node = types[static_cast<std::size_t>(typeNamed("KDF"))].make();
    applyOptions(*node, finder.find(typeNamed("KDF"), "scrypt")->options);
    CHECK(node->choices()[0].value() == "scrypt");
}

void testPortHelp()
{
    int found = 0;
    std::set<std::pair<std::string, bool>> names;
    for (const NodeType& type : builtinNodes()) {
        const auto node = type.make();
        for (const InputPort& port : node->inputs())
            names.insert({port.name, true});
        for (const OutputPort& port : node->outputs())
            names.insert({port.name, false});
    }
    for (const auto& [name, input] : names)
        found += portHelp(name, input) != nullptr ? 1 : 0;
    CHECK(found == 59);  // số dòng trong bảng: tên gõ sai thì không khớp port nào
    CHECK(portHelp("iv", true) != nullptr && portHelp("iv", false) == nullptr && portHelp("data", true) == nullptr);
    CHECK(std::string(portHelp("tag", true)) != portHelp("tag", false));
}

void testLooksLikeProject()
{
    const fs::path file = tempDir() / "maybe_project";
    writeFile(file, exportProject(Project{}, builtinNodes()));
    CHECK(looksLikeProject(file));
    writeFile(file, "{\"format\": \"other\"}");
    CHECK(!looksLikeProject(file));
    writeFile(file, "about \"format\" and \"xorbench\"");
    CHECK(!looksLikeProject(file));
    writeFile(file, "");
    CHECK(!looksLikeProject(file) && !looksLikeProject(tempDir()) && !looksLikeProject(tempDir() / "missing"));
}

void testProject()
{
    const auto& types = builtinNodes();
    const fs::path out = tempDir() / "project_out.bin";
    Project project;
    const auto place = [&](const std::string& name, float x, float y) {
        const int type = typeNamed(name);
        const NodeId id = project.graph.add(types[type].make());
        project.nodes.push_back({id, type, x, y});
        return id;
    };
    const NodeId gone = place("Hex", 0, 0);
    const NodeId writer = place("Write File", 300, -20.5f);
    const NodeId xorId = place("XOR", 100, 50);
    const NodeId text = place("Text", -10, 5);
    project.graph.remove(gone);  // id không liên tục
    project.nodes.erase(project.nodes.begin());
    project.panX = 12.5f;
    project.zoom = 1.5f;
    project.graph.find(text)->setLocal(0, toBytes("chữ \"A\"\n"));
    project.graph.find(xorId)->setLocal(1, {0x00, 0xff, 0x10});
    project.graph.find(xorId)->setToggle(0, true);
    const Bytes oddPath = {'/', 0xff, 'x'};  // tên file không phải UTF-8
    project.graph.find(writer)->setLocal(1, oddPath);
    project.graph.find(writer)->setToggle(0, true);
    CHECK(project.graph.connect(text, 0, xorId, 0));
    CHECK(project.graph.connect(xorId, 0, writer, 0));

    const std::string saved = exportProject(project, types);
    Project loaded = importProject(saved, types);
    CHECK(loaded.nodes.size() == 3);
    CHECK(loaded.panX == 12.5f);
    CHECK(loaded.zoom == 1.5f);
    const auto zoomOf = [&](const std::string& field) {
        std::string content = saved;
        const std::string current = "\"zoom\": 1.5";
        content.replace(content.find(current), current.size(), field);
        return importProject(content, types).zoom;
    };
    CHECK(zoomOf("\"other\": 0") == 1.0f);  // file cũ chưa có zoom
    CHECK(zoomOf("\"zoom\": 1e300") == maxZoom);
    CHECK(zoomOf("\"zoom\": 0") == minZoom);
    CHECK(loaded.nodes[0].type == 1 && loaded.nodes[0].x == 300 && loaded.nodes[0].y == -20.5f);
    Node& writer2 = *loaded.graph.find(loaded.nodes[0].id);
    Node& xor2 = *loaded.graph.find(loaded.nodes[1].id);
    CHECK(writer2.inputs()[1].local == oddPath);
    CHECK(!writer2.toggles()[0].on);  // Auto write bị tắt
    CHECK(xor2.toggles()[0].on);
    CHECK((xor2.inputs()[1].local == Bytes{0x00, 0xff, 0x10}));
    CHECK(loaded.graph.links().size() == 2);
    evaluate(project.graph);
    evaluate(loaded.graph);
    CHECK(xor2.outputValue(0).size() == 3);
    CHECK(xor2.outputValue(0) == project.graph.find(xorId)->outputValue(0));

    // Import không được tự ghi file, kể cả khi project lưu lúc Auto write đang bật.
    project.graph.find(writer)->setLocal(1, toBytes(out.string()));
    Project again = importProject(exportProject(project, types), types);
    evaluate(again.graph);
    CHECK(!fs::exists(out));

    const auto rejects = [&](std::string content, const std::string& from, const std::string& to) {
        if (!from.empty()) {
            const auto at = content.find(from);
            CHECK(at != std::string::npos);
            content.replace(at, from.size(), to);
        }
        try {
            importProject(content, types);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    CHECK(!rejects(saved, "", ""));

    // Cách hiện dây đi theo project; file cũ không có, giá trị lạ thì bỏ qua.
    CHECK(!loaded.wires);
    project.wires = WireSettings{WireStyle::Stepped, FlowMode::Always};
    const std::string withWires = exportProject(project, types);
    CHECK(importProject(withWires, types).wires == project.wires);
    std::string unknown = withWires;
    unknown.replace(unknown.find("\"wire\": 3"), 9, "\"wire\": 9");
    CHECK(!importProject(unknown, types).wires);
    CHECK(rejects(withWires, "\"wire\": 3", "\"wire\": \"x\""));
    CHECK(rejects("", "", ""));
    CHECK(rejects("[]", "", ""));
    CHECK(rejects("{}", "", ""));
    CHECK(rejects(saved.substr(0, saved.size() / 2), "", ""));
    CHECK(rejects(saved, "\"version\": 1", "\"version\": 2"));
    CHECK(rejects(saved, "\"XOR\"", "\"Nope\""));
    CHECK(rejects(saved, "00ff10", "00fg10"));
    CHECK(rejects(saved, "00ff10", "00ff1"));
    CHECK(rejects(saved, "300.0", "1e300"));
    CHECK(rejects(saved, "\"output\": \"text\"", "\"output\": \"nope\""));
    CHECK(rejects(saved, "\"from\": " + std::to_string(text), "\"from\": 99"));
    CHECK(rejects(saved, "\"from\": " + std::to_string(text), "\"from\": \"x\""));
}

std::string hex(const Bytes& bytes)
{
    std::string text;
    char buffer[4];
    for (const auto b : bytes) {
        std::snprintf(buffer, sizeof buffer, "%02x", static_cast<unsigned>(b));
        text += buffer;
    }
    return text;
}

void choose(Node& node, const std::string& option)
{
    const auto& options = node.choices()[0].options;
    for (int i = 0; i < static_cast<int>(options.size()); ++i) {
        if (options[i] == option) {
            node.setChoice(0, i);
            return;
        }
    }
    CHECK(!"unknown option");
}

void testHash()
{
    Graph graph;
    Node& node = *graph.find(add<HashNode>(graph));
    const auto hashOf = [&](const std::string& algorithm, const std::string& data) {
        choose(node, algorithm);
        node.setLocal(0, toBytes(data));
        evaluate(graph);
        CHECK(node.error().empty());
        return hex(node.outputValue(0));
    };
    // Vector "abc" của NIST FIPS 180/202, RFC 1321, RFC 7693, GB/T 32905 và trang RIPEMD-160.
    CHECK(hashOf("SHA-256", "") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hashOf("SHA-256", "abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(hashOf("SHA-224", "abc") == "23097d223405d8228642a477bda255b32aadbce4bda0b3f7e36c9da7");
    CHECK(hashOf("SHA-384", "abc")
          == "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7");
    CHECK(hashOf("SHA-512", "abc")
          == "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
             "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
    CHECK(hashOf("SHA-512/256", "abc") == "53048e2681941ef99b2e29b76b4c7dabe4c2d0c634fc6d46e0e2f13107e7af23");
    CHECK(hashOf("SHA3-256", "abc") == "3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532");
    CHECK(hashOf("SHAKE128", "") == "7f9c2ba4e88f827d616045507605853ed73b8093f6efbc88eb1a6eacfa66ef26");
    CHECK(hashOf("SHAKE256", "")
          == "46b9dd2b0ba88d13233b3feb743eeb243fcd52ea62b81b82b50c27646ed5762f"
             "d75dc4ddd8c0f200cb05019d67b592f6fc821c49479ab48640292eacb3b7c4be");
    CHECK(hashOf("Keccak-256", "abc") == "4e03657aea45a94fc7d47ba826c8d667c0d1e6e33a64a036ec44f58fa12d6c45");
    CHECK(hashOf("BLAKE2s-256", "abc") == "508c5e8c327c14e2e1a72ba34eeb452f37458b209ed63a294d999b4c86675982");
    CHECK(hashOf("BLAKE2b-512", "abc")
          == "ba80a53f981c4d0d6a2797b69f12f6e94c212f14685ac4b74b12bb6fdbffa2d1"
             "7d87c5392aab792dc252d5de4533cc9518d38aa8dbf1925ab92386edd4009923");
    CHECK(hashOf("SM3", "abc") == "66c7f0f462eeedd9d1f2d46bdc10e4e24167c4875cf2f7a2297da02b8f4ba8e0");
    CHECK(hashOf("RIPEMD-160 (legacy)", "abc") == "8eb208f7e05d987a9b044a8e98c6b087f15a0bfc");
    CHECK(hashOf("SHA-1 (legacy)", "abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(hashOf("MD5 (legacy)", "abc") == "900150983cd24fb0d6963f7d28e17f72");

    // Mọi lựa chọn đều phải chạy được, không chỉ những cái có vector ở trên.
    for (const std::string& option : node.choices()[0].options)
        CHECK(!hashOf(option, "abc").empty());
}

void testHmac()
{
    Graph graph;
    Node& node = *graph.find(add<HmacNode>(graph));
    const auto macOf = [&](const Bytes& key, const std::string& data) {
        node.setLocal(0, toBytes(data));
        node.setLocal(1, key);
        evaluate(graph);
        CHECK(node.error().empty());
        return hex(node.outputValue(0));
    };
    // RFC 4231, test case 1 và 2.
    CHECK(macOf(Bytes(20, 0x0b), "Hi There") == "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
    CHECK(node.status().empty());
    CHECK(macOf(toBytes("Jefe"), "what do ya want for nothing?")
          == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    CHECK(macOf({}, "") == "b613679a0814d9ec772f95d778c35fc5ff1697c493715653c6c712144292c5ad");
    CHECK(!node.status().empty());  // nhắc key đang rỗng
    for (const std::string& option : node.choices()[0].options) {
        choose(node, option);
        CHECK(!macOf(toBytes("k"), "abc").empty());
    }
}

Bytes unhex(const std::string& text)
{
    Bytes bytes;
    for (std::size_t i = 0; i < text.size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16)));
    return bytes;
}

struct AesResult {
    std::string error;
    Bytes data;
    Bytes tag;
};

AesResult aes(bool encrypt, const std::string& mode, const Bytes& data, const Bytes& key, const Bytes& iv,
              const Bytes& aad = {}, const Bytes& tag = {}, bool padding = true)
{
    Graph graph;
    Node& node = *graph.find(encrypt ? add<AesEncryptNode>(graph) : add<AesDecryptNode>(graph));
    choose(node, mode);
    node.setToggle(0, padding);
    node.setLocal(0, data);
    node.setLocal(1, key);
    node.setLocal(2, iv);
    node.setLocal(3, aad);
    if (!encrypt)
        node.setLocal(4, tag);
    evaluate(graph);
    return {node.error(), node.outputValue(0), encrypt ? node.outputValue(1) : Bytes{}};
}

void testAesVectors()
{
    // Mã hóa ra đúng vector, rồi giải mã về đúng dữ liệu gốc.
    const auto check = [](const std::string& mode, const std::string& key, const std::string& iv,
                          const std::string& aad, const std::string& plain, const std::string& cipher,
                          const std::string& tag) {
        const AesResult e = aes(true, mode, unhex(plain), unhex(key), unhex(iv), unhex(aad), {}, false);
        CHECK(e.error.empty());
        CHECK(hex(e.data) == cipher);
        CHECK(hex(e.tag) == tag);
        const AesResult d = aes(false, mode, unhex(cipher), unhex(key), unhex(iv), unhex(aad), unhex(tag), false);
        CHECK(d.error.empty());
        CHECK(hex(d.data) == plain);
    };
    // NIST SP 800-38A
    const std::string k128 = "2b7e151628aed2a6abf7158809cf4f3c";
    const std::string iv = "000102030405060708090a0b0c0d0e0f";
    const std::string p1 = "6bc1bee22e409f96e93d7e117393172a";
    const std::string p2 = p1 + "ae2d8a571e03ac9c9eb76fac45af8e51";
    check("ECB", k128, "", "", p1, "3ad77bb40d7a3660a89ecaf32466ef97", "");
    check("ECB", "8e73b0f7da0e6452c810f32b809079e562f8ead2522c6b7b", "", "", p1, "bd334f1d6e45f25ff712a214571fa5cc", "");
    check("ECB", "603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4", "", "", p1,
          "f3eed1bdb5d2a03c064b5a7e3db181f8", "");
    check("CBC", k128, iv, "", p2, "7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2", "");
    check("CFB", k128, iv, "", p2, "3b3fd92eb72dad20333449f8e83cfb4ac8a64537a0b3a93fcde3cdad9f1ce58b", "");
    check("CFB8", k128, iv, "", p1, "3b79424c9c0dd436bace9e0ed4586a4f", "");
    check("OFB", k128, iv, "", p2, "3b3fd92eb72dad20333449f8e83cfb4a7789508d16918f03f53c52dac54ed825", "");
    check("CTR", k128, "f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff", "", p1, "874d6191b620e3261bef6864990db6ce", "");
    // IEEE 1619, vector 2
    check("XTS", std::string(32, '1') + std::string(32, '2'), "33333333330000000000000000000000", "",
          std::string(64, '4'), "c454185e6a16936e39334038acef838bfb186fff7480adc4289382ecd6d394f0", "");
    // McGrew-Viega GCM, test case 4
    check("GCM", "feffe9928665731c6d6a8f9467308308", "cafebabefacedbaddecaf888",
          "feedfacedeadbeeffeedfacedeadbeefabaddad2",
          "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
          "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39",
          "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e"
          "21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091",
          "5bc94fbc3221a5db94fae95ae7121a47");
    // RFC 7253, phụ lục A
    check("OCB", "000102030405060708090a0b0c0d0e0f", "bbaa99887766554433221101", "0001020304050607",
          "0001020304050607", "6820b3657b6f615a", "5725bda0d3b4eb3a257c9af1f8f03009");
    // CCM với tag 16 byte: tính tay từ khối AES-ECB theo SP 800-38C
    check("CCM", "404142434445464748494a4b4c4d4e4f", "101112131415161718191a1b", "0001020304050607",
          "202122232425262728292a2b2c2d2e2f3031323334353637", "e3b201a9f5b71a7a9b1ceaeccd97e70b6176aad9a4428aa5",
          "4eb727d63f92ca99a3eab9a643271933");
}

void testAesBehaviour()
{
    const std::vector<std::string> all = {"GCM", "CCM", "OCB", "CBC", "CTR", "CFB", "CFB8", "OFB", "XTS", "ECB"};
    CHECK(AesEncryptNode().choices()[0].options == all);
    for (const std::string& mode : all) {
        const bool xts = mode == "XTS";
        const bool aead = mode == "GCM" || mode == "CCM" || mode == "OCB";
        for (const std::size_t keySize : {16, 24, 32, 64}) {
            Bytes key(keySize, 7);
            key[0] = 1;  // XTS cần hai nửa khác nhau
            const Bytes iv(aead ? 12 : 16, 9);
            const Bytes aad = toBytes("header");
            const bool valid = xts ? keySize == 32 || keySize == 64 : keySize != 64;
            for (const std::size_t size : {0, 1, 16, 33, 1000}) {
                const Bytes plain(size, 0x5a);
                const AesResult e = aes(true, mode, plain, key, iv, aad);
                CHECK(e.error.empty() == (valid && (!xts || size >= 16)));
                if (!e.error.empty()) {
                    CHECK(e.data.empty() && e.tag.empty());
                    continue;
                }
                const AesResult d = aes(false, mode, e.data, key, iv, aad, e.tag);
                CHECK(d.error.empty());
                CHECK(d.data == plain);
            }
        }
        if (mode != "ECB")
            CHECK(!aes(true, mode, Bytes(32, 1), Bytes(16, 1), {}).error.empty());  // thiếu IV
    }

    // Sai key, IV, AAD, tag hoặc dữ liệu: báo lỗi và không đưa ra dữ liệu.
    const Bytes key(16, 1);
    const Bytes iv(12, 2);
    const Bytes aad = {3};
    for (const std::string mode : {"GCM", "CCM", "OCB"}) {
        const AesResult e = aes(true, mode, toBytes("secret"), key, iv, aad);
        Bytes badTag = e.tag;
        badTag[15] ^= 1;
        Bytes badData = e.data;
        badData[0] ^= 1;
        for (const AesResult& d : {aes(false, mode, e.data, key, iv, aad, badTag),
                                   aes(false, mode, badData, key, iv, aad, e.tag),
                                   aes(false, mode, e.data, Bytes(16, 9), iv, aad, e.tag),
                                   aes(false, mode, e.data, key, Bytes(12, 9), aad, e.tag),
                                   aes(false, mode, e.data, key, iv, {4}, e.tag),
                                   aes(false, mode, e.data, key, iv, aad, Bytes(8, 0))}) {
            CHECK(!d.error.empty());
            CHECK(d.data.empty());
        }
    }
    CHECK(aes(true, "XTS", Bytes(16, 1), Bytes(32, 1), Bytes(16, 1)).error.find("halves") != std::string::npos);
    CHECK(!aes(true, "CBC", Bytes(15, 1), key, Bytes(16, 1), {}, {}, false).error.empty());
    CHECK(!aes(false, "CBC", Bytes(16, 1), key, Bytes(16, 1)).error.empty());  // padding hỏng
    CHECK(!aes(true, "CCM", Bytes(70000, 1), key, Bytes(13, 1)).error.empty());  // IV 13 byte: tối đa 64 KB
    CHECK(aes(true, "CCM", Bytes(70000, 1), key, Bytes(12, 1)).error.empty());
}

void testHiddenPorts()
{
    Graph graph;
    const NodeId tag = add<HexNode>(graph);
    const NodeId enc = add<AesEncryptNode>(graph);
    const NodeId dec = add<AesDecryptNode>(graph);
    const NodeId iv = add<HexNode>(graph);
    CHECK(graph.connect(enc, 1, tag, 0));
    CHECK(graph.connect(enc, 1, dec, 4));
    CHECK(graph.connect(iv, 0, enc, 2));
    choose(*graph.find(enc), "CBC");  // mất port tag và aad, còn iv
    evaluate(graph);
    CHECK(graph.links().size() == 1);
    CHECK(graph.linkTo(enc, 2) != nullptr);
    CHECK(!graph.connect(enc, 1, tag, 0));
    choose(*graph.find(enc), "ECB");
    evaluate(graph);
    CHECK(graph.links().empty());
    CHECK(!graph.connect(iv, 0, enc, 2));
    choose(*graph.find(enc), "GCM");
    CHECK(graph.connect(enc, 1, tag, 0));
}

// Tính một node đứng riêng với các input cho trước.
struct Run {
    std::string error;
    std::vector<Bytes> out;
};

Run run(std::unique_ptr<Node> made, const std::vector<Bytes>& inputs, const std::vector<int>& selected = {},
        const Bytes& stored = {})
{
    Graph graph;
    const std::size_t outputs = made->outputs().size();
    Node& node = *graph.find(graph.add(std::move(made)));
    for (int i = 0; i < static_cast<int>(selected.size()); ++i)
        node.setChoice(i, selected[i]);
    for (int i = 0; i < static_cast<int>(inputs.size()); ++i)
        node.setLocal(i, inputs[i]);
    node.setStored(stored);
    evaluate(graph);
    Run result{node.error(), {}};
    for (int i = 0; i < static_cast<int>(outputs); ++i)
        result.out.push_back(node.outputValue(i));
    return result;
}

// Bấm Generate, chờ xong, trả về {private, public}.
std::vector<Bytes> generate(std::unique_ptr<Node> made, int choice = -1)
{
    Graph graph;
    Node& node = *graph.find(graph.add(std::move(made)));
    if (choice >= 0)
        node.setChoice(0, choice);
    evaluate(graph);
    CHECK(node.outputValue(0).empty());
    node.runAction();
    while (node.busy()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        evaluate(graph);
    }
    evaluate(graph);
    CHECK(node.error().empty());
    CHECK(node.status().empty());
    CHECK(!node.outputValue(0).empty() && !node.outputValue(1).empty());
    return {node.outputValue(0), node.outputValue(1)};
}

const Bytes yes = boolBytes(true);
const Bytes no = boolBytes(false);

void testCurve25519()
{
    // RFC 7748, mục 6.1
    const Bytes a = unhex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    const Bytes aPublic = unhex("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
    const Bytes b = unhex("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    const Bytes bPublic = unhex("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
    const Bytes secret = unhex("4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742");
    CHECK(run(std::make_unique<RawKeygenNode>("X25519"), {}, {}, a).out[1] == aPublic);
    CHECK(run(std::make_unique<X25519Node>(), {a, bPublic}).out[0] == secret);
    CHECK(run(std::make_unique<X25519Node>(), {b, aPublic}).out[0] == secret);
    CHECK(!run(std::make_unique<X25519Node>(), {a, Bytes(32, 0)}).error.empty());  // điểm bậc thấp
    CHECK(!run(std::make_unique<X25519Node>(), {a, Bytes(31, 1)}).error.empty());

    // RFC 8032, mục 7.1, test 1 và 2
    const auto check = [](const std::string& key, const std::string& pub, const std::string& data,
                          const std::string& signature) {
        CHECK(hex(run(std::make_unique<RawKeygenNode>("Ed25519"), {}, {}, unhex(key)).out[1]) == pub);
        CHECK(hex(run(std::make_unique<Ed25519SignNode>(), {unhex(data), unhex(key)}).out[0]) == signature);
        CHECK(run(std::make_unique<Ed25519VerifyNode>(), {unhex(data), unhex(signature), unhex(pub)}).out[0]
              == yes);
    };
    check("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
          "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
          "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
          "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
    check("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
          "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
          "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
          "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00");

    const auto pair = generate(std::make_unique<RawKeygenNode>("Ed25519"));
    const Bytes data = toBytes("message");
    Bytes signature = run(std::make_unique<Ed25519SignNode>(), {data, pair[0]}).out[0];
    CHECK(run(std::make_unique<Ed25519VerifyNode>(), {data, signature, pair[1]}).out[0] == yes);
    CHECK(run(std::make_unique<Ed25519VerifyNode>(), {toBytes("other"), signature, pair[1]}).out[0] == no);
    signature.pop_back();
    const Run cut = run(std::make_unique<Ed25519VerifyNode>(), {data, signature, pair[1]});
    CHECK(cut.error.empty() && cut.out[0] == no);
    CHECK(generate(std::make_unique<RawKeygenNode>("X25519"))[0].size() == 32);
}

void testEc()
{
    const Bytes data = toBytes("message");
    const auto curves = EcKeygenNode().choices()[0].options.size();
    for (int curve = 0; curve < static_cast<int>(curves); ++curve) {
        const auto a = generate(std::make_unique<EcKeygenNode>(), curve);
        const auto b = generate(std::make_unique<EcKeygenNode>(), curve);
        const Run ab = run(std::make_unique<EcdhNode>(), {a[0], b[1]});
        CHECK(ab.error.empty() && !ab.out[0].empty());
        CHECK(ab.out[0] == run(std::make_unique<EcdhNode>(), {b[0], a[1]}).out[0]);

        for (const int hash : {0, 1, 2}) {
            const Run s = run(std::make_unique<EcdsaSignNode>(), {data, a[0]}, {hash});
            CHECK(s.error.empty());
            const auto verify = [&](const Bytes& d, const Bytes& sig, const Bytes& key, int h) {
                const Run v = run(std::make_unique<EcdsaVerifyNode>(), {d, sig, key}, {h});
                CHECK(v.error.empty());
                return v.out[0];
            };
            CHECK(verify(data, s.out[0], a[1], hash) == yes);
            CHECK(verify(toBytes("other"), s.out[0], a[1], hash) == no);
            CHECK(verify(data, s.out[0], b[1], hash) == no);
            CHECK(verify(data, s.out[0], a[1], (hash + 1) % 3) == no);
            CHECK(verify(data, {1, 2, 3}, a[1], hash) == no);
        }
    }
    const auto p256 = generate(std::make_unique<EcKeygenNode>(), 0);
    const auto p384 = generate(std::make_unique<EcKeygenNode>(), 1);
    CHECK(run(std::make_unique<EcdhNode>(), {p256[0], p384[1]}).error.find("curves") != std::string::npos);
    CHECK(!run(std::make_unique<EcdhNode>(), {p256[1], p256[1]}).error.empty());  // đưa nhầm khóa công khai
    CHECK(!run(std::make_unique<EcdsaVerifyNode>(), {data, {}, p256[1]}).error.empty());
    CHECK(run(std::make_unique<EcdsaSignNode>(), {}).error.empty());  // node vừa thêm thì chưa báo lỗi
}

// Chữ ký dạng thô r || s: dài cố định, đổi qua lại được với DER.
void testEcdsaRaw()
{
    const Bytes data = toBytes("message");
    const std::size_t sizes[] = {64, 96, 132, 56, 64, 64, 96, 128};
    for (int curve = 0; curve < 8; ++curve) {
        const auto key = generate(std::make_unique<EcKeygenNode>(), curve);
        const auto verify = [&](const Bytes& d, const Bytes& signature, int format) {
            const Run v = run(std::make_unique<EcdsaVerifyNode>(), {d, signature, key[1]}, {0, format});
            CHECK(v.error.empty());
            return v.out[0];
        };
        // Lặp lại để gặp r hoặc s có byte 0 ở đầu.
        for (int i = 0; i < 20; ++i) {
            const Run s = run(std::make_unique<EcdsaSignNode>(), {data, key[0]}, {0, 1});
            CHECK(s.error.empty() && s.out[0].size() == sizes[curve] && verify(data, s.out[0], 1) == yes);
            CHECK(verify(toBytes("other"), s.out[0], 1) == no && verify(data, s.out[0], 0) == no);
        }
        const Bytes der = run(std::make_unique<EcdsaSignNode>(), {data, key[0]}, {0, 0}).out[0];
        CHECK(verify(data, der, 0) == yes && verify(data, der, 1) == no);
        CHECK(verify(data, Bytes(sizes[curve], 0), 1) == no && verify(data, Bytes(sizes[curve], 0xff), 1) == no);
        CHECK(verify(data, Bytes(sizes[curve] - 1, 1), 1) == no);
    }
}

void testRsa()
{
    const auto a = generate(std::make_unique<RsaKeygenNode>());
    const auto b = generate(std::make_unique<RsaKeygenNode>());
    CHECK(toString(a[0]).starts_with("-----BEGIN PRIVATE KEY-----"));
    CHECK(toString(a[1]).starts_with("-----BEGIN PUBLIC KEY-----"));

    const std::size_t oaepLimits[] = {190, 158, 126, 214};
    for (const int padding : {0, 1}) {
        for (const int hash : {0, 1, 2, 3}) {
            const std::size_t limit = padding == 0 ? oaepLimits[hash] : 245;
            for (const std::size_t size : {std::size_t{0}, std::size_t{5}, limit}) {
                const Bytes plain(size, 0x42);
                const Run e = run(std::make_unique<RsaEncryptNode>(), {plain, a[1]}, {padding, hash});
                CHECK(e.error.empty() && e.out[0].size() == 256);
                const Run d = run(std::make_unique<RsaDecryptNode>(), {e.out[0], a[0]}, {padding, hash});
                CHECK(d.error.empty() && d.out[0] == plain);
            }
            const Run tooLong = run(std::make_unique<RsaEncryptNode>(), {Bytes(limit + 1, 1), a[1]}, {padding, hash});
            CHECK(tooLong.error.find(std::to_string(limit)) != std::string::npos);
        }
    }
    const Bytes data = toBytes("message");
    const Bytes cipher = run(std::make_unique<RsaEncryptNode>(), {data, a[1]}).out[0];
    CHECK(!run(std::make_unique<RsaDecryptNode>(), {cipher, b[0]}).error.empty());  // sai khóa
    CHECK(run(std::make_unique<RsaDecryptNode>(), {cipher, b[0]}).out[0].empty());
    CHECK(!run(std::make_unique<RsaDecryptNode>(), {data, a[0]}).error.empty());  // sai độ dài

    for (const int padding : {0, 1}) {
        for (const int hash : {0, 1, 2}) {
            const Run s = run(std::make_unique<RsaSignNode>(), {data, a[0]}, {padding, hash});
            CHECK(s.error.empty());
            const auto verify = [&](const Bytes& d, const Bytes& sig, const Bytes& key, int pad) {
                const Run v = run(std::make_unique<RsaVerifyNode>(), {d, sig, key}, {pad, hash});
                CHECK(v.error.empty());
                return v.out[0];
            };
            CHECK(verify(data, s.out[0], a[1], padding) == yes);
            CHECK(verify(toBytes("other"), s.out[0], a[1], padding) == no);
            CHECK(verify(data, s.out[0], b[1], padding) == no);
            CHECK(verify(data, s.out[0], a[1], 1 - padding) == no);
            CHECK(verify(data, {1, 2, 3}, a[1], padding) == no);
        }
    }

    // Khóa hỏng, sai loại, có mật khẩu.
    const auto ec = generate(std::make_unique<EcKeygenNode>());
    CHECK(run(std::make_unique<RsaSignNode>(), {data, ec[0]}).error == "Not an RSA key");
    CHECK(!run(std::make_unique<RsaSignNode>(), {data, toBytes("junk")}).error.empty());
    CHECK(run(std::make_unique<RsaSignNode>(),
              {data, toBytes("-----BEGIN ENCRYPTED PRIVATE KEY-----\nAAAA\n-----END ENCRYPTED PRIVATE KEY-----\n")})
              .error.find("Password")
          != std::string::npos);
}

// Kết quả của thư viện khác, xem key_vectors.h.
void testKeyVectors()
{
    const Bytes data = toBytes("XorBench");
    const auto text = [](const char* pem) { return toBytes(pem); };
    const Run oaep = run(std::make_unique<RsaDecryptNode>(), {unhex(rsaOaep), text(rsaPrivate)}, {0, 0});
    CHECK(oaep.error.empty() && oaep.out[0] == data);
    CHECK(run(std::make_unique<RsaVerifyNode>(), {data, unhex(rsaPss), text(rsaPublic)}, {0, 1}).out[0] == yes);
    CHECK(run(std::make_unique<RsaVerifyNode>(), {data, unhex(rsaPkcs1), text(rsaPublic)}, {1, 2}).out[0] == yes);
    CHECK(run(std::make_unique<RsaSignNode>(), {data, text(rsaPrivate)}, {1, 2}).out[0] == unhex(rsaPkcs1));
    CHECK(run(std::make_unique<EcdsaVerifyNode>(), {data, unhex(ecSignature), text(ecPublic)}, {0}).out[0] == yes);
    const Bytes secret = run(std::make_unique<EcdhNode>(), {text(ecPrivate), text(ecPeerPublic)}).out[0];
    CHECK(secret.size() == 32 && secret[0] == 0 && secret == unhex(ecSecret));
}

void testLabels()
{
    const auto label = [](std::unique_ptr<Node> made, const std::vector<Bytes>& inputs, int choice) {
        Graph graph;
        Node& node = *graph.find(graph.add(std::move(made)));
        node.setChoice(0, choice);
        for (int i = 0; i < static_cast<int>(inputs.size()); ++i)
            node.setLocal(i, inputs[i]);
        evaluate(graph);
        return node.label();
    };
    CHECK(label(std::make_unique<HashNode>(), {}, 0) == "SHA-256");
    CHECK(label(std::make_unique<HmacNode>(), {}, 3) == "HMAC SHA-512");
    CHECK(label(std::make_unique<AesEncryptNode>(), {}, 0) == "AES-GCM Encrypt");  // chưa có key
    CHECK(label(std::make_unique<AesEncryptNode>(), {{}, Bytes(32, 1)}, 0) == "AES-256-GCM Encrypt");
    CHECK(label(std::make_unique<AesDecryptNode>(), {{}, Bytes(16, 1)}, 3) == "AES-128-CBC Decrypt");
    CHECK(label(std::make_unique<AesDecryptNode>(), {{}, Bytes(15, 1)}, 3) == "AES-CBC Decrypt");
    CHECK(label(std::make_unique<AesEncryptNode>(), {{}, Bytes(32, 1)}, 8) == "AES-128-XTS Encrypt");
    CHECK(label(std::make_unique<RsaKeygenNode>(), {}, 2) == "RSA-4096 Keygen");
    CHECK(label(std::make_unique<EcKeygenNode>(), {}, 1) == "EC P-384 Keygen");

    const auto rsa = generate(std::make_unique<RsaKeygenNode>());
    CHECK(label(std::make_unique<RsaEncryptNode>(), {{}, rsa[1]}, 0) == "RSA-2048 OAEP Encrypt");
    CHECK(label(std::make_unique<RsaSignNode>(), {{}, rsa[0]}, 1) == "RSA-2048 PKCS1 Sign");
    const auto ec = generate(std::make_unique<EcKeygenNode>());
    CHECK(label(std::make_unique<EcdsaVerifyNode>(), {{}, {1}, ec[1]}, 0) == "ECDSA P-256 Verify");
    CHECK(EcdhNode().label() == "ECDH" && EcdsaSignNode().label() == "ECDSA Sign");
}

void testCompare()
{
    Graph graph;
    const NodeId id = add<CompareNode>(graph);
    Node& node = *graph.find(id);
    const auto compare = [&](const Bytes& a, const Bytes& b) {
        node.setLocal(0, a);
        node.setLocal(1, b);
        evaluate(graph);
        CHECK(node.error().empty());
        return boolText(node.outputValue(0));
    };
    const auto statusHas = [&](const std::string& text) { return node.status().find(text) != std::string::npos; };
    CHECK(compare({}, {}).empty());  // chưa nhập gì
    CHECK(compare({1, 2, 3}, {1, 2, 3}) == "true" && node.status().empty());
    CHECK(compare({1, 2, 3}, {1, 9, 3}) == "false" && statusHas("byte 1") && !statusHas("bytes"));
    CHECK(statusHas("3 of 24 bits differ (12.5%)"));  // 2 ^ 9 = 1011
    CHECK(compare({1, 2}, {1, 2, 3}) == "false" && statusHas("byte 2") && statusHas("a: 2 bytes, b: 3 bytes") && !statusHas("bits"));
    CHECK(compare({}, {1}) == "false" && statusHas("byte 0"));

    const NodeId hexId = add<HexNode>(graph);
    const NodeId emptyId = add<HexNode>(graph);
    CHECK(graph.connect(hexId, 0, id, 0));
    CHECK(graph.connect(emptyId, 0, id, 1));
    CHECK(compare({}, {}) == "true");  // hai dữ liệu rỗng được nối vào là bằng nhau
    node.setChoice(0, 1);  // đổi sang Text: dây vẫn còn
    evaluate(graph);
    CHECK(graph.links().size() == 2);
    CHECK(node.inputs()[0].type == ValueType::Text);
    graph.remove(hexId);
    graph.remove(emptyId);
    CHECK(compare(toBytes("một\nhai ba"), toBytes("một\nhai bà")) == "false" && statusHas("line 2, column 6"));
    CHECK(compare(toBytes("é"), toBytes("è")) == "false" && statusHas("line 1, column 1"));  // khác ở byte thứ hai
    CHECK(compare(toBytes("ab"), toBytes("abc")) == "false" && statusHas("line 1, column 3"));
    CHECK(node.label() == "Compare Text");

    // Lưu ở chế độ Text rồi nạp lại.
    const auto& types = builtinNodes();
    const int type = static_cast<int>(std::find_if(types.begin(), types.end(), [](const NodeType& t) { return t.name == "Compare"; })
                                      - types.begin());
    Project project;
    const NodeId saved = project.graph.add(types[type].make());
    project.nodes = {{saved, type, 0, 0}};
    project.graph.find(saved)->setChoice(0, 1);
    project.graph.find(saved)->setLocal(0, toBytes("xin chào"));
    const Project loaded = importProject(exportProject(project, types), types);
    const Node& copy = *loaded.graph.nodes().at(loaded.nodes[0].id);
    CHECK(copy.label() == "Compare Text" && copy.inputs()[0].local == toBytes("xin chào"));
}

void testBool()
{
    Graph graph;
    const NodeId compare = add<CompareNode>(graph);
    const NodeId text = add<TextNode>(graph);
    const NodeId hexId = add<HexNode>(graph);
    const NodeId flag = add<BranchNode>(graph);
    CHECK(graph.find(compare)->outputs()[0].type == ValueType::Bool);
    CHECK(graph.connect(compare, 0, text, 0));
    CHECK(graph.connect(compare, 0, hexId, 0));
    CHECK(graph.connect(compare, 0, flag, 0));
    CHECK(!graph.connect(text, 0, flag, 0));  // chữ hay byte bất kỳ không phải là điều kiện
    CHECK(!graph.connect(hexId, 0, flag, 0));
    const auto expect = [&](const std::string& shown, const Bytes& raw) {
        evaluate(graph);
        CHECK(graph.find(text)->outputValue(0) == toBytes(shown));
        CHECK(graph.find(hexId)->outputValue(0) == toBytes(shown));
        CHECK(graph.find(flag)->inputValue(0) == raw);
    };
    expect("", {});  // chưa có kết quả thì không giả thành false
    graph.find(compare)->setLocal(0, {1});
    expect("false", no);
    graph.find(compare)->setLocal(1, {1});
    expect("true", yes);
}

// Hai input bằng nhau thì true, khác nhau thì false, đều rỗng thì chưa có kết quả.
void setCondition(Graph& graph, NodeId compare, const Bytes& value)
{
    graph.find(compare)->setLocal(0, value);
    graph.find(compare)->setLocal(1, value.empty() ? Bytes{} : Bytes{1});
}

void testBranch()
{
    Graph graph;
    const NodeId compare = add<CompareNode>(graph);
    const NodeId branch = add<BranchNode>(graph);
    const NodeId hash = add<HashNode>(graph);     // nhánh true
    const NodeId view = add<HexNode>(graph);      // sau hash
    const NodeId other = add<HexNode>(graph);     // nhánh false
    const NodeId select = add<SelectNode>(graph);  // gộp hai nhánh
    CHECK(graph.connect(branch, 0, hash, 0));
    CHECK(graph.connect(hash, 0, view, 0));
    CHECK(graph.connect(branch, 1, other, 0));
    CHECK(graph.connect(hash, 0, select, 1));
    CHECK(graph.connect(other, 0, select, 2));
    graph.find(branch)->setLocal(1, {7});
    evaluate(graph);
    CHECK(graph.find(branch)->status() == "Connect a condition");
    CHECK(graph.find(hash)->waiting() && graph.find(other)->waiting());

    CHECK(graph.connect(compare, 0, branch, 0));
    CHECK(graph.connect(compare, 0, select, 0));
    evaluate(graph);  // chưa có kết quả: không tự đi vào nhánh false
    CHECK(graph.find(branch)->status() == "Condition has no result yet");
    CHECK(graph.find(hash)->waiting() && graph.find(other)->waiting() && !graph.find(other)->inactive());
    CHECK(graph.find(select)->outputState(0) == OutputState::Waiting);

    setCondition(graph, compare, {1});
    evaluate(graph);
    CHECK(graph.find(branch)->outputState(0) == OutputState::Ready);
    CHECK(graph.find(branch)->outputState(1) == OutputState::Inactive);
    CHECK(graph.find(view)->outputValue(0).size() == 32);
    CHECK(graph.find(other)->inactive() && !graph.find(other)->waiting() && graph.find(other)->error().empty());
    CHECK(graph.find(select)->outputValue(0) == graph.find(hash)->outputValue(0));

    setCondition(graph, compare, {2});
    evaluate(graph);
    CHECK(graph.find(hash)->inactive() && graph.find(hash)->outputValue(0).empty());  // không hash dữ liệu rỗng
    CHECK(graph.find(view)->inactive() && graph.find(view)->outputValue(0).empty());
    CHECK((graph.find(other)->outputValue(0) == Bytes{7}));
    CHECK((graph.find(select)->outputValue(0) == Bytes{7}));

    // Rút dây khỏi nhánh tắt thì node hoạt động lại.
    graph.disconnect(hash, 0);
    evaluate(graph);
    CHECK(!graph.find(hash)->inactive() && !graph.find(view)->inactive());

    // Input vừa chờ vừa nằm ở nhánh tắt: coi là không hoạt động.
    const NodeId read = add<ReadFileNode>(graph);
    const NodeId mix = graph.add(std::make_unique<GateNode>(Gate::Xor));
    graph.find(read)->setLocal(0, toBytes("/no/such/file"));
    CHECK(graph.connect(read, 0, mix, 0));
    CHECK(graph.connect(branch, 0, mix, 1));
    evaluate(graph);
    CHECK(graph.find(mix)->inactive() && !graph.find(mix)->waiting());
}

void testSelect()
{
    Graph graph;
    const NodeId compare = add<CompareNode>(graph);
    const NodeId read = add<ReadFileNode>(graph);
    const NodeId select = add<SelectNode>(graph);
    const Node& node = *graph.find(select);
    graph.find(read)->setLocal(0, toBytes("/no/such/file"));
    graph.find(select)->setLocal(1, {5});
    CHECK(graph.connect(compare, 0, select, 0));
    CHECK(graph.connect(read, 0, select, 2));

    setCondition(graph, compare, {1});
    evaluate(graph);
    CHECK(!node.waiting() && (node.outputValue(0) == Bytes{5}));  // b đang lỗi nhưng không được chọn
    setCondition(graph, compare, {2});
    evaluate(graph);
    CHECK(node.waiting() && node.outputValue(0).empty());
    setCondition(graph, compare, {});
    evaluate(graph);
    CHECK(!node.waiting() && node.outputState(0) == OutputState::Waiting && node.outputValue(0).empty());
}

void testBranchWriteFile()
{
    const fs::path out = tempDir() / "branch.bin";
    Graph graph;
    const NodeId compare = add<CompareNode>(graph);
    const NodeId branch = add<BranchNode>(graph);
    const NodeId id = add<WriteFileNode>(graph);
    Node& writer = *graph.find(id);
    writer.setLocal(1, toBytes(out.string()));
    writer.setToggle(0, true);
    graph.find(branch)->setLocal(1, toBytes("one"));
    CHECK(graph.connect(compare, 0, branch, 0));
    CHECK(graph.connect(branch, 0, id, 0));

    evaluate(graph);  // chưa biết điều kiện
    writer.runAction();
    CHECK(!fs::exists(out));
    setCondition(graph, compare, {2});
    evaluate(graph);
    writer.runAction();  // bấm Write cũng không ghi
    CHECK(writer.inactive() && !writer.canAct() && writer.error().empty());
    CHECK(!fs::exists(out));

    setCondition(graph, compare, {1});
    evaluate(graph);
    CHECK(readFile(out) == "one");

    // Tắt rồi bật lại nhánh với dữ liệu cũ: không ghi đè.
    writeFile(out, "keep");
    setCondition(graph, compare, {2});
    evaluate(graph);
    setCondition(graph, compare, {1});
    evaluate(graph);
    CHECK(readFile(out) == "keep");

    // Dữ liệu đổi trong lúc nhánh tắt: ghi khi nhánh bật lại.
    setCondition(graph, compare, {2});
    graph.find(branch)->setLocal(1, toBytes("two"));
    evaluate(graph);
    CHECK(readFile(out) == "keep");
    setCondition(graph, compare, {1});
    evaluate(graph);
    CHECK(readFile(out) == "two");
}

void testCheck()
{
    Graph graph;
    const NodeId id = add<CheckNode>(graph);
    Node& node = *graph.find(id);
    enum { IsEmpty, Contains, StartsWith, LengthIs, LengthAtLeast, LengthAtMost };
    const auto result = [&] {
        evaluate(graph);
        return boolText(node.outputValue(0));
    };
    CHECK(result().empty() && node.error().empty());  // node vừa thêm
    node.setLocal(0, {1, 2, 3});
    CHECK(result() == "false");

    node.setChoice(0, Contains);
    CHECK(node.label() == "Check: Contains" && node.inputs()[1].visible && !node.inputs()[2].visible);
    CHECK(result().empty());  // chưa có giá trị để tìm: không coi là true
    node.setLocal(1, {2, 3});
    CHECK(result() == "true" && node.status() == "Found at byte 1");
    node.setLocal(1, {3, 2});
    CHECK(result() == "false");
    node.setChoice(0, StartsWith);
    CHECK(result() == "false");
    node.setLocal(1, {1, 2});
    CHECK(result() == "true");
    node.setLocal(1, {1, 2, 3, 4});  // dài hơn dữ liệu
    CHECK(result() == "false");

    node.setChoice(0, LengthIs);
    CHECK(!node.inputs()[1].visible && node.inputs()[2].visible);
    CHECK(result().empty() && node.error().empty());
    const auto compare = [&](int kind, const char* length) {
        node.setChoice(0, kind);
        node.setLocal(2, toBytes(length));
        return result();
    };
    CHECK(compare(LengthIs, " 3\n") == "true" && compare(LengthIs, "2") == "false");
    CHECK(compare(LengthAtLeast, "3") == "true" && compare(LengthAtLeast, "4") == "false");
    CHECK(compare(LengthAtMost, "3") == "true" && compare(LengthAtMost, "2") == "false");
    for (const char* bad : {"abc", "-1", "3x", "3.5", "99999999999999999999999"})
        CHECK(compare(LengthIs, bad).empty() && !node.error().empty());

    node.setChoice(1, 1);
    CHECK(node.inputs()[0].type == ValueType::Text && node.inputs()[1].type == ValueType::Text);

    // Dữ liệu rỗng từ dây là một kết quả thật.
    const NodeId source = add<HexNode>(graph);
    CHECK(graph.connect(source, 0, id, 0));
    node.setChoice(0, IsEmpty);
    CHECK(result() == "true");
}

void testGates()
{
    Graph graph;
    const NodeId left = add<HexNode>(graph);
    const NodeId right = add<TextNode>(graph);
    const NodeId yes = add<CompareNode>(graph);
    const NodeId other = add<CompareNode>(graph);
    const NodeId number = add<MathNode>(graph);
    const auto gate = [&](Gate kind) { return graph.add(std::make_unique<GateNode>(kind)); };
    const auto type = [&](NodeId id) { return graph.find(id)->outputs()[0].type; };
    const auto value = [&](NodeId id) {
        evaluate(graph);
        CHECK(graph.find(id)->error().empty());
        return graph.find(id)->outputValue(0);
    };
    const NodeId andId = gate(Gate::And), orId = gate(Gate::Or), xorId = gate(Gate::Xor), notId = gate(Gate::Not);
    const NodeId all[] = {andId, orId, xorId, notId};

    // Bytes, rồi text: chỉ là text khi mọi input đều là text.
    graph.find(left)->setLocal(0, {0x0c, 0xf0});
    graph.find(right)->setLocal(0, {0x0a, 0x61});
    for (const NodeId id : all)
        CHECK(graph.connect(left, 0, id, 0) && (id == notId || graph.connect(right, 0, id, 1)) && type(id) == ValueType::Bytes);
    CHECK((value(andId) == Bytes{0x08, 0x60} && value(orId) == Bytes{0x0e, 0xf1} && value(xorId) == Bytes{0x06, 0x91}
           && value(notId) == Bytes{0xf3, 0x0f}));
    CHECK(!graph.find(andId)->choices()[0].visible && !graph.find(notId)->choices()[1].visible);
    CHECK(graph.connect(right, 0, andId, 0) && type(andId) == ValueType::Text && value(andId) == Bytes({0x0a, 0x61}));
    CHECK(graph.connect(left, 0, andId, 0) && type(andId) == ValueType::Bytes);

    // Khác kiểu với input kia thì không nối được. Bool không âm thầm thành chữ "true" như ở node nhận bytes.
    for (const NodeId id : {andId, orId, xorId})
        CHECK(!graph.canConnect(yes, 0, id, 0) && !graph.canConnect(yes, 0, id, 1) && !graph.canConnect(number, 0, id, 1));
    CHECK(graph.connect(yes, 0, notId, 0) && type(notId) == ValueType::Bool);  // chỉ có một input thì đổi được

    // Bool.
    for (const NodeId id : {andId, orId, xorId}) {
        graph.disconnect(id, 0);
        CHECK(!graph.canConnect(yes, 0, id, 0));
        graph.disconnect(id, 1);
        CHECK(graph.connect(yes, 0, id, 0) && type(id) == ValueType::Bool && !graph.canConnect(left, 0, id, 1));
        CHECK(value(id).empty() && graph.find(id)->status() == "Connect a and b");
        CHECK(graph.connect(other, 0, id, 1) && !graph.find(id)->toggles()[0].visible);
        CHECK(value(id).empty() && graph.find(id)->status() == "Input has no result yet");
    }
    for (const bool x : {false, true})
        for (const bool y : {false, true}) {
            setCondition(graph, yes, {static_cast<std::uint8_t>(x ? 1 : 2)});
            setCondition(graph, other, {static_cast<std::uint8_t>(y ? 1 : 2)});
            CHECK(value(andId) == boolBytes(x && y) && value(orId) == boolBytes(x || y) && value(xorId) == boolBytes(x != y)
                  && value(notId) == boolBytes(!x));
        }

    // Number: một input từ dây, một input tự nhập.
    graph.find(number)->setLocal(0, toBytes("12"));
    graph.find(number)->setLocal(1, toBytes("0"));
    for (const NodeId id : all) {
        for (const int i : {0, 1})
            graph.disconnect(id, i);
        CHECK(graph.connect(number, 0, id, 0) && type(id) == ValueType::Number);
        if (id != notId)
            graph.find(id)->setLocal(1, toBytes("10"));
    }
    CHECK(value(andId) == toBytes("8") && value(orId) == toBytes("14") && value(xorId) == toBytes("6"));
    CHECK(value(notId) == toBytes("4294967283") && graph.find(notId)->choices()[1].visible);
    graph.find(notId)->setChoice(1, 0);
    CHECK(value(notId) == toBytes("243"));
    graph.find(number)->setLocal(1, toBytes("300"));
    evaluate(graph);
    CHECK(graph.find(notId)->error() == "a must be 0 to 255 for 8 bits");
    graph.find(notId)->setChoice(1, 3);
    CHECK(value(notId) == toBytes("18446744073709551303"));
    graph.find(number)->setLocal(1, toBytes("-13"));  // -1
    graph.find(andId)->setLocal(1, toBytes("255"));
    CHECK(value(andId) == toBytes("255"));
    graph.find(xorId)->setLocal(1, toBytes("18446744073709551615"));
    evaluate(graph);
    CHECK(graph.find(xorId)->error() == "The result does not fit in 64 bits");
    graph.find(xorId)->setLocal(1, toBytes("x"));
    evaluate(graph);
    CHECK(graph.find(xorId)->error() == "b must be a whole number that fits in 64 bits");

    // Nguồn đổi kiểu thì cổng đổi theo; không còn hợp với input kia thì ngắt dây.
    const NodeId previous = graph.add(std::make_unique<PreviousRoundNode>());
    const NodeId follow = gate(Gate::Xor);
    CHECK(graph.connect(previous, 0, follow, 0) && type(follow) == ValueType::Bytes);
    graph.find(previous)->setChoice(0, 2);
    evaluate(graph);
    CHECK(type(follow) == ValueType::Number && graph.linkTo(follow, 0) != nullptr);
    CHECK(graph.connect(number, 0, follow, 1));
    graph.find(previous)->setChoice(0, 0);
    evaluate(graph);
    CHECK(type(follow) == ValueType::Number && graph.linkTo(follow, 0) == nullptr && graph.linkTo(follow, 1) != nullptr);
}

// Project lưu khi còn node Logic, và khi Math còn AND, OR, XOR, dịch bit.
// Lưu rồi nạp lại luồng rẽ nhánh, kể cả dây ở nhánh false và port ẩn hiện theo lựa chọn.
void testProjectBranch()
{
    const auto& types = builtinNodes();
    Project project;
    const auto place = [&](const char* name) {
        for (int i = 0; i < static_cast<int>(types.size()); ++i)
            if (types[i].name == name) {
                const NodeId id = project.graph.add(types[i].make());
                project.nodes.push_back({id, i, 0, 0});
                return id;
            }
        return 0;
    };
    const NodeId check = place("Check");
    const NodeId logic = place("NOT");
    const NodeId branch = place("Branch");
    const NodeId view = place("Hex");
    project.graph.find(check)->setChoice(1, 1);
    project.graph.find(check)->setChoice(0, 4);
    project.graph.find(check)->setLocal(0, toBytes("hello"));
    project.graph.find(check)->setLocal(2, toBytes("3"));
    project.graph.find(branch)->setLocal(1, {9});
    CHECK(project.graph.connect(check, 0, logic, 0));
    CHECK(project.graph.connect(logic, 0, branch, 0));
    CHECK(project.graph.connect(branch, 1, view, 0));

    Project loaded = importProject(exportProject(project, types), types);
    evaluate(loaded.graph);
    CHECK(loaded.graph.links().size() == 3);
    CHECK((loaded.graph.find(loaded.nodes[3].id)->outputValue(0) == Bytes{9}));
}

void testConcat()
{
    Graph graph;
    const NodeId id = add<ConcatNode>(graph);
    Node& node = *graph.find(id);
    const auto result = [&] {
        evaluate(graph);
        return node.outputValue(0);
    };
    CHECK(result().empty() && node.error().empty());
    node.setLocal(0, {1, 2});
    node.setLocal(1, {3});
    CHECK((result() == Bytes{1, 2, 3}));
    node.setLocal(8, {0xff});
    CHECK((result() == Bytes{1, 2, 0xff, 3}));

    node.setLocal(3, {4});  // port d đang ẩn
    CHECK((result() == Bytes{1, 2, 0xff, 3}));
    node.setChoice(0, 2);  // bốn input, c rỗng
    CHECK(node.inputs()[3].visible && !node.inputs()[4].visible && node.inputs()[8].visible);
    CHECK((result() == Bytes{1, 2, 0xff, 3, 0xff, 0xff, 4}));

    // Giảm số input thì dây ở port bị ẩn tự ngắt.
    const NodeId text = add<TextNode>(graph);
    graph.find(text)->setLocal(0, toBytes("x"));
    CHECK(graph.connect(text, 0, id, 3));
    node.setChoice(0, 0);
    CHECK((result() == Bytes{1, 2, 0xff, 3}) && graph.links().empty());

    node.setChoice(1, 1);
    CHECK(node.label() == "Concat Text" && node.outputs()[0].type == ValueType::Text);
    CHECK(node.inputs()[7].type == ValueType::Text && node.inputs()[8].type == ValueType::Text);
    node.setLocal(0, toBytes("xin"));
    node.setLocal(1, toBytes("chào"));
    node.setLocal(8, toBytes(" "));
    CHECK(result() == toBytes("xin chào"));
}

using Number64 = std::optional<std::int64_t>;

void testSlice()
{
    Graph graph;
    const NodeId id = add<SliceNode>(graph);
    Node& node = *graph.find(id);
    CHECK(node.inputs().size() == 1);
    const auto slice = [&](Number64 start, Number64 length) {
        node.setNumber(0, start);
        node.setNumber(1, length);
        evaluate(graph);
        return node.outputValue(0);
    };
    const auto fails = [&](Number64 start, Number64 length) {
        return slice(start, length).empty() && !node.error().empty();
    };
    CHECK(slice(-16, 16).empty() && node.error().empty());  // chưa có dữ liệu

    node.setLocal(0, {0, 1, 2, 3, 4});
    CHECK((slice({}, {}) == Bytes{0, 1, 2, 3, 4}));
    CHECK((slice(1, 2) == Bytes{1, 2}) && node.status().empty());
    CHECK((slice(3, {}) == Bytes{3, 4}));
    CHECK((slice(-2, {}) == Bytes{3, 4}) && (slice(-5, 1) == Bytes{0}));
    CHECK(slice(5, {}).empty() && node.error().empty());  // ngay cuối: đoạn rỗng
    CHECK(slice(2, 0).empty() && node.error().empty());
    CHECK(fails(6, {}) && fails(-6, {}) && fails(3, 3) && fails(-1, 2) && fails({}, -1));
    CHECK(fails({}, INT64_MAX) && fails(INT64_MIN, {}) && fails(INT64_MAX, {}));

    node.setChoice(1, 1);
    node.setLocal(0, toBytes("chào bạn"));
    CHECK(node.outputs()[0].type == ValueType::Text && node.outputs()[7].type == ValueType::Text);
    CHECK(slice(0, 4) == toBytes("chào") && slice(-3, {}) == toBytes("bạn"));
    CHECK(fails(0, 9));

    // Dữ liệu rỗng từ dây: thiếu byte vẫn phải báo lỗi.
    const NodeId source = add<HexNode>(graph);
    CHECK(graph.connect(source, 0, id, 0));
    CHECK(fails(-16, {}));
    CHECK(slice({}, {}).empty() && node.error().empty());
}

void testSliceOutputs()
{
    Graph graph;
    const NodeId id = add<SliceNode>(graph);
    Node& node = *graph.find(id);
    node.setLocal(0, {0, 1, 2, 3, 4});
    node.setNumber(1, 2);
    node.setNumber(2, 9);  // start của output 2 đang ẩn: không ảnh hưởng
    evaluate(graph);
    CHECK(!node.outputs()[1].visible && node.error().empty() && (node.outputValue(0) == Bytes{0, 1}));

    node.setChoice(0, 2);
    evaluate(graph);
    CHECK(node.outputs()[2].visible && !node.outputs()[3].visible);
    CHECK(node.error().starts_with("result 2: ") && node.outputValue(0).empty());
    node.setOutputLabel(1, "IV");
    evaluate(graph);
    CHECK(node.error().starts_with("IV: ") && node.outputs()[1].shownName() == "IV");
    node.setOutputLabel(1, "");
    CHECK(node.outputs()[1].shownName() == "result 2");
    node.setNumber(2, 2);
    node.setNumber(3, 1);
    node.setNumber(4, -2);
    evaluate(graph);
    CHECK(node.error().empty() && (node.outputValue(0) == Bytes{0, 1}));
    CHECK((node.outputValue(1) == Bytes{2}) && (node.outputValue(2) == Bytes{3, 4}));
    CHECK(node.status().empty());

    // Giảm số output thì dây ở port bị ẩn tự ngắt.
    const NodeId first = add<HexNode>(graph);
    const NodeId last = add<HexNode>(graph);
    CHECK(graph.connect(id, 0, first, 0) && graph.connect(id, 2, last, 0));
    evaluate(graph);
    CHECK((graph.find(last)->outputValue(0) == Bytes{3, 4}));
    node.setChoice(0, 0);
    evaluate(graph);
    CHECK(graph.links().size() == 1 && graph.linkTo(first, 0) != nullptr);
}

void testNumberBytes()
{
    Graph graph;
    const NodeId to = add<NumberToBytesNode>(graph);
    const NodeId from = add<BytesToNumberNode>(graph);
    Node& write = *graph.find(to);
    Node& read = *graph.find(from);
    CHECK(graph.connect(to, 0, from, 0));
    // order: 0 = LE, 1 = BE. size: 0..3 = 1, 2, 4, 8 byte.
    const auto encode = [&](const char* number, int order, int size, int sign) {
        write.setLocal(0, toBytes(number));
        for (Node* node : {&write, &read}) {
            node->setChoice(0, order);
            node->setChoice(1, size);
            node->setChoice(2, sign);
        }
        evaluate(graph);
        return write.outputValue(0);
    };
    CHECK(encode("", 0, 2, 0).empty() && write.error().empty());
    CHECK((encode("305419896", 0, 2, 0) == Bytes{0x78, 0x56, 0x34, 0x12}) && write.label() == "Number to U32 LE");
    CHECK((encode("305419896", 1, 2, 0) == Bytes{0x12, 0x34, 0x56, 0x78}) && read.label() == "U32 BE to Number");
    CHECK((encode(" 258 ", 1, 1, 0) == Bytes{1, 2}) && read.outputValue(0) == toBytes("258"));
    CHECK((encode("-2", 0, 1, 1) == Bytes{0xfe, 0xff}));

    // Hai đầu của mọi miền giá trị đi và về không đổi; lố một đơn vị là lỗi.
    const char* limits[4][2][4] = {
        {{"0", "255", "-1", "256"}, {"-128", "127", "-129", "128"}},
        {{"0", "65535", "-1", "65536"}, {"-32768", "32767", "-32769", "32768"}},
        {{"0", "4294967295", "-1", "4294967296"}, {"-2147483648", "2147483647", "-2147483649", "2147483648"}},
        {{"0", "18446744073709551615", "-1", "18446744073709551616"},
         {"-9223372036854775808", "9223372036854775807", "-9223372036854775809", "9223372036854775808"}}};
    for (int size = 0; size < 4; ++size)
        for (int sign = 0; sign < 2; ++sign)
            for (int order = 0; order < 2; ++order)
                for (int i = 0; i < 4; ++i) {
                    const char* number = limits[size][sign][i];
                    const Bytes bytes = encode(number, order, size, sign);
                    if (i < 2)
                        CHECK(bytes.size() == std::size_t{1} << size && read.outputValue(0) == toBytes(number));
                    else
                        CHECK(bytes.empty() && write.error().find("does not fit") != std::string::npos);
                }
    for (const char* wrong : {"1.5", "x", "-", "1 2", "0x10", "--1", "+1"})
        CHECK(encode(wrong, 0, 2, 0).empty() && write.error() == "Number must be a whole number");

    graph.disconnect(from, 0);
    evaluate(graph);
    CHECK(read.error().empty() && read.outputValue(0).empty());
    read.setLocal(0, {1, 2, 3});
    evaluate(graph);
    CHECK(read.error() == "U32 LE needs 4 bytes, have 3");

    // Number nối vào text thành chữ số; port number chỉ nhận number.
    const NodeId text = add<TextNode>(graph);
    encode("77", 0, 2, 0);
    CHECK(graph.connect(to, 0, from, 0) && graph.connect(from, 0, text, 0));
    evaluate(graph);
    CHECK(graph.find(text)->outputValue(0) == toBytes("77"));
    const NodeId other = add<TextNode>(graph);
    const NodeId second = add<NumberToBytesNode>(graph);
    CHECK(!graph.connect(other, 0, second, 0) && graph.connect(from, 0, second, 0));
    CHECK(!canConvert(ValueType::Bool, ValueType::Number) && !canConvert(ValueType::Number, ValueType::Bool));
}

// Một graph có lịch sử, thao tác giống như editor.
struct Bench {
    Graph graph;
    std::vector<ProjectNode> placed;
    History history;

    NodeId add(const std::string& name, float x = 0)
    {
        const auto& types = builtinNodes();
        const auto it = std::find_if(types.begin(), types.end(), [&](const NodeType& t) { return t.name == name; });
        const NodeId id = graph.add(it->make());
        placed.push_back({id, static_cast<int>(it - types.begin()), x, 0});
        return id;
    }
    void remove(NodeId id)
    {
        graph.remove(id);
        std::erase_if(placed, [id](const ProjectNode& p) { return p.id == id; });
    }
    void record()
    {
        evaluate(graph);
        history.record(graph, placed);
    }
    void undo()
    {
        history.undo(graph, placed, builtinNodes());
        evaluate(graph);
    }
    void redo()
    {
        history.redo(graph, placed, builtinNodes());
        evaluate(graph);
    }
};

void testEncode()
{
    enum { Base64, Base64Url, Hex };
    const auto encode = [](const Bytes& data, int format) {
        return toString(run(std::make_unique<EncodeNode>(), {data}, {format}).out[0]);
    };
    const auto decode = [](const std::string& text, int format) {
        return run(std::make_unique<DecodeNode>(), {toBytes(text)}, {format});
    };
    // RFC 4648, mục 10.
    const std::pair<const char*, const char*> vectors[] = {{"", ""},          {"f", "Zg=="},        {"fo", "Zm8="},
                                                           {"foo", "Zm9v"},   {"foob", "Zm9vYg=="}, {"fooba", "Zm9vYmE="},
                                                           {"foobar", "Zm9vYmFy"}};
    for (const auto& [plain, text] : vectors) {
        CHECK(encode(toBytes(plain), Base64) == text);
        CHECK(decode(text, Base64).error.empty() && decode(text, Base64).out[0] == toBytes(plain));
    }
    CHECK(encode(unhex("fbff"), Base64) == "+/8=" && encode(unhex("fbff"), Base64Url) == "-_8");
    CHECK(encode(unhex("00ff1a"), Hex) == "00ff1a");

    Bytes data;
    for (int size = 0; size <= 300; ++size) {
        for (const int format : {Base64, Base64Url, Hex}) {
            const Run back = decode(encode(data, format), format);
            CHECK(back.error.empty() && back.out[0] == data);
        }
        data.push_back(static_cast<std::uint8_t>(size * 37));
    }

    CHECK(decode("Zg", Base64).out[0] == toBytes("f"));  // thiếu dấu = vẫn nhận
    CHECK(decode("Zm9v\r\n Ym Fy\n", Base64).out[0] == toBytes("foobar"));
    CHECK(decode("00 FF\n1a", Hex).out[0] == unhex("00ff1a"));

    CHECK(decode("Zm9!", Base64).error == "Bad character '!' at position 4");
    CHECK(decode("Zm9!", Base64).out[0].empty());
    CHECK(decode("Zm9v\nY-==", Base64).error == "Bad character '-' at line 2, column 2");
    CHECK(decode("+/8=", Base64Url).error == "Bad character '+' at position 1");
    CHECK(decode("é1ệ", Hex).error == "Bad character 'é' at position 1");
    CHECK(decode("aa ệ", Hex).error == "Bad character 'ệ' at position 4");
    CHECK(decode(std::string("aa\x01"), Hex).error == "Bad character 0x01 at position 3");
    CHECK(decode("aa\xff", Hex).error == "Bad character 0xFF at position 3");
    CHECK(decode("abc", Hex).error.find("3 digits") != std::string::npos);
    CHECK(decode("Zg==Zg==", Base64).error == "Bad character 'Z' at position 5");
    CHECK(!decode("Zg=", Base64).error.empty() && !decode("Zm9v=", Base64).error.empty());
    CHECK(!decode("Zm9vY", Base64).error.empty());
}

// Chờ mọi việc chạy nền trong graph xong.
void finishJobs(Graph& graph)
{
    const auto busy = [&] {
        evaluate(graph);
        return std::any_of(graph.nodes().begin(), graph.nodes().end(), [](const auto& n) { return n.second->busy(); });
    };
    while (busy())
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

enum KdfInput { Secret, Salt, Info, Iterations, N, R, P, Passes, Memory, Lanes, Length };

// Đặt thuật toán và các input rồi chờ kết quả.
const Node& derive(Graph& graph, NodeId id, int algorithm, int hash, const std::map<int, Bytes>& inputs)
{
    Node& node = *graph.find(id);
    node.setChoice(0, algorithm);
    node.setChoice(1, hash);
    for (const auto& [input, value] : inputs)
        node.setLocal(input, value);
    finishJobs(graph);
    return node;
}

void testKdf()
{
    enum { Hkdf, Pbkdf2, Scrypt, Argon2id };
    Graph graph;
    const NodeId id = add<KdfNode>(graph);
    evaluate(graph);
    CHECK(graph.find(id)->error().empty() && !graph.find(id)->status().empty());  // vừa thêm thì chưa báo lỗi
    const auto key = [&](int algorithm, int hash, const std::map<int, Bytes>& inputs) {
        const Node& node = derive(graph, id, algorithm, hash, inputs);
        CHECK(node.error().empty());
        return hex(node.outputValue(0));
    };
    const auto error = [&](int algorithm, const std::map<int, Bytes>& inputs) {
        const Node& node = derive(graph, id, algorithm, 0, inputs);
        CHECK(node.error().empty() || node.outputValue(0).empty());
        return node.error();
    };
    const auto n = [](int value) { return toBytes(std::to_string(value)); };
    // RFC 5869 test case 1, RFC 7914 mục 11 và 12, RFC 6070, và vector của bản Argon2 gốc.
    CHECK(key(Hkdf, 0, {{Secret, Bytes(22, 0x0b)}, {Salt, unhex("000102030405060708090a0b0c")},
                        {Info, unhex("f0f1f2f3f4f5f6f7f8f9")}, {Length, n(42)}})
          == "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865");
    CHECK(key(Pbkdf2, 0, {{Secret, toBytes("passwd")}, {Salt, toBytes("salt")}, {Iterations, n(1)}, {Length, n(64)}})
          == "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc"
             "49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783");
    CHECK(key(Pbkdf2, 3, {{Secret, toBytes("password")}, {Iterations, n(4096)}, {Length, n(20)}})
          == "4b007901b765489abead49d926f721d065a429c1");
    CHECK(key(Scrypt, 0, {{Salt, toBytes("NaCl")}, {N, n(1024)}, {P, n(16)}, {Length, n(64)}})
          == "fdbabe1c9d3472007856e7190d01e9fe7c6ad7cbc8237830e77376634b373162"
             "2eaf30d92e22a3886ff109279d9830dac727afb94a83ee6d8360cbdfa2cc0640");
    CHECK(key(Argon2id, 0, {{Salt, toBytes("somesalt")}, {Passes, n(2)}, {Lanes, n(1)}, {Length, n(32)}})
          == "09316115d5cf24ed5a15a31a3ba326e5cf32edc24702987c02b6566f61913cf7");

    CHECK(error(Argon2id, {{Salt, toBytes("short")}}).find("8 bytes") != std::string::npos);
    CHECK(error(Argon2id, {{Salt, toBytes("somesalt")}, {Memory, n(7)}}).starts_with("memory KiB must be 8 to"));
    CHECK(error(Argon2id, {{Memory, n(1048576)}, {Passes, n(5)}}).find("too large") != std::string::npos);
    CHECK(error(Scrypt, {{N, n(1000)}}).find("power of 2") != std::string::npos);
    CHECK(error(Scrypt, {{N, n(1048576)}, {R, n(16)}, {P, n(1)}}).find("1 GiB") != std::string::npos);
    CHECK(error(Pbkdf2, {{Iterations, toBytes("abc")}}).starts_with("iterations must be"));
    CHECK(error(Pbkdf2, {{Iterations, {}}}).starts_with("iterations must be"));
    CHECK(error(Pbkdf2, {{Iterations, n(20000000)}, {Length, n(33)}}).find("10000000") != std::string::npos);
    CHECK(error(Hkdf, {{Length, n(0)}}).starts_with("length must be"));
}

// Đổi input trong lúc đang tính: kết quả cuối phải ứng với input mới, và không lộ kết quả cũ.
void testKdfChanges()
{
    Bench bench;
    const NodeId id = bench.add("KDF");
    const NodeId view = bench.add("Hex");
    CHECK(bench.graph.connect(id, 0, view, 0));
    Node& kdf = *bench.graph.find(id);
    kdf.setChoice(0, 1);
    kdf.setLocal(Secret, toBytes("old"));
    kdf.setLocal(Salt, toBytes("salt"));
    evaluate(bench.graph);
    CHECK(kdf.busy() && bench.graph.find(view)->waiting() && kdf.outputValue(0).empty());
    kdf.setLocal(Secret, toBytes("new"));
    kdf.setLocal(Iterations, toBytes("1000"));
    evaluate(bench.graph);
    CHECK(kdf.busy() && kdf.outputValue(0).empty());
    finishJobs(bench.graph);
    const Bytes changed = bench.graph.find(view)->outputValue(0);
    Graph fresh;
    const NodeId other = add<KdfNode>(fresh);
    CHECK(changed.size() == 32
          && changed == derive(fresh, other, 1, 0, {{Secret, toBytes("new")}, {Salt, toBytes("salt")},
                                                    {Iterations, toBytes("1000")}}).outputValue(0));

    // Xóa node đang tính thì không phải chờ.
    kdf.setLocal(Iterations, toBytes("3000000"));
    evaluate(bench.graph);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const auto start = std::chrono::steady_clock::now();
    bench.remove(id);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(100));
}

// Undo khôi phục KDF và Write File cùng lúc: kết quả tới muộn cũng không được tự ghi file.
void testKdfAutoWrite()
{
    const fs::path out = tempDir() / "kdf.bin";
    Bench bench;
    const NodeId id = bench.add("KDF");
    const NodeId writer = bench.add("Write File");
    Node& kdf = *bench.graph.find(id);
    kdf.setChoice(0, 1);
    kdf.setLocal(Secret, toBytes("pw"));
    kdf.setLocal(Iterations, toBytes("1000"));
    bench.graph.find(writer)->setLocal(1, toBytes(out.string()));
    CHECK(bench.graph.connect(id, 0, writer, 0));
    finishJobs(bench.graph);
    bench.graph.find(writer)->setToggle(0, true);
    bench.record();
    CHECK(!fs::exists(out));
    bench.remove(id);
    bench.remove(writer);
    bench.record();
    bench.undo();
    CHECK(bench.graph.find(writer)->toggles()[0].on && bench.graph.find(writer)->waiting());
    finishJobs(bench.graph);
    CHECK(!fs::exists(out) && !bench.graph.find(writer)->status().empty());
    // Sau đó dữ liệu đổi thì lại tự ghi như thường.
    bench.graph.find(id)->setLocal(Secret, toBytes("pw2"));
    finishJobs(bench.graph);
    CHECK(readFile(out).size() == 32);
}

void testChaCha()
{
    // RFC 8439, mục 2.8.2.
    const Bytes plain = toBytes("Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the "
                                "future, sunscreen would be it.");
    const Bytes key = unhex("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f");
    const Bytes nonce = unhex("070000004041424344454647");
    const Bytes aad = unhex("50515253c0c1c2c3c4c5c6c7");
    const auto encrypt = [](const std::vector<Bytes>& in) { return run(std::make_unique<ChaChaEncryptNode>(), in); };
    const auto decrypt = [](const std::vector<Bytes>& in) { return run(std::make_unique<ChaChaDecryptNode>(), in); };
    const Run sealed = encrypt({plain, key, nonce, aad});
    CHECK(hex(sealed.out[0])
          == "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d63dbea45e8ca9671282fafb69da92728b1a71de0a"
             "9e060b2905d6a5b67ecd3b3692ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc3ff4def08e4b7a9d"
             "e576d26586cec64b6116");
    CHECK(hex(sealed.out[1]) == "1ae10b594f09e26a7e902ecbd0600691");

    for (const Bytes& data : {Bytes{}, Bytes{7}, Bytes(1000, 0x5a)}) {
        for (const Bytes& extra : {Bytes{}, aad}) {
            const Run e = encrypt({data, key, nonce, extra});
            CHECK(e.error.empty() && e.out[0].size() == data.size() && e.out[1].size() == 16);
            const Run d = decrypt({e.out[0], key, nonce, extra, e.out[1]});
            CHECK(d.error.empty() && d.out[0] == data);
        }
    }
    // Sai bất kỳ input nào cũng phải báo lỗi và không lộ dữ liệu.
    const std::vector<Bytes> good = {sealed.out[0], key, nonce, aad, sealed.out[1]};
    CHECK(decrypt(good).out[0] == plain);
    for (std::size_t i = 0; i < good.size(); ++i) {
        std::vector<Bytes> bad = good;
        bad[i][0] ^= 1;
        CHECK(decrypt(bad).error.starts_with("Authentication failed") && decrypt(bad).out[0].empty());
    }
    CHECK(encrypt({plain, Bytes(16), nonce}).error == "Key must be 32 bytes, got 16");
    CHECK(encrypt({plain, key, Bytes(8)}).error == "Nonce must be 12 bytes, got 8");
    CHECK(decrypt({plain, key, nonce, {}, Bytes(4)}).error == "Tag must be 16 bytes, got 4");
    CHECK(encrypt({}).error.empty());  // node vừa thêm thì chưa báo lỗi
}

void testPad()
{
    enum { Pkcs7, Iso7816, Zero };
    const auto pad = [](const Bytes& data, const char* block, int scheme) {
        return run(std::make_unique<PadNode>(), {data, toBytes(block)}, {scheme});
    };
    const auto unpad = [](const Bytes& data, const char* block, int scheme) {
        return run(std::make_unique<UnpadNode>(), {data, toBytes(block)}, {scheme});
    };
    CHECK(hex(pad({1, 2, 3}, "8", Pkcs7).out[0]) == "0102030505050505");
    CHECK(hex(pad({1, 2, 3}, "8", Iso7816).out[0]) == "0102038000000000");
    CHECK(hex(pad({1, 2, 3}, "8", Zero).out[0]) == "0102030000000000");
    CHECK(hex(pad({1, 2}, "2", Pkcs7).out[0]) == "01020202" && hex(pad({1, 2}, "2", Iso7816).out[0]) == "01028000");
    CHECK(hex(pad({1, 2}, "2", Zero).out[0]) == "0102");

    for (const int scheme : {Pkcs7, Iso7816, Zero})
        for (const char* block : {"1", "8", "16", "255"})
            for (std::size_t size = 1; size < 40; ++size) {
                const Bytes data(size, 0x80);  // byte dễ nhầm với phần đệm ISO
                const Run padded = pad(data, block, scheme);
                CHECK(padded.error.empty() && padded.out[0].size() % static_cast<std::size_t>(std::stoi(block)) == 0);
                CHECK(unpad(padded.out[0], block, scheme).out[0] == data);
            }

    // Đệm của Pad khớp với đệm mà AES-CBC tự thêm.
    const Bytes key(16, 1);
    const Bytes text = toBytes("hello");
    CHECK(aes(true, "CBC", text, key, key).data
          == aes(true, "CBC", pad(text, "16", Pkcs7).out[0], key, key, {}, {}, false).data);

    CHECK(unpad(unhex("0102030405060700"), "8", Pkcs7).error == "Bad PKCS#7 padding");
    CHECK(unpad(unhex("0102030405060302"), "8", Pkcs7).error == "Bad PKCS#7 padding");
    CHECK(unpad(unhex("0909090909090909"), "8", Pkcs7).error == "Bad PKCS#7 padding");
    CHECK(unpad(unhex("0102030405060000"), "8", Iso7816).error == "Bad ISO 7816-4 padding");
    CHECK(unpad(unhex("80000000"), "2", Iso7816).error == "Bad ISO 7816-4 padding");
    CHECK(unpad(Bytes(4), "4", Zero).out[0] == Bytes(1));  // Zero chỉ thêm tối đa block - 1 byte
    CHECK(unpad({1, 2, 3}, "2", Pkcs7).error == "Data must be a multiple of 2 bytes, got 3");
    CHECK(pad({1}, "256", Pkcs7).error == "Block size must be 1 to 255" && pad({1}, "256", Zero).error.empty());
    CHECK(!pad({1}, "0", Zero).error.empty() && !pad({1}, "", Pkcs7).error.empty() && !pad({1}, "x", Pkcs7).error.empty());
    CHECK(pad({}, "16", Pkcs7).error.empty() && pad({}, "16", Pkcs7).out[0].empty());  // chưa nhập gì

    Bench bench;
    const NodeId source = bench.add("Hex");
    const NodeId padder = bench.add("Pad");
    const NodeId back = bench.add("Unpad");
    CHECK(bench.graph.connect(source, 0, padder, 0) && bench.graph.connect(padder, 0, back, 0));
    evaluate(bench.graph);  // dữ liệu rỗng từ dây: thêm nguyên một khối
    CHECK(bench.graph.find(padder)->outputValue(0) == Bytes(16, 16) && bench.graph.find(back)->error().empty());
    bench.graph.find(source)->setLocal(0, {5});
    evaluate(bench.graph);
    CHECK(bench.graph.find(back)->outputValue(0) == Bytes{5});
}

void testLength()
{
    enum { AsBytes, AsText };
    enum { CountBytes, CountCharacters };
    const auto length = [](const Bytes& data, int as, int count) {
        const Run r = run(std::make_unique<LengthNode>(), {data}, {as, count});
        CHECK(r.error.empty());
        return toString(r.out[0]);
    };
    const Bytes text = toBytes("Xin chào 👋");  // à là 2 byte, 👋 là 4 byte
    CHECK(length(text, AsText, CountBytes) == "14" && length(text, AsText, CountCharacters) == "10");
    CHECK(length(text, AsBytes, CountCharacters) == "14");  // Count đang ẩn thì đếm byte
    CHECK(length(unhex("00ff10"), AsBytes, CountBytes) == "3");
    CHECK(length({}, AsText, CountBytes).empty());

    // Nối dây: dữ liệu rỗng là 0, và kết quả là số dùng được ở node khác.
    Bench bench;
    const NodeId source = bench.add("Text");
    const NodeId count = bench.add("Length");
    const NodeId bytes = bench.add("Number to Bytes");
    CHECK(bench.graph.connect(source, 0, count, 0) && bench.graph.connect(count, 0, bytes, 0));
    evaluate(bench.graph);
    CHECK(toString(bench.graph.find(count)->outputValue(0)) == "0");
    bench.graph.find(source)->setLocal(0, text);
    bench.graph.find(count)->setChoice(1, CountCharacters);
    evaluate(bench.graph);
    CHECK(hex(bench.graph.find(bytes)->outputValue(0)) == "0a000000");
    CHECK(bench.graph.find(count)->status().empty());
    bench.graph.find(source)->setLocal(0, {'a', 0xff});
    evaluate(bench.graph);
    CHECK(!bench.graph.find(count)->status().empty());  // nhắc dữ liệu không phải UTF-8
}

void testUnpack()
{
    Graph graph;
    const NodeId id = add<UnpackNode>(graph);
    Node& node = *graph.find(id);
    const auto shown = [&] {
        std::string names;
        for (const OutputPort& output : node.outputs())
            if (output.visible)
                names += output.shownName() + (output.type == ValueType::Number ? "# " : " ");
        return names;
    };
    const auto unpack = [&](const char* layout) {
        node.setLocal(1, toBytes(layout));
        evaluate(graph);
        return node.error();
    };
    evaluate(graph);
    CHECK(shown() == "first rest " && node.error().empty() && node.status() == "Enter data");

    const Bytes data{'P', 'K', 3, 0, 9, 8, 7, 1, 2, 0xAA, 0xBB};
    node.setLocal(0, data);
    CHECK(unpack("magic: 2\nsize: u16le\n\n body : size \nextra: *\ntag: 2").empty());
    CHECK(shown() == "magic size# body extra tag ");
    CHECK(node.outputValue(0) == toBytes("PK") && node.outputValue(1) == toBytes("3"));
    CHECK((node.outputValue(2) == Bytes{9, 8, 7}) && (node.outputValue(3) == Bytes{1, 2}));
    CHECK((node.outputValue(4) == Bytes{0xAA, 0xBB}));
    CHECK(unpack("a: 7\nn: I32BE").empty() && node.outputValue(1) == toBytes("16951995"));
    CHECK(unpack("a: 9\nn: i16le").empty() && node.outputValue(1) == toBytes("-17494"));
    CHECK(unpack("a: 10\nn: u8").empty() && node.outputValue(1) == toBytes("187"));
    CHECK(unpack("a: 0\nb: *\nc: 11").empty() && node.outputValue(0).empty() && node.outputValue(1).empty());

    // Lỗi cú pháp: ghi rõ dòng, port cũ còn nguyên.
    CHECK(unpack("x: 1\ny: *").empty());
    for (const auto& [layout, message] : {std::pair{"x: 1\ny", "Layout line 2: expected name: size"},
                                          {"x:", "Layout line 1: missing size"},
                                          {": 4", "Layout line 1: missing name"},
                                          {"x: 1\n\nx: 2", "Layout line 3: \"x\" is used twice"},
                                          {"x: *\ny: *", "Layout line 2: only one field can use *"},
                                          {"x: -1", "Layout line 1: size must be 0 or more"},
                                          {"x: u24le", "Layout line 1: unknown size \"u24le\""},
                                          {"x: 1\ny: x", "Layout line 2: \"x\" is not a number field"},
                                          {"y: n\nn: u8", "Layout line 1: unknown size \"n\""},
                                          {"r: *\nn: u8\ny: n", "Layout line 3: \"n\" must come before *"}})
        CHECK(unpack(layout) == message && shown() == "x y " && node.outputState(0) == OutputState::Waiting);
    std::string many;
    for (int i = 0; i < 17; ++i)
        many += "f" + std::to_string(i) + ": 0\n";
    CHECK(unpack(many.c_str()) == "Layout line 17: at most 16 fields");
    CHECK(unpack(" \n").empty() && node.status() == "Enter a layout" && shown() == "x y ");

    // Dữ liệu không khớp layout: không output nào có giá trị.
    CHECK(unpack("x: 4") == "7 bytes left over; add a field with *" && node.outputValue(0).empty());
    CHECK(unpack("x: 9\ny: 3") == "y: needs 3 bytes, only 2 left");
    CHECK(unpack("x: 9\nr: *\ny: 3") == "y: needs 3 bytes, only 2 left");
    CHECK(unpack("x: 10\nn: u8\ny: n") == "y: n is 187, data has 11 bytes");
    CHECK(unpack("x: 9\nn: i16le\ny: n") == "y: n is -17494, data has 11 bytes");
    node.setLocal(0, Bytes(8, 0xff));
    CHECK(unpack("n: u64be\ny: n") == "y: n is 18446744073709551615, data has 8 bytes");
}

// Đổi layout: dây đi theo tên trường, và node phía sau không bao giờ nhận nhầm trường.
void testUnpackWires()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId id = bench.add("Unpack");
    const NodeId a = bench.add("Hex");
    const NodeId b = bench.add("Hex");
    const NodeId number = bench.add("Number to Bytes");
    const auto layout = [&](const char* text) {
        graph.find(id)->setLocal(1, toBytes(text));
        bench.record();
    };
    const auto value = [&](NodeId node) { return graph.find(node)->outputValue(0); };
    graph.find(id)->setLocal(0, {1, 2, 3, 4});
    layout("n: u8\na: 1\nb: *");
    CHECK(graph.connect(id, 0, number, 0) && graph.connect(id, 1, a, 0) && graph.connect(id, 2, b, 0));
    bench.record();
    CHECK((value(a) == Bytes{2}) && (value(b) == Bytes{3, 4}) && (value(number) == Bytes{1, 0, 0, 0}));

    layout("b: 1\nx: 1\nn: u8\na: *");  // chèn và đảo thứ tự
    CHECK((value(a) == Bytes{4}) && (value(b) == Bytes{1}) && (value(number) == Bytes{3, 0, 0, 0}));
    layout("b: 1\nx: 1\nn: u8\nrenamed: *");
    CHECK(graph.links().size() == 3 && (value(a) == Bytes{4}));
    layout("b: 1\nx: 1\nn: u8\nrenamed");  // gõ dở
    CHECK(graph.links().size() == 3 && graph.find(a)->waiting());
    layout("b: 1\nn: 1\nrenamed: *");  // n không còn là số: dây vào port number ngắt
    CHECK(graph.links().size() == 2 && graph.linkTo(number, 0) == nullptr && (value(b) == Bytes{1}));
    layout("b: 4");
    CHECK(graph.links().size() == 1 && value(a).empty() && (value(b) == Bytes{1, 2, 3, 4}));

    for (int i = 0; i < 2; ++i)
        bench.undo();
    CHECK(graph.links().size() == 3 && graph.find(a)->waiting());
    bench.undo();
    CHECK(graph.links().size() == 3 && (value(a) == Bytes{4}) && (value(number) == Bytes{3, 0, 0, 0}));
    for (int i = 0; i < 3; ++i)
        bench.redo();
    CHECK(graph.links().size() == 1 && (value(b) == Bytes{1, 2, 3, 4}));

    // Xóa node rồi undo, và nạp lại từ file: port có sẵn trước khi nối dây, kể cả khi layout đến từ dây.
    const NodeId source = bench.add("Text");
    graph.find(source)->setLocal(0, toBytes("b: 2\nn: u16be"));
    CHECK(graph.connect(source, 0, id, 1));
    bench.record();
    CHECK(graph.connect(id, 1, number, 0));
    bench.record();
    CHECK((value(number) == Bytes{4, 3, 0, 0}));
    bench.remove(id);
    bench.record();
    bench.undo();
    CHECK(graph.links().size() == 3 && (value(number) == Bytes{4, 3, 0, 0}) && (value(b) == Bytes{1, 2}));

    Project project;
    project.graph = std::move(bench.graph);
    project.nodes = bench.placed;
    Project loaded = importProject(exportProject(project, builtinNodes()), builtinNodes());
    CHECK(loaded.graph.links().size() == 3);
    evaluate(loaded.graph);
    CHECK((loaded.graph.nodes().at(loaded.nodes[2].id)->outputValue(0) == Bytes{4, 3, 0, 0}));
}

void testPack()
{
    Graph graph;
    const NodeId id = add<PackNode>(graph);
    Node& node = *graph.find(id);
    const auto shown = [&] {
        std::string names;
        for (const InputPort& input : node.inputs())
            if (input.visible)
                names += input.shownName() + (input.type == ValueType::Number ? "# " : " ");
        return names;
    };
    const auto pack = [&](const char* layout, const std::map<std::string, Bytes>& values) {
        node.setLocal(0, toBytes(layout));
        evaluate(graph);
        for (int i = 1; i < static_cast<int>(node.inputs().size()); ++i)
            if (const auto it = values.find(node.inputs()[i].label); it != values.end())
                node.setLocal(i, it->second);
        evaluate(graph);
        return node.error();
    };
    evaluate(graph);
    CHECK(shown() == "layout body " && node.error().empty() && node.status() == "Enter data");
    CHECK(node.outputState(0) == OutputState::Waiting);

    CHECK(pack("magic: 2\nver: u8\nsize: u16be\nbody: size\ntail: *", {{"magic", toBytes("PK")}, {"body", {7, 8, 9}}}).empty());
    CHECK(shown() == "layout magic ver# body tail " && node.status() == "Enter ver");
    CHECK(pack("magic: 2\nver: u8\nsize: u16be\nbody: size\ntail: *", {{"ver", toBytes("5")}, {"tail", {1}}}).empty());
    CHECK(hex(node.outputValue(0)) == "504b05000307080901");

    // Đổi layout: giá trị đã nhập đi theo tên; đổi sang kiểu khác thì bỏ.
    CHECK(pack("tail: *\nmagic: 2\nver: i16le", {}).empty() && hex(node.outputValue(0)) == "01504b0500");
    CHECK(pack("tail: *\nMAGIC: 2\nver: i16le", {}).empty() && hex(node.outputValue(0)) == "01504b0500");
    CHECK(pack("tail: *\nMAGIC: 2\nver: 1", {}).empty() && node.status() == "Enter ver");
    CHECK(pack("tail: *\nMAGIC: 2\nver", {}).find("line 3") != std::string::npos && shown() == "layout tail MAGIC ver ");
    CHECK(pack("a: 0\nb: *", {{"b", {4}}}).empty() && hex(node.outputValue(0)) == "04");

    CHECK(pack("a: 2", {{"a", {1, 2, 3}}}) == "a: needs 2 bytes, have 3" && node.outputValue(0).empty());
    CHECK(pack("a: u8", {{"a", toBytes("256")}}) == "a: 256 does not fit in U8");
    CHECK(pack("a: u8", {{"a", toBytes("x")}}) == "a: Number must be a whole number");
    CHECK(pack("n: u8\na: n", {{"a", Bytes(256)}}) == "n: 256 does not fit in U8");
    CHECK(pack("n: u8\na: n\nb: n", {{"a", {1}}, {"b", {2, 3}}}) == "n is the size of a (1) and b (2): they must be equal");
    CHECK(pack("n: u8\na: n\nb: n", {{"a", {1, 4}}}).empty() && hex(node.outputValue(0)) == "0201040203");
    CHECK(pack(" ", {}).empty() && node.status() == "Enter a layout" && shown() == "layout a b ");
}

// Dây theo trường khi đổi layout, undo, lưu và nạp; và Unpack đọc lại đúng những gì Pack ghi.
void testPackWires()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId id = bench.add("Pack");
    const NodeId a = bench.add("Hex");
    const NodeId b = bench.add("Hex");
    const NodeId number = bench.add("Length");
    const NodeId view = bench.add("Hex");
    graph.find(a)->setLocal(0, {0xa1, 0xa2});
    graph.find(b)->setLocal(0, {0xb1});
    graph.find(number)->setLocal(0, toBytes("12345"));
    const auto layout = [&](const char* text) {
        graph.find(id)->setLocal(0, toBytes(text));
        bench.record();
        return hex(graph.find(view)->outputValue(0));
    };
    layout("n: u8\na: 2\nb: *");
    CHECK(graph.connect(number, 0, id, 1) && graph.connect(a, 0, id, 2) && graph.connect(b, 0, id, 3));
    CHECK(graph.connect(id, 0, view, 0));
    bench.record();
    CHECK(hex(graph.find(view)->outputValue(0)) == "05a1a2b1");
    CHECK(layout("b: 1\nn: u16be\na: *") == "b10005a1a2");
    CHECK(layout("b: 1\nn: u16be\nrenamed: *") == "b10005a1a2" && graph.links().size() == 4);
    CHECK(layout("b: 1\nn: 2\nrenamed: *").empty() && graph.links().size() == 4);  // number vào bytes vẫn hợp
    CHECK(graph.find(id)->error() == "n: needs 2 bytes, have 1");
    CHECK(layout("b: u8\nrenamed: *").empty() && graph.links().size() == 2);  // bytes vào number thì ngắt
    bench.undo();
    bench.undo();
    CHECK(hex(graph.find(view)->outputValue(0)) == "b10005a1a2" && graph.links().size() == 4);

    // Node phía trước đang lỗi thì vẫn đổi được layout.
    const NodeId bad = bench.add("Decode");
    graph.find(bad)->setLocal(0, toBytes("!"));
    CHECK(graph.connect(bad, 0, id, 1));
    bench.record();
    CHECK(graph.find(id)->waiting());
    CHECK(layout("n: u8\nb: *\na: 2").empty() && graph.find(id)->waiting() && graph.linkTo(id, 2)->from == bad);
    CHECK(graph.linkTo(id, 1)->from == number);
    graph.find(bad)->setLocal(0, toBytes("AAAA"));
    bench.record();
    CHECK(hex(graph.find(view)->outputValue(0)) == "05000000a1a2");

    Project project;
    project.graph = std::move(bench.graph);
    project.nodes = bench.placed;
    project.graph.find(id)->setLocal(1, toBytes("77"));  // giá trị nằm dưới dây, kiểu number
    const std::string saved = exportProject(project, builtinNodes());
    Project loaded = importProject(saved, builtinNodes());
    evaluate(project.graph);
    evaluate(loaded.graph);
    const auto dataOf = [](Graph& g, NodeId n) { return g.find(n)->outputValue(0); };
    CHECK(loaded.graph.links().size() == project.graph.links().size());
    CHECK(dataOf(loaded.graph, loaded.nodes[0].id) == dataOf(project.graph, id) && !dataOf(project.graph, id).empty());
    CHECK(loaded.graph.find(loaded.nodes[0].id)->inputs()[1].local == toBytes("77"));

    // Ngẫu nhiên: ghép rồi tách phải ra đúng dữ liệu ban đầu.
    std::mt19937 random(26);
    const auto pick = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
    for (int round = 0; round < 200; ++round) {
        Graph g;
        const NodeId packer = add<PackNode>(g);
        const NodeId unpacker = add<UnpackNode>(g);
        std::string text;
        std::vector<Bytes> values;
        std::string sizeField;
        bool rest = false;
        const int count = 1 + pick(10);
        for (int i = 0; i < count; ++i) {
            const std::string name = "f" + std::to_string(i);
            Bytes value(static_cast<std::size_t>(1 + pick(20)));
            for (std::uint8_t& byte : value)
                byte = static_cast<std::uint8_t>(random());
            const int kind = pick(4);
            if (kind == 0 && !rest) {
                text += name + ": *\n";
                rest = true;
            } else if (kind == 1 && !sizeField.empty()) {
                text += name + ": " + sizeField + "\n";
                sizeField.clear();
            } else if (kind == 2 && sizeField.empty() && !rest && i + 1 < count) {
                constexpr const char* types[] = {"u8", "i8", "u16le", "u16be", "u32le", "i64be"};
                text += name + ": " + types[pick(6)] + "\n";
                sizeField = name;
                value = toBytes(std::to_string(pick(100)));  // dùng nếu không trường nào lấy nó làm kích thước
            } else {
                text += name + ": " + std::to_string(value.size()) + "\n";
            }
            values.push_back(value);
        }
        g.find(packer)->setLocal(0, toBytes(text));
        g.find(unpacker)->setLocal(1, toBytes(text));
        evaluate(g);
        for (int i = 0; i < count; ++i)
            if (g.find(packer)->inputs()[i + 1].visible)
                g.find(packer)->setLocal(i + 1, values[static_cast<std::size_t>(i)]);
        CHECK(g.connect(packer, 0, unpacker, 0));
        evaluate(g);
        CHECK(g.find(packer)->error().empty() && g.find(unpacker)->error().empty());
        for (int i = 0; i < count; ++i)
            if (g.find(packer)->inputs()[i + 1].visible)
                CHECK(g.find(unpacker)->outputValue(i) == values[static_cast<std::size_t>(i)]);
    }
}

// Gom Hash và HMAC thành nhóm: port, kiểu, tên, giá trị nhập ở khung, tách ra.
void testGroup()
{
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const NodeId text = bench.add("Text");
    const NodeId hash = bench.add("Hash", 300);
    const NodeId compare = bench.add("Compare", 600);
    const NodeId branch = bench.add("Branch", 900);
    graph.find(text)->setLocal(0, toBytes("abc"));
    CHECK(graph.connect(text, 0, hash, 0) && graph.connect(hash, 0, compare, 0) && graph.connect(text, 0, compare, 1));
    CHECK(graph.connect(compare, 0, branch, 0) && graph.connect(text, 0, branch, 1));
    bench.record();
    const std::vector<Link> before = graph.links();
    const Bytes digest = graph.find(hash)->outputValue(0);

    // text -> hash -> compare: gom text và compare thì dây ra khỏi nhóm rồi quay lại.
    CHECK(!makeGroup(graph, bench.placed, {text, compare}, types).error.empty() && bench.placed.size() == 4);
    CHECK(!makeGroup(graph, bench.placed, {}, types).error.empty());

    const NodeId group = makeGroup(graph, bench.placed, {hash, compare}, types).id;
    const NodeId in = endOf(graph, bench.placed, group, GroupRole::Inputs);
    const NodeId out = endOf(graph, bench.placed, group, GroupRole::Outputs);
    const auto value = [&](NodeId id, int port) { return graph.find(id)->outputValue(port); };
    bench.record();
    CHECK(withContents(bench.placed, {group}) == std::set<NodeId>({group, in, out, hash, compare}));
    CHECK(graph.find(in)->stored() == Bytes({0}) && graph.find(in)->inputs()[0].type == ValueType::Bytes);
    CHECK(graph.find(in)->inputs()[0].shownName() == "data" && graph.find(out)->outputs()[0].shownName() == "result");
    CHECK(graph.find(out)->outputs()[0].type == ValueType::Bool && boolText(value(out, 0)) == "false");
    CHECK(value(hash, 0) == digest && graph.links().size() == 7);
    CHECK(boxOf(graph, bench.placed, in, true) == group && boxOf(graph, bench.placed, in, false) == in);
    CHECK(boxOf(graph, bench.placed, out, false) == group && boxOf(graph, bench.placed, text, false) == text);

    // Không nối thì nhập được ở khung; để trống thì node bên trong chờ.
    graph.disconnect(in, 0);
    evaluate(graph);
    CHECK(graph.find(hash)->waiting() && graph.find(branch)->waiting());
    graph.find(in)->setLocal(0, toBytes("abc"));
    evaluate(graph);
    CHECK(value(hash, 0) == digest && !graph.find(branch)->waiting());

    // Kiểu port theo dây bên trong; chưa nối vào đâu thì chưa có kiểu.
    CHECK(addPort(*graph.find(in)) && graph.find(in)->inputs()[1].visible);
    const NodeId logic = bench.add("Branch");
    bench.placed.back().group = group;
    CHECK(graph.find(in)->inputs()[1].type == ValueType::None);
    CHECK(graph.connect(in, 1, logic, 0) && graph.find(in)->inputs()[1].type == ValueType::Bool);
    CHECK(!graph.canConnect(text, 0, in, 1));
    graph.disconnect(logic, 0);
    CHECK(graph.find(in)->inputs()[1].type == ValueType::None);
    removePort(*graph.find(in), 1);
    CHECK(!graph.find(in)->inputs()[1].visible);
    bench.remove(logic);

    graph.find(in)->setInputLabel(0, "message");
    CHECK(graph.find(in)->outputs()[0].label == "message");
    graph.find(group)->setName("Check hash");
    CHECK(graph.find(group)->label() == "Check hash");
    bench.record();
    bench.undo();
    CHECK(graph.find(group)->label() == "Group" && graph.find(in)->inputs()[0].shownName() == "data");
    bench.undo();
    CHECK(bench.placed.size() == 4 && graph.links().size() == 5 && value(hash, 0) == digest);
    bench.redo();
    bench.redo();
    CHECK(graph.find(group)->label() == "Check hash" && value(hash, 0) == digest);

    // Tách nhóm: giá trị nhập ở khung chuyển vào node bên trong.
    const std::set<NodeId> freed = ungroup(graph, bench.placed, group);
    evaluate(graph);
    CHECK(freed == std::set<NodeId>({hash, compare}) && bench.placed.size() == 4 && value(hash, 0) == digest);
    CHECK(graph.links().size() == before.size() - 2);  // hai dây từ text đã ngắt ở trên
}

// Port nối vào cả text lẫn bool là port bool, kể cả qua nhóm lồng nhau.
void testGroupTypes()
{
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const NodeId compare = bench.add("Compare");
    const NodeId text = bench.add("Text");
    const NodeId logic = bench.add("Branch");
    graph.find(compare)->setLocal(0, {1});
    graph.find(compare)->setLocal(1, {1});
    CHECK(graph.connect(compare, 0, text, 0) && graph.connect(compare, 0, logic, 0));
    const NodeId inner = makeGroup(graph, bench.placed, {logic}, types).id;
    const NodeId outer = makeGroup(graph, bench.placed, {inner, text}, types).id;
    const NodeId in = endOf(graph, bench.placed, outer, GroupRole::Inputs);
    CHECK(graph.find(in)->stored().size() == 2);  // khác kiểu thì mỗi kiểu một port
    // Gộp tay hai dây vào một port.
    const int port = graph.find(in)->inputs()[0].type == ValueType::Bool ? 0 : 1;
    CHECK(graph.connect(in, port, text, 0));
    evaluate(graph);
    CHECK(graph.find(in)->inputs()[port].type == ValueType::Bool);
    CHECK(graph.find(text)->inputValue(0) == toBytes("true") && boolText(graph.find(logic)->inputValue(0)) == "true");

    // Đổi nguồn của port ra sang kiểu khác: dây ngoài không còn hợp thì ngắt.
    const NodeId out = endOf(graph, bench.placed, inner, GroupRole::Outputs);
    CHECK(addPort(*graph.find(out)));
    const NodeId wait = bench.add("Branch");
    const NodeId flag = bench.add("Check");
    bench.placed.back().group = inner;
    CHECK(graph.connect(flag, 0, out, 0) && graph.connect(out, 0, wait, 0));
    evaluate(graph);
    const NodeId random = bench.add("Random");
    CHECK(graph.connect(random, 0, out, 0));
    evaluate(graph);
    CHECK(graph.find(out)->outputs()[0].type == ValueType::Bytes && graph.linkTo(wait, 0) == nullptr);
    for (int i = 0; i < 15; ++i)
        CHECK(addPort(*graph.find(out)));
    CHECK(!addPort(*graph.find(out)));
}

// Cổng nối với cổng, với node cần đúng một kiểu, và tự chọn kiểu khi chưa nối.
void testSharedValues()
{
    Graph graph;
    const NodeId hex = add<HexNode>(graph), text = add<TextNode>(graph), check = add<CheckNode>(graph);
    const NodeId branch = add<BranchNode>(graph), last = add<HexNode>(graph), length = add<LengthNode>(graph);
    CHECK(graph.connect(hex, 0, text, 0) && graph.connect(text, 0, check, 0) && graph.connect(check, 0, branch, 0));
    CHECK(graph.connect(text, 0, branch, 1) && graph.connect(branch, 0, last, 0) && graph.connect(last, 0, length, 0));
    graph.find(hex)->setLocal(0, toBytes("data"));
    graph.find(check)->setChoice(0, 1);
    graph.find(check)->setLocal(1, toBytes("at"));
    evaluate(graph);
    // Mọi node trên đường đi giữ cùng một bản dữ liệu.
    const SharedBytes first = graph.find(hex)->sharedOutput(0);
    CHECK(toString(*first) == "data" && graph.find(text)->sharedOutput(0) == first && graph.find(branch)->sharedOutput(0) == first);
    CHECK(graph.find(last)->sharedInput(0) == first && graph.find(branch)->outputValue(1).empty());

    // Bản cũ không đổi khi nguồn đổi, và không ai nhận lại dữ liệu của nhánh vừa tắt.
    graph.find(hex)->setLocal(0, toBytes("other"));
    evaluate(graph);
    CHECK(toString(*first) == "data" && toString(graph.find(text)->outputValue(0)) == "other");
    CHECK(graph.find(branch)->outputValue(0).empty() && toString(graph.find(branch)->outputValue(1)) == "other");
    CHECK(graph.find(last)->inactive() && graph.find(last)->outputValue(0).empty());

    // Tính lại mà ra đúng dữ liệu cũ thì revision không tăng.
    const unsigned revision = graph.find(text)->revision();
    graph.find(hex)->setLocal(0, toBytes("other"));
    evaluate(graph);
    CHECK(graph.find(text)->revision() == revision);

    CHECK(isUtf8(toBytes("ti\u1EBFng Vi\u1EC7t")) && isUtf8({}) && !isUtf8({0xC3}) && !isUtf8({'a', 0, 'b'}) && !isUtf8({0xED, 0xA0, 0x80}));
}

void testLongData()
{
    const auto settle = [](Graph& graph) {
        for (bool busy = true; busy;) {
            evaluate(graph);
            busy = std::any_of(graph.nodes().begin(), graph.nodes().end(), [](const auto& n) { return n.second->busy(); });
        }
    };
    Bytes data(20'000'000);
    for (std::size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<std::uint8_t>(i * 31 + (i >> 9));

    // Dữ liệu dài đi qua nhiều node, mã hóa rồi giải mã, ra đúng như cũ.
    Graph graph;
    const NodeId hex = add<HexNode>(graph), encode = add<EncodeNode>(graph), decode = add<DecodeNode>(graph);
    const NodeId gate = graph.add(std::make_unique<GateNode>(Gate::Not)), back = graph.add(std::make_unique<GateNode>(Gate::Not));
    const NodeId analyze = add<AnalyzeNode>(graph), compare = add<CompareNode>(graph), hash = add<HashNode>(graph);
    CHECK(graph.connect(hex, 0, encode, 0) && graph.connect(encode, 0, decode, 0) && graph.connect(decode, 0, gate, 0));
    CHECK(graph.connect(gate, 0, back, 0) && graph.connect(back, 0, analyze, 0) && graph.connect(back, 0, compare, 0));
    CHECK(graph.connect(hex, 0, compare, 1) && graph.connect(back, 0, hash, 0));
    graph.find(hex)->setLocal(0, data);
    evaluate(graph);
    CHECK(graph.find(encode)->busy() && graph.find(encode)->outputState(0) == OutputState::Waiting && graph.find(decode)->waiting());
    settle(graph);
    CHECK(graph.find(back)->outputValue(0) == data && graph.find(compare)->outputValue(0) == boolBytes(true));
    const auto& counts = graph.find(analyze)->byteCounts();
    CHECK(std::accumulate(counts.begin(), counts.end(), std::size_t{0}) == data.size());
    unsigned char digest[32];
    SHA256(data.data(), data.size(), digest);
    CHECK(graph.find(hash)->outputValue(0) == Bytes(digest, digest + 32));

    // Đổi dữ liệu khi đang tính: chỉ kết quả của dữ liệu mới được nhận.
    data[0] ^= 1;
    graph.find(hex)->setLocal(0, data);
    evaluate(graph);
    graph.find(hex)->setLocal(0, toBytes("abc"));
    settle(graph);
    CHECK(toString(graph.find(encode)->outputValue(0)) == "YWJj" && graph.find(back)->outputValue(0) == toBytes("abc"));

    // Lỗi của bản song sinh cũng được báo, và xóa node đang tính thì không sao.
    graph.disconnect(decode, 0);
    data[5'000'000] = '!';
    std::fill(data.begin(), data.begin() + 5'000'000, std::uint8_t{'A'});
    graph.find(decode)->setLocal(0, data);
    settle(graph);
    CHECK(graph.find(decode)->error() == "Bad character '!' at position 5000001" && graph.find(gate)->waiting());
    graph.find(hex)->setLocal(0, data);
    evaluate(graph);
    CHECK(graph.find(encode)->busy());
    graph.remove(encode);
    settle(graph);
}

void testFittingPort()
{
    Graph graph;
    const NodeId text = add<TextNode>(graph);
    const NodeId hash = add<HashNode>(graph);
    const auto fit = [&](NodeId id, int port, bool fromInput, const char* name) {
        return graph.fittingPort(id, port, fromInput, builtinNodes()[static_cast<std::size_t>(typeNamed(name))].make());
    };
    const std::size_t nodes = graph.nodes().size();
    CHECK(fit(text, 0, false, "Hash") == 0 && fit(text, 0, false, "Note") == -1 && fit(text, 0, false, "Branch") >= 0);
    // Text không vào được port number. Bool ưu tiên port bool: của Branch là condition, không phải data.
    const NodeId compare = add<CompareNode>(graph);
    const int condition = fit(compare, 0, false, "Branch");
    CHECK(condition >= 0 && BranchNode().inputs()[condition].type == ValueType::Bool && fit(text, 0, false, "Math") == -1);
    CHECK(fit(compare, 0, false, "AND") == 0);
    // Đi từ input: input của Math là number nên chỉ nhận node có output number.
    CHECK(fit(hash, 0, true, "Hex") == 0 && fit(hash, 0, true, "Note") == -1);
    const NodeId math = add<MathNode>(graph);
    CHECK(fit(math, 0, true, "Hex") == -1 && fit(math, 0, true, "Find") == 1);
    CHECK(graph.nodes().size() == nodes + 2 && graph.links().empty());
    CHECK(graph.connect(text, 0, hash, 0) && add<TextNode>(graph) == math + 1);
}

void testWireGap()
{
    const std::vector<WirePoint> path = {{0, 0}, {10, 0}, {10, 10}};
    CHECK(wireGap(path, {5, 3}) == 3 && wireGap(path, {13, 14}) == 5 && wireGap(path, {-3, -4}) == 5 && wireGap(path, {10, 5}) == 0);
    CHECK(wireGap({{1, 1}, {1, 1}}, {4, 5}) == 5);
}

void testArrange()
{
    const auto overlaps = [](const std::vector<ArrangeNode>& nodes) {
        for (std::size_t i = 0; i < nodes.size(); ++i)
            for (std::size_t j = 0; j < i; ++j)
                if (nodes[i].x < nodes[j].x + nodes[j].width && nodes[j].x < nodes[i].x + nodes[i].width
                    && nodes[i].y < nodes[j].y + nodes[j].height && nodes[j].y < nodes[i].y + nodes[i].height)
                    return true;
        return false;
    };
    std::vector<ArrangeNode> none;
    arrange(none, {});
    std::vector<ArrangeNode> one = {{5, 7, 200, 100}};
    arrange(one, {});
    CHECK(one[0].x == 5 && one[0].y == 7);

    // Chuỗi ba node cùng cỡ: thẳng hàng, dây đi ngang.
    std::vector<ArrangeNode> chain = {{900, 40, 200, 100}, {100, 300, 200, 100}, {500, 20, 200, 100}};
    arrange(chain, {{0, 1, 40, 40}, {1, 2, 40, 40}});
    CHECK(chain[0].x == 100 && chain[0].x < chain[1].x && chain[1].x < chain[2].x);
    CHECK(std::abs(chain[0].y - chain[1].y) < 1 && std::abs(chain[1].y - chain[2].y) < 1 && std::abs(chain[0].y - 20) < 1);

    // Hai nguồn vào một node: nguồn đứng ngay trước, giữ thứ tự trên dưới. Dây dài không bị node ở giữa đè lên.
    std::vector<ArrangeNode> join = {{0, 0, 200, 100}, {0, 500, 200, 100}, {300, 0, 200, 100}, {600, 0, 200, 100}};
    arrange(join, {{0, 2, 40, 40}, {2, 3, 40, 40}, {0, 3, 60, 60}, {1, 3, 40, 80}});
    CHECK(join[1].x == join[2].x && join[1].y > join[2].y && !overlaps(join));

    // Sơ đồ ngẫu nhiên, kể cả có vòng: không chồng nhau, dây đi sang phải khi không có vòng, làm lại lần nữa vẫn đúng.
    std::mt19937 random(9);
    for (int round = 0; round < 300; ++round) {
        const int count = 1 + static_cast<int>(random() % 40);
        const bool loops = round % 3 == 0;
        std::vector<ArrangeNode> nodes;
        for (int i = 0; i < count; ++i)
            nodes.push_back({static_cast<float>(random() % 2000), static_cast<float>(random() % 2000), 200.0f + static_cast<float>(random() % 200), 60.0f + static_cast<float>(random() % 300)});
        std::vector<ArrangeLink> links;
        for (unsigned i = 0; i < random() % 60; ++i) {
            const int a = static_cast<int>(random() % static_cast<unsigned>(count));
            const int b = static_cast<int>(random() % static_cast<unsigned>(count));
            if (loops || a != b)
                links.push_back({loops ? a : std::min(a, b), loops ? b : std::max(a, b), 40, 40});
        }
        float left = nodes[0].x;
        float top = nodes[0].y;
        for (const ArrangeNode& node : nodes) {
            left = std::min(left, node.x);
            top = std::min(top, node.y);
        }
        for (int again = 0; again < 2; ++again) {
            arrange(nodes, links);
            CHECK(!overlaps(nodes));
            for (const ArrangeLink& l : links)
                CHECK(loops || nodes[static_cast<std::size_t>(l.from)].x < nodes[static_cast<std::size_t>(l.to)].x);
            const auto leftmost = std::min_element(nodes.begin(), nodes.end(), [](const auto& a, const auto& b) { return a.x < b.x; });
            const auto highest = std::min_element(nodes.begin(), nodes.end(), [](const auto& a, const auto& b) { return a.y < b.y; });
            CHECK(leftmost->x == left && std::abs(highest->y - top) < 0.5f);
        }
    }
    // Sơ đồ lớn vẫn nhanh.
    std::vector<ArrangeNode> many(2000, {0, 0, 200, 100});
    std::vector<ArrangeLink> chainLinks;
    for (int i = 0; i + 40 < 2000; ++i)
        chainLinks.push_back({i, i + 40, 40, 40});
    const auto start = std::chrono::steady_clock::now();
    arrange(many, chainLinks);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (seconds > 0.5)
        std::printf("arrange 2000 nodes: %.2f s\n", seconds);
}

void testPurpose()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId random = bench.add("Random");
    const NodeId aes = bench.add("AES Encrypt");
    const NodeId hash = bench.add("Hash");
    const NodeId hmac = bench.add("HMAC");
    const auto portOf = [&](NodeId id, const std::string& name) {
        const auto& inputs = graph.find(id)->inputs();
        return static_cast<int>(std::find_if(inputs.begin(), inputs.end(), [&](const InputPort& i) { return i.name == name; }) - inputs.begin());
    };
    const int key = portOf(aes, "key");
    CHECK(purposeOf(graph, random).empty());
    CHECK(graph.connect(random, 0, aes, key) && purposeOf(graph, random) == "key");
    CHECK(graph.connect(random, 0, hmac, portOf(hmac, "key")) && purposeOf(graph, random) == "key");
    CHECK(graph.connect(random, 0, aes, portOf(aes, "iv")) && purposeOf(graph, random).empty());
    graph.disconnect(aes, portOf(aes, "iv"));
    CHECK(graph.connect(random, 0, hash, 0) && purposeOf(graph, random).empty());
    graph.disconnect(hash, 0);
    CHECK(purposeOf(graph, aes).empty());

    // Port có tên chung chung thì không nói lên điều gì; người dùng đặt tên thì có.
    const NodeId text = bench.add("Text");
    const NodeId concat = bench.add("Concat");
    CHECK(graph.connect(text, 0, concat, 0) && purposeOf(graph, text).empty());
    graph.find(concat)->setInputLabel(0, "header");
    CHECK(purposeOf(graph, text) == "header");
    // Text nhận dữ liệu từ dây thì không còn là nguồn.
    CHECK(graph.connect(random, 0, text, 0) && purposeOf(graph, text).empty());
    graph.disconnect(text, 0);

    // Qua ranh giới nhóm: tên port bên trong, hoặc tên người dùng đặt cho port của nhóm.
    graph.disconnect(hmac, portOf(hmac, "key"));
    const NodeId group = makeGroup(graph, bench.placed, {aes}, builtinNodes()).id;
    CHECK(group != 0);
    evaluate(graph);
    CHECK(purposeOf(graph, random) == "key");
    const auto link = std::find_if(graph.links().begin(), graph.links().end(), [&](const Link& l) { return l.from == random; });
    CHECK(link != graph.links().end());
    graph.find(link->to)->setInputLabel(link->toPort, "session key");
    CHECK(purposeOf(graph, random) == "session key");
}

void testNodeShape()
{
    Bench bench;
    const NodeId id = bench.add("Text");
    bench.record();
    bench.placed[0].shape = {350, true};
    bench.record();
    bench.undo();
    CHECK(bench.placed[0].shape == NodeShape{});
    bench.redo();
    CHECK((bench.placed[0].shape == NodeShape{350, true}));

    Project project;
    project.nodes.push_back({project.graph.add(builtinNodes()[static_cast<std::size_t>(bench.placed[0].type)].make()), bench.placed[0].type, 1, 2, 0, {350, true}});
    const std::string text = exportProject(project, builtinNodes());
    CHECK((importProject(text, builtinNodes()).nodes[0].shape == NodeShape{350, true}));
    nlohmann::json json = nlohmann::json::parse(text);
    json["nodes"][0]["width"] = 99999;
    CHECK(importProject(json.dump(), builtinNodes()).nodes[0].shape.width == maxNodeWidth);
    json["nodes"][0].erase("width");
    json["nodes"][0].erase("collapsed");
    CHECK(importProject(json.dump(), builtinNodes()).nodes[0].shape == NodeShape{});
    CHECK(bench.graph.find(id) != nullptr);
}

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

void testGateTypes()
{
    Graph graph;
    const auto gate = [&](Gate kind) { return graph.add(std::make_unique<GateNode>(kind)); };
    const auto type = [&](NodeId id) { return graph.find(id)->outputs()[0].type; };
    const NodeId first = gate(Gate::And), second = gate(Gate::Or), third = gate(Gate::Not);
    const NodeId branch = add<BranchNode>(graph);
    const NodeId compare = add<CompareNode>(graph);
    const NodeId bytes = add<HexNode>(graph);
    const NodeId number = add<LengthNode>(graph);

    // Nối từ cuối lên đầu: điều kiện của Branch làm cả chuỗi thành bool.
    CHECK(graph.connect(third, 0, branch, 0) && type(third) == ValueType::Bool);
    CHECK(graph.connect(second, 0, third, 0) && graph.connect(first, 0, second, 1));
    CHECK(type(first) == ValueType::Bool && type(second) == ValueType::Bool);
    evaluate(graph);
    CHECK(!graph.find(first)->choices()[0].visible && graph.links().size() == 3);
    CHECK(!graph.canConnect(bytes, 0, first, 0) && !graph.canConnect(number, 0, first, 0) && graph.connect(compare, 0, first, 0));
    graph.disconnect(first, 0);

    // Bỏ Branch thì nối được kiểu khác, và cả chuỗi đổi theo.
    graph.remove(branch);
    evaluate(graph);
    CHECK(graph.connect(number, 0, first, 0));
    CHECK(type(first) == ValueType::Number && type(second) == ValueType::Number && type(third) == ValueType::Number);
    // Node khác đang cho bytes vào giữa chuỗi thì không đổi được nữa.
    graph.disconnect(first, 0);
    CHECK(graph.connect(bytes, 0, second, 0));
    evaluate(graph);
    CHECK(type(first) == ValueType::Bytes && type(third) == ValueType::Bytes && !graph.canConnect(compare, 0, first, 0));
    graph.disconnect(second, 0);

    // Chưa nối gì: kiểu do người dùng chọn. Đã nhập dữ liệu thì node khác không đổi được kiểu đó.
    const NodeId alone = gate(Gate::Xor);
    Node& node = *graph.find(alone);
    const NodeId condition = add<BranchNode>(graph);
    node.setChoice(0, 3);
    node.setLocal(0, toBytes("5"));
    node.setLocal(1, toBytes("3"));
    evaluate(graph);
    CHECK(node.outputValue(0) == toBytes("6") && node.choices()[0].visible && !graph.canConnect(alone, 0, condition, 0));
    node.setChoice(0, 0);
    CHECK(node.inputs()[0].local.empty() && node.inputs()[0].kind == InputKind::Hex);
    node.setLocal(0, toBytes("ab"));
    node.setChoice(0, 1);  // bytes và text giữ nguyên dữ liệu
    CHECK(node.inputs()[0].local == toBytes("ab"));
    node.setLocal(0, {});
    CHECK(graph.canConnect(alone, 0, condition, 0));

    // Qua ranh giới nhóm: port của nhóm nối vào cổng bên trong.
    Bench bench;
    const auto& types = builtinNodes();
    Graph& inside = bench.graph;
    const NodeId source = bench.add("Text");
    const NodeId flag = bench.add("Compare");
    const NodeId flip = bench.add("NOT");
    const NodeId view = bench.add("Text");
    inside.find(source)->setLocal(0, toBytes("a"));
    inside.find(flag)->setLocal(0, {1});
    CHECK(inside.connect(source, 0, flip, 0) && inside.connect(flip, 0, view, 0));
    bench.record();
    const NodeId group = makeGroup(inside, bench.placed, {flip}, types).id;
    const NodeId in = endOf(inside, bench.placed, group, GroupRole::Inputs);
    const NodeId out = endOf(inside, bench.placed, group, GroupRole::Outputs);
    evaluate(inside);
    CHECK(inside.find(in)->inputs()[0].type == ValueType::Text && inside.find(out)->outputs()[0].type == ValueType::Text);
    bench.record();
    CHECK(inside.connect(flag, 0, in, 0));
    evaluate(inside);
    CHECK(inside.find(flip)->outputs()[0].type == ValueType::Bool && inside.find(in)->inputs()[0].type == ValueType::Bool);
    CHECK(inside.find(out)->outputs()[0].type == ValueType::Bool && inside.find(view)->outputValue(0) == toBytes("true"));
    bench.record();
    bench.undo();
    evaluate(inside);
    CHECK(inside.find(flip)->outputs()[0].type == ValueType::Text && inside.find(view)->outputValue(0) == Bytes({0x9e}));
    bench.redo();
    evaluate(inside);
    CHECK(inside.find(view)->outputValue(0) == toBytes("true"));
}

// Gom nhóm ngẫu nhiên không được làm đổi kết quả của node nào; tách ra thì dây trở lại như cũ.
void testGroupRandom()
{
    const auto& types = builtinNodes();
    const char* names[] = {"Text", "Hex", "Hash", "Concat", "Branch", "Compare", "Select", "Slice", "AND", "Check",
                           "Number to Bytes", "Bytes to Number", "XOR", "Unpack", "NOT", "OR", "Shift", "AND", "Find", "Strings", "Detect", "Randomness"};
    std::mt19937 random(7);
    const auto pick = [&](std::size_t count) { return static_cast<int>(random() % count); };
    int grouped = 0;
    for (int round = 0; round < 150; ++round) {
        Bench bench;
        Graph& graph = bench.graph;
        std::vector<NodeId> nodes;
        for (int i = 0; i < 12; ++i)
            nodes.push_back(bench.add(names[pick(std::size(names))], static_cast<float>(i) * 50.0f));
        for (const NodeId id : nodes)
            if (graph.find(id)->inputs()[0].kind == InputKind::Hex || graph.find(id)->inputs()[0].kind == InputKind::Text)
                graph.find(id)->setLocal(0, Bytes(static_cast<std::size_t>(pick(5)), static_cast<std::uint8_t>('0' + pick(9))));
        for (int i = 0; i < 40; ++i) {
            const NodeId from = nodes[static_cast<std::size_t>(pick(nodes.size()))];
            const NodeId to = nodes[static_cast<std::size_t>(pick(nodes.size()))];
            graph.connect(from, pick(graph.find(from)->outputs().size()), to, pick(graph.find(to)->inputs().size()));
        }
        const auto results = [&](Graph& g, const std::map<NodeId, NodeId>& renamed) {
            evaluate(g);
            std::string all;
            for (const NodeId id : nodes) {
                const Node& node = *g.nodes().at(renamed.empty() ? id : renamed.at(id));
                all += node.error() + (node.waiting() ? "|w" : "|") + (node.inactive() ? "i" : "") + node.status();
                for (int i = 0; i < static_cast<int>(node.outputs().size()); ++i)
                    all += "," + toString(node.outputValue(i)) + "#" + std::to_string(static_cast<int>(node.outputState(i)));
                all += "\n";
            }
            return all;
        };
        const std::string before = results(graph, {});
        const std::set<Link> links(graph.links().begin(), graph.links().end());
        bench.record();

        std::vector<NodeId> groups;
        for (int i = 0; i < 4; ++i) {
            std::set<NodeId> chosen;
            const NodeId parent = groups.empty() || pick(2) == 0 ? 0 : groups[static_cast<std::size_t>(pick(groups.size()))];
            for (const ProjectNode& p : bench.placed)
                if (p.group == parent && pick(2) == 0)
                    chosen.insert(p.id);
            const GroupResult made = makeGroup(graph, bench.placed, chosen, types);
            if (made.id != 0)
                groups.push_back(made.id);
            CHECK(results(graph, {}) == before);
            bench.record();
        }
        grouped += static_cast<int>(groups.size());
        const std::set<Link> groupedLinks(graph.links().begin(), graph.links().end());

        // Lưu và nạp lại.
        Project project;
        project.graph = std::move(graph);
        project.nodes = bench.placed;
        const std::string saved = exportProject(project, types);
        graph = std::move(project.graph);
        Project loaded = importProject(saved, types);
        std::map<NodeId, NodeId> renamed;
        for (std::size_t i = 0; i < bench.placed.size(); ++i)
            renamed[bench.placed[i].id] = loaded.nodes[i].id;
        CHECK(results(loaded.graph, renamed) == before && loaded.graph.links().size() == groupedLinks.size());
        // Các cổng tự đổi kiểu theo dây, nhưng thứ tự dây trong file không được làm mất dây nào.
        nlohmann::json shuffled = nlohmann::json::parse(saved);
        std::shuffle(shuffled["links"].begin(), shuffled["links"].end(), random);
        CHECK(importProject(shuffled.dump(), types).graph.links().size() == groupedLinks.size());

        // Chép cả nhóm sang graph khác.
        std::set<NodeId> top;
        for (const ProjectNode& p : bench.placed)
            if (p.group == 0)
                top.insert(p.id);
        Project copy;
        const auto made = copyNodes(graph, bench.placed, top, true, copy.graph, copy.nodes, 0, 10.0f, types);
        CHECK(made.size() == top.size() && copy.graph.links().size() == groupedLinks.size());
        for (std::size_t i = 0; i < bench.placed.size(); ++i)
            renamed[bench.placed[i].id] = copy.nodes[i].id;
        CHECK(results(copy.graph, renamed) == before);

        // Chép rồi dán: qua một graph trung gian không bao giờ được tính.
        Project clipboard;
        const auto kept = copyNodes(graph, bench.placed, top, true, clipboard.graph, clipboard.nodes, 0, 0.0f, types);
        Project pasted;
        copyNodes(clipboard.graph, clipboard.nodes, kept, true, pasted.graph, pasted.nodes, 0, 0.0f, types);
        for (std::size_t i = 0; i < bench.placed.size(); ++i)
            renamed[bench.placed[i].id] = pasted.nodes[i].id;
        CHECK(pasted.graph.links().size() == groupedLinks.size() && results(pasted.graph, renamed) == before);

        for (std::size_t i = 0; i < groups.size(); ++i)
            bench.undo();
        CHECK(results(graph, {}) == before && std::set<Link>(graph.links().begin(), graph.links().end()) == links);
        for (std::size_t i = 0; i < groups.size(); ++i)
            bench.redo();
        CHECK(results(graph, {}) == before
              && std::set<Link>(graph.links().begin(), graph.links().end()) == groupedLinks);

        std::shuffle(groups.begin(), groups.end(), random);
        for (const NodeId group : groups) {
            ungroup(graph, bench.placed, group);
            CHECK(results(graph, {}) == before);
        }
        CHECK(std::set<Link>(graph.links().begin(), graph.links().end()) == links && bench.placed.size() == nodes.size());

        // Xóa một nhóm là xóa mọi thứ bên trong.
        const GroupResult last = makeGroup(graph, bench.placed, {nodes[0], nodes[1], nodes[2]}, types);
        if (last.id != 0) {
            removeNodes(graph, bench.placed, {last.id});
            CHECK(bench.placed.size() == nodes.size() - 3 && graph.nodes().size() == nodes.size() - 3);
        }
    }
    CHECK(grouped > 150);
}

// Ghi chú: chữ, màu, kích thước đi qua undo, chép, gom nhóm, lưu và nạp.
void testNote()
{
    Bench bench;
    const NodeId note = bench.add("Note");
    bench.add("Hex");
    bench.record();
    Node& node = *bench.graph.find(note);
    CHECK(node.error().empty() && node.inputs().empty() && node.outputs().empty());
    node.setName("Bước 1: tạo khóa\nxem RFC 5869");
    node.setChoice(0, 3);
    node.setNumber(0, 500);
    bench.record();
    const auto same = [](const Node& n) {
        return n.name() == "Bước 1: tạo khóa\nxem RFC 5869" && n.choices()[0].value() == "Red" && n.numbers()[0].value == 500
               && n.numbers()[1].value == 140;
    };
    CHECK(same(*bench.graph.find(note)));
    bench.undo();
    CHECK(bench.graph.find(note)->name().empty() && bench.graph.find(note)->numbers()[0].value == 280);
    bench.redo();
    CHECK(same(*bench.graph.find(note)));

    const GroupResult group = makeGroup(bench.graph, bench.placed, {note}, builtinNodes());
    CHECK(group.id != 0 && bench.graph.links().empty());
    Project project;
    project.graph = std::move(bench.graph);
    project.nodes = bench.placed;
    Project loaded = importProject(exportProject(project, builtinNodes()), builtinNodes());
    int found = 0;
    for (const auto& [id, n] : loaded.graph.nodes())
        found += n->title() == "Note" && same(*n) ? 1 : 0;
    CHECK(found == 1);
    Project copy;
    copyNodes(project.graph, project.nodes, {group.id}, true, copy.graph, copy.nodes, 0, 0.0f, builtinNodes());
    CHECK(std::any_of(copy.graph.nodes().begin(), copy.graph.nodes().end(), [&](const auto& n) {
        return n.second->title() == "Note" && same(*n.second);
    }));
}

// Node ở nhóm lạ thì không hiện trong thư viện; nhóm không có node thì hiện một mục trống.
void testNodeGroups()
{
    std::set<std::string> used;
    for (const NodeType& type : builtinNodes())
        used.insert(type.group);
    used.erase("");
    CHECK(used == std::set<std::string>(std::begin(nodeGroups), std::end(nodeGroups)));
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

void testReport()
{
    Bench bench;
    const auto title = [&](NodeId id) {
        const Node& node = *bench.graph.nodes().at(id);
        return node.name().empty() ? node.label() : node.name();
    };
    std::vector<ProjectNode> placed;
    const auto make = [&](const char* type) {
        const NodeId id = bench.add(type);
        placed.push_back({id, 0, 0, 0});
        return id;
    };
    const NodeId hash = make("Hash");
    const NodeId text = make("Text");
    const NodeId note = make("Note");
    const NodeId key = make("Hex");
    const NodeId slice = make("Slice");
    bench.graph.find(text)->setName("Message");
    bench.graph.find(text)->setLocal(0, toBytes("a`b\nc"));
    bench.graph.find(note)->setName("first\nsecond");
    bench.graph.find(key)->setLocal(0, Bytes(100, 0xAB));
    CHECK(bench.graph.connect(text, 0, hash, 0) && bench.graph.connect(key, 0, slice, 0));
    finishJobs(bench.graph);
    const std::string all = projectReport(bench.graph, placed, {hash, text, note, key, slice}, "My project", title);
    CHECK(all.starts_with("# My project\n\n> first\n> second\n\n## 1. Message\n\n- Node: Text\n"));
    CHECK(all.find("- Input text: `` a`b\\nc ``\n") != std::string::npos);
    CHECK(all.find("## 2. SHA-256\n\n- Algorithm: SHA-256\n") != std::string::npos);
    CHECK(all.find("- Input data: text of 1. Message\n") != std::string::npos);
    CHECK(all.find("(32 bytes)\n") != std::string::npos);
    std::string start;
    for (int i = 0; i < 64; ++i)
        start += "ab";
    CHECK(all.find("- Input data: `" + start + "...` (100 bytes)\n") != std::string::npos);
    // Chỉ một phần: node phía trước không được ghi thì vẫn có tên.
    const std::string part = projectReport(bench.graph, placed, {hash}, "P", title);
    CHECK(part.starts_with("# P\n\n## 1. SHA-256\n") && part.find("- Input data: text of Message\n") != std::string::npos);
    CHECK(part.find("## 2.") == std::string::npos);
    // Mọi project mẫu, có nhóm lồng và nhóm lặp, đều ghi được và nhóm có đủ tên.
    for (const Sample& sample : samples()) {
        const Project project = importProject(sample.project, builtinNodes());
        std::set<NodeId> ids;
        for (const ProjectNode& p : project.nodes)
            ids.insert(p.id);
        const std::string report = projectReport(project.graph, project.nodes, ids, sample.name, [&](NodeId id) {
            const Node& node = *project.graph.nodes().at(id);
            return node.name().empty() ? node.label() : node.name();
        });
        CHECK(isUtf8(toBytes(report)) && report.starts_with("# " + sample.name + "\n\n> "));
        const bool grouped = std::any_of(project.nodes.begin(), project.nodes.end(), [](const ProjectNode& p) { return p.group != 0; });
        CHECK(grouped == (report.find(" / ") != std::string::npos));
        CHECK(grouped == (report.find("the group's input ") != std::string::npos));
        // Dữ liệu luôn lấy từ một mục đứng trước, trừ khi lấy từ vòng lặp trước.
        if (sample.name == "Find a PIN") {
            CHECK(report.find("## 3. Find the PIN\n\n- Repeat: N times\n") != std::string::npos
                  && report.find("\n- rounds: 10000\n- Input hash: hash of 2. ") != std::string::npos);
            CHECK(report.find("pin of 3. Find the PIN\n") > report.find("## 8. "));
        }
    }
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

void testShift()
{
    Graph graph;
    const NodeId id = add<ShiftNode>(graph);
    Node& node = *graph.find(id);
    const auto shift = [&](const char* operation, const char* bits, const char* a, const char* b) {
        for (int c = 0; c < 2; ++c)
            for (int o = 0; o < static_cast<int>(node.choices()[c].options.size()); ++o)
                if (node.choices()[c].options[o] == (c == 0 ? operation : bits))
                    node.setChoice(c, o);
        node.setLocal(0, toBytes(a));
        node.setLocal(1, toBytes(b));
        evaluate(graph);
        return node.error().empty() ? toString(node.outputValue(0)) : node.error();
    };
    CHECK(shift("a << b", "32 bits", "", "1").empty() && node.status() == "Enter a and b");
    CHECK(shift("a << b", "8 bits", "129", "1") == "2" && shift("a >> b", "8 bits", "129", "1") == "64");  // bit rơi ra thì mất
    CHECK(shift("a rotate left b", "8 bits", "129", "1") == "3" && shift("a rotate right b", "8 bits", "129", "1") == "192");
    CHECK(node.label() == "a rotate right b (8 bits)");
    CHECK(shift("a << b", "64 bits", "1", "63") == "9223372036854775808" && shift("a >> b", "64 bits", "18446744073709551615", "63") == "1");
    CHECK(shift("a << b", "8 bits", "256", "1") == "a must be 0 to 255 for 8 bits" && shift("a << b", "8 bits", "-1", "1").starts_with("a must"));
    CHECK(shift("a << b", "8 bits", "1", "8") == "b must be 0 to 7" && shift("a << b", "64 bits", "1", "-1") == "b must be 0 to 63");
    CHECK(shift("a << b", "8 bits", "x", "1").starts_with("a must"));
    // So với phép xoay của thư viện chuẩn, mọi cỡ và mọi số bit xoay.
    std::mt19937_64 random(5);
    const auto check = [&](auto zero, const char* bits) {
        using T = decltype(zero);
        for (int by = 0; by < static_cast<int>(sizeof(T) * 8); ++by) {
            const auto value = static_cast<T>(random());
            const std::string a = std::to_string(value), b = std::to_string(by);
            CHECK(shift("a rotate left b", bits, a.c_str(), b.c_str()) == std::to_string(std::rotl(value, by)));
            CHECK(shift("a rotate right b", bits, a.c_str(), b.c_str()) == std::to_string(std::rotr(value, by)));
        }
    };
    check(std::uint8_t{}, "8 bits");
    check(std::uint16_t{}, "16 bits");
    check(std::uint32_t{}, "32 bits");
    check(std::uint64_t{}, "64 bits");
}

void testMath()
{
    Graph graph;
    const NodeId id = add<MathNode>(graph);
    Node& node = *graph.find(id);
    const auto math = [&](const std::string& operation, const char* a, const char* b) {
        choose(node, "a " + operation + " b");
        node.setLocal(0, toBytes(a));
        node.setLocal(1, toBytes(b));
        evaluate(graph);
        return node.error().empty() ? toString(node.outputValue(0)) : node.error();
    };
    const std::string tooBig = "The result does not fit in 64 bits";
    CHECK(math("+", "", "").empty() && node.status() == "Enter a and b" && math("+", "1", "").empty());
    CHECK(math("+", "2", " 3 ") == "5" && node.label() == "Math a + b" && math("-", "2", "3") == "-1");
    CHECK(math("*", "-4", "5") == "-20" && math("+", "18446744073709551614", "1") == "18446744073709551615");
    CHECK(math("+", "18446744073709551615", "1") == tooBig && math("-", "-9223372036854775808", "1") == tooBig);
    CHECK(math("+", "-9223372036854775808", "0") == "-9223372036854775808");
    CHECK(math("*", "18446744073709551615", "18446744073709551615") == tooBig && math("*", "4294967296", "4294967296") == tooBig);
    // a = b * thương + dư, dư không bao giờ âm.
    const char* const cases[][4] = {{"7", "2", "3", "1"}, {"-7", "2", "-4", "1"}, {"7", "-2", "-3", "1"}, {"-7", "-2", "4", "1"}, {"-6", "3", "-2", "0"}};
    for (const auto& [a, b, quotient, rest] : cases)
        CHECK(math("/", a, b) == quotient && math("mod", a, b) == rest);
    CHECK(math("/", "1", "0") == "Cannot divide by zero" && math("mod", "1", "0") == "Cannot divide by zero");
    for (const char* bad : {"x", "1.5", "18446744073709551616", "-9223372036854775809", "--1", "-", "0x10"})
        CHECK(math("+", bad, "1") == "a must be a whole number that fits in 64 bits");
    CHECK(math("+", "1", "x").starts_with("b must"));

    const NodeId textId = add<NumberToTextNode>(graph);
    Node& text = *graph.find(textId);
    CHECK(graph.connect(id, 0, textId, 0));
    const auto shown = [&](const char* a, const char* digits) {
        math("+", a, "0");
        text.setLocal(1, toBytes(digits));
        evaluate(graph);
        return text.error().empty() ? toString(text.outputValue(0)) : text.error();
    };
    CHECK(shown("42", "4") == "0042" && shown("12345", "4") == "12345" && shown("0", "1") == "0" && shown("-5", "3") == "-005");
    CHECK(shown("42", "0") == "digits must be 1 to 64" && shown("42", "65") == "digits must be 1 to 64");
    text.setChoice(0, 1);
    CHECK(shown("255", "4") == "00ff" && shown("18446744073709551615", "1") == "ffffffffffffffff");
    CHECK(shown("", "1").empty() && text.status() == "Enter a number");

    const NodeId compareId = add<CompareNode>(graph);
    Node& compare = *graph.find(compareId);
    CHECK(!compare.choices()[1].visible);
    compare.setChoice(0, 2);
    CHECK(compare.choices()[1].visible && graph.connect(id, 0, compareId, 0) && !graph.connect(textId, 0, compareId, 1));
    const auto test = [&](int condition, const char* a, const char* b) {
        compare.setChoice(1, condition);
        compare.setLocal(1, toBytes(b));
        math("+", a, "0");
        return compare.error().empty() ? boolText(compare.outputValue(0)) : compare.error();
    };
    CHECK(test(0, "10", "010") == "true" && test(0, "10", "9") == "false" && compare.label() == "Compare a = b");
    CHECK(test(1, "9", "10") == "true" && test(1, "10", "10") == "false" && test(1, "-1", "18446744073709551615") == "true");
    CHECK(test(2, "10", "9") == "true" && test(2, "9", "10") == "false" && test(2, "9", "").empty());
    CHECK(test(2, "9", "x") == "b must be a whole number that fits in 64 bits");
}

void testPatch()
{
    Graph graph;
    Node& node = *graph.find(add<PatchNode>(graph));
    const auto patch = [&](int kind, const char* offset, const Bytes& added, const char* length = "1") {
        node.setChoice(0, kind);
        node.setLocal(1, toBytes(offset));
        node.setLocal(2, added);
        node.setLocal(3, toBytes(length));
        evaluate(graph);
        return node.error().empty() ? hex(node.outputValue(0)) : node.error();
    };
    CHECK(patch(0, "0", {1}).empty() && node.status() == "Enter data");
    node.setLocal(0, {0x00, 0x11, 0x22, 0x33});
    CHECK(patch(0, "1", {0xaa, 0xbb}) == "00aabb33" && node.status() == "Overwrote 2 bytes at 1");
    CHECK(patch(0, "-1", {0xaa}) == "001122aa" && patch(0, "4", {}) == "00112233");
    CHECK(patch(0, "3", {1, 2}) == "Cannot change 2 bytes from offset 3, the data ends at 4");
    CHECK(patch(0, "5", {1}) == "Offset 5 is outside the data (4 bytes)" && patch(0, "-5", {1}).starts_with("Offset -5 is"));
    CHECK(patch(0, "x", {1}) == "offset must be a whole number");
    CHECK(patch(1, "0", {0xaa}) == "aa00112233" && patch(1, "4", {0xaa, 0xbb}) == "00112233aabb");
    CHECK(node.inputs()[2].visible && !node.inputs()[3].visible);
    CHECK(patch(2, "1", {}, "2") == "0033" && node.status() == "Removed 2 bytes at 1");
    CHECK(!node.inputs()[2].visible && node.inputs()[3].visible);
    CHECK(patch(2, "0", {}, "4").empty() && node.error().empty() && patch(2, "2", {}, "3").starts_with("Cannot change 3 bytes from offset 2"));
    CHECK(patch(2, "0", {}, "-1") == "length must be 0 or more" && patch(2, "2", {}, "9223372036854775807").starts_with("Cannot change "));
}

void testFlipBits()
{
    Graph graph;
    const NodeId id = add<FlipBitsNode>(graph);
    Node& node = *graph.find(id);
    const auto flip = [&](const char* byte, const char* bit) {
        node.setLocal(1, toBytes(byte));
        node.setLocal(2, toBytes(bit));
        evaluate(graph);
        return node.error().empty() ? hex(node.outputValue(0)) : node.error();
    };
    CHECK(flip("0", "0").empty() && !node.status().empty());  // chưa có dữ liệu
    node.setLocal(0, {0x00, 0x41, 0xff});
    CHECK(flip("0", "0") == "0141ff" && flip("1", "7") == "00c1ff");
    CHECK(flip("-1", "3") == "0041f7" && node.status() == "Byte 2: ff -> f7");
    CHECK(flip("3", "0") == "Byte 3 is outside the data (3 bytes)" && flip("-4", "0").starts_with("Byte -4 is outside"));
    CHECK(flip("0", "8") == "bit must be 0 to 7" && flip("0", "") == "bit must be 0 to 7");
    CHECK(flip("", "0") == "byte must be a whole number");
    node.setChoice(0, 1);
    evaluate(graph);
    CHECK(!node.inputs()[2].visible);
    CHECK(flip("1", "x") == "00beff");

    // GCM từ chối ciphertext bị sửa một bit; CBC thì vẫn giải mã, hỏng khối đó và một bit của khối sau.
    node.setChoice(0, 0);
    const NodeId enc = add<AesEncryptNode>(graph);
    const NodeId dec = add<AesDecryptNode>(graph);
    for (const NodeId aes : {enc, dec}) {
        graph.find(aes)->setLocal(1, Bytes(16, 7));
        graph.find(aes)->setLocal(2, Bytes(12, 9));
    }
    const Bytes plain(48, 'p');
    graph.find(enc)->setLocal(0, plain);
    CHECK(graph.connect(enc, 0, id, 0) && graph.connect(id, 0, dec, 0) && graph.connect(enc, 1, dec, 4));
    flip("2", "4");
    CHECK(!graph.find(dec)->error().empty());
    for (const NodeId aes : {enc, dec}) {
        choose(*graph.find(aes), "CBC");
        graph.find(aes)->setLocal(2, Bytes(16, 9));
    }
    flip("2", "4");
    Bytes broken = graph.find(dec)->outputValue(0);
    CHECK(graph.find(dec)->error().empty() && broken.size() == 48);
    if (broken.size() == 48) {
        CHECK(!std::equal(plain.begin(), plain.begin() + 16, broken.begin()));
        broken[16 + 2] ^= 1 << 4;
        CHECK(std::equal(plain.begin() + 16, plain.end(), broken.begin() + 16));
    }
}

// Chạy các node cần bấm nút từ khung nhóm, theo đúng thứ tự và chờ việc chạy nền.
void testGroupActions()
{
    Bench bench;
    Graph& graph = bench.graph;
    const std::filesystem::path file = tempDir() / "group-key.pem";
    // Thêm Write File trước để id không tình cờ trùng với thứ tự cần chạy.
    const NodeId write = bench.add("Write File");
    const NodeId keygen = bench.add("RSA Keygen");
    const NodeId random = bench.add("Random");
    const NodeId hash = bench.add("Hash");
    const NodeId alone = bench.add("Random");
    graph.find(write)->setLocal(1, toBytes(file.string()));
    CHECK(graph.connect(keygen, 0, write, 0) && graph.connect(random, 0, hash, 0));
    const NodeId inner = makeGroup(graph, bench.placed, {keygen, write}, builtinNodes()).id;
    const NodeId outer = makeGroup(graph, bench.placed, {inner, random, hash}, builtinNodes()).id;
    CHECK(inner != 0 && outer != 0 && actionsIn(graph, bench.placed, inner).size() == 2);
    std::vector<NodeId> queue = inFlowOrder(graph, actionsIn(graph, bench.placed, outer));
    CHECK(queue.size() == 3 && std::find(queue.begin(), queue.end(), alone) == queue.end());
    CHECK(std::find(queue.begin(), queue.end(), keygen) < std::find(queue.begin(), queue.end(), write));

    evaluate(graph);
    for (int i = 0; i < 20000 && !queue.empty(); ++i) {
        runQueued(graph, bench.placed, builtinNodes(), queue);
        evaluate(graph);
        if (!queue.empty()) {
            CHECK(queue.front() == write);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    CHECK(queue.empty() && !graph.find(keygen)->stored().empty() && graph.find(random)->stored().size() == 16);
    CHECK(graph.find(hash)->error().empty() && graph.find(alone)->stored().empty());
    CHECK(graph.find(write)->status().starts_with("Written"));
    std::ifstream in(file, std::ios::binary);
    const std::string written((std::istreambuf_iterator<char>(in)), {});
    CHECK(!written.empty() && toBytes(written) == graph.find(keygen)->outputValue(0));

    // Node không chạy được thì bỏ qua, node đã xóa cũng vậy.
    bench.remove(random);
    queue = {random, write};
    graph.find(write)->setLocal(1, {});
    runQueued(graph, bench.placed, builtinNodes(), queue);
    CHECK(queue.empty());
}

// Chạy tới khi mọi nhóm lặp xong.
void finishRepeats(Graph& graph, const std::vector<ProjectNode>& placed)
{
    const auto busy = [&] {
        evaluateGroups(graph, placed, builtinNodes());
        return std::any_of(graph.nodes().begin(), graph.nodes().end(), [](const auto& n) { return n.second->busy(); });
    };
    while (busy())
        std::this_thread::sleep_for(std::chrono::microseconds(200));
}

// Thêm một node vào bên trong nhóm.
NodeId addInside(Bench& bench, NodeId group, const std::string& name)
{
    const NodeId id = bench.add(name);
    bench.placed.back().group = group;
    return id;
}

// Mọi project mẫu mở được, chạy không lỗi và cho đúng kết quả mà ghi chú trong đó nói.
// File app đã lưu thì phải mở lại được, kể cả khi node bị đẩy đi rất xa.
void testManyPaths()
{
    // Mỗi node nhận cả hai input từ node trước: số đường đi gấp đôi sau mỗi node, nên không được đi hết từng đường.
    for (const char* name : {"XOR", "Concat"}) {
        Bench bench;
        Graph& graph = bench.graph;
        const NodeId text = bench.add("Text");
        graph.find(text)->setLocal(0, toBytes("a"));
        std::vector<NodeId> chain;
        for (int i = 0; i < 60; ++i) {
            chain.push_back(bench.add(name));
            // Concat nhân đôi dữ liệu sau mỗi node, nên chỉ xét việc nối dây.
            for (int port = 0; i > 0 && port < 2; ++port)
                CHECK(graph.connect(chain[static_cast<std::size_t>(i) - 1], 0, chain.back(), port));
        }
        CHECK(!graph.canConnect(chain.back(), 0, chain.front(), 0) && graph.connect(text, 0, chain.front(), 0));
        CHECK(graph.links().size() == 119);
    }
}

// Byte không phải UTF-8 trong layout hay tên không được làm hỏng việc lưu project.
void testBrokenTextSaved()
{
    const auto& types = builtinNodes();
    Project project;
    for (const char* name : {"Unpack", "Pack"}) {
        const NodeId id = project.graph.add(types[typeNamed(name)].make());
        project.nodes.push_back({id, typeNamed(name), 0, 0});
        Node& node = *project.graph.find(id);
        const int layout = name[0] == 'U' ? 1 : 0;
        CHECK(node.inputs()[layout].name == "layout");
        node.setLocal(layout, toBytes("ab\xff: 1\nrest: *"));
        evaluate(project.graph);
        CHECK(node.error() == "Layout is not valid UTF-8 text");
    }
    project.graph.find(project.nodes[0].id)->setName("x\xff");
    CHECK(isUtf8(toBytes(exportProject(project, types))));
}

void testFarNodesSaved()
{
    const auto& types = builtinNodes();
    Project project;
    const NodeId id = project.graph.add(types[typeNamed("Text")].make());
    project.nodes = {{id, typeNamed("Text"), -5e6f, 1e6f}};
    project.panX = 3e7f;
    const Project loaded = importProject(exportProject(project, types), types);
    CHECK(loaded.nodes[0].x == -999'999 && loaded.nodes[0].y == 999'999 && loaded.panX == 999'999);
}

void testWatchedSaved()
{
    const auto& types = builtinNodes();
    Project project;
    const NodeId first = project.graph.add(types[typeNamed("Text")].make());
    const NodeId hash = project.graph.add(types[typeNamed("Hash")].make());
    project.graph.remove(first);  // id trong file khác id sau khi nạp
    project.nodes = {{hash, typeNamed("Hash"), 0, 0}};
    CHECK(importProject(exportProject(project, types), types).watched.empty());
    project.watched = {{hash, 0}};
    nlohmann::json root = nlohmann::json::parse(exportProject(project, types));
    const Project loaded = importProject(root.dump(), types);
    CHECK(loaded.watched.size() == 1 && loaded.watched[0].node == loaded.nodes[0].id && loaded.watched[0].port == 0);
    const auto rejected = [&](int node, int port) {
        root["watched"][0] = {{"node", node}, {"port", port}};
        try {
            importProject(root.dump(), types);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    CHECK(rejected(hash, -1) && rejected(99, 0) && !rejected(hash, 0));
}

// Giải nén deflate chỉ gồm khối dùng bảng Huffman cố định, đủ để đọc lại ảnh của encodePng().
Bytes inflateFixed(const Bytes& data, std::size_t at)
{
    std::size_t bit = at * 8;
    const auto take = [&](int count) {
        int value = 0;
        for (int i = 0; i < count; ++i, ++bit)
            value |= ((data.at(bit / 8) >> (bit % 8)) & 1) << i;
        return value;
    };
    CHECK(take(3) == 3);
    Bytes out;
    for (;;) {
        int code = 0;
        int symbol = -1;
        for (int length = 1; symbol < 0 && length <= 9; ++length) {
            code = code << 1 | take(1);
            if (length == 7 && code < 24)
                symbol = 256 + code;
            else if (length == 8 && code >= 0x30 && code < 0xC0)
                symbol = code - 0x30;
            else if (length == 8 && code >= 0xC0 && code < 0xC8)
                symbol = 280 + code - 0xC0;
            else if (length == 9)
                symbol = 144 + code - 0x190;
        }
        if (symbol == 256)
            return out;
        if (symbol < 256) {
            out.push_back(static_cast<std::uint8_t>(symbol));
            continue;
        }
        // Độ dài và khoảng cách theo công thức của RFC 1951 thay vì bảng.
        const int l = symbol - 257;
        const int lengthExtra = l < 8 || l == 28 ? 0 : l / 4 - 1;
        const int length = l == 28 ? 258 : l < 8 ? l + 3 : ((4 + l % 4) << lengthExtra) + 3 + take(lengthExtra);
        int d = 0;
        for (int i = 0; i < 5; ++i)
            d = d << 1 | take(1);
        const int distanceExtra = d < 4 ? 0 : d / 2 - 1;
        const int distance = d < 4 ? d + 1 : ((2 + d % 2) << distanceExtra) + 1 + take(distanceExtra);
        for (int i = 0; i < length; ++i)
            out.push_back(out.at(out.size() - static_cast<std::size_t>(distance)));
    }
}

void testPng()
{
    std::mt19937 random(5);
    for (const auto& [width, height, colors] : {std::array{1, 1, 256}, {7, 3, 256}, {300, 200, 2}, {500, 90, 1}, {64, 64, 256}, {200, 300, 5}}) {
        Bytes rgb(static_cast<std::size_t>(width * height * 3));
        for (std::uint8_t& byte : rgb)
            byte = static_cast<std::uint8_t>(random() % static_cast<unsigned>(colors));
        const Bytes png = encodePng(rgb, width, height);
        CHECK(Bytes(png.begin(), png.begin() + 8) == Bytes({0x89, 'P', 'N', 'G', 13, 10, 26, 10}));
        CHECK(png[18] == width / 256 && png[19] == width % 256 && png[22] == height / 256 && png[23] == height % 256);
        const Bytes raw = inflateFixed(png, 8 + 25 + 8 + 2);
        const std::size_t row = static_cast<std::size_t>(width) * 3;
        CHECK(raw.size() == (row + 1) * static_cast<std::size_t>(height));
        Bytes shown(rgb.size());
        for (std::size_t i = 0; i < rgb.size(); ++i)
            shown[i] = static_cast<std::uint8_t>(raw[i + i / row + 1] + (i < row ? 0 : shown[i - row]));
        CHECK(shown == rgb);
        CHECK(colors > 5 || png.size() < rgb.size());
    }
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

void testMarks()
{
    const std::vector<Mark> marks = {{4, 8, "iv"}, {0, 2, "magic"}, {5, 2, "inner"}};
    CHECK(markAt(marks, 0) == 1 && markAt(marks, 2) == -1 && markAt(marks, 4) == 0 && markAt(marks, 5) == 2 && markAt(marks, 12) == -1);
    CHECK(markAt({}, 0) == -1);

    const auto fails = [](const std::vector<Mark>& bad, std::size_t total) {
        const MarkLayout result = layoutOf(bad, total);
        return !result.error.empty() && result.text.empty();
    };
    const std::vector<Mark> longer = {{0, 21, "all"}};
    const std::vector<Mark> far = {{30, 1, "far"}};
    CHECK(fails({}, 10) && fails(marks, 20) && fails(longer, 20) && fails(far, 20));
    const MarkLayout layout = layoutOf({{4, 8, "iv"}, {0, 2, " magic "}, {14, 1, "iv"}, {15, 2, ""}}, 20);
    CHECK(layout.error.empty() && layout.text == "magic: 2\ngap: 2\niv: 8\ngap 2: 2\niv 2: 1\nmark: 2\nrest: *\n");
    CHECK(layoutOf({{0, 20, "all"}}, 20).text == "all: 20\n");
    std::vector<Mark> many;
    for (std::size_t i = 0; i < 16; ++i)
        many.push_back({i, 1, "m"});
    CHECK(!fails(many, 16) && fails(many, 17));

    // Unpack hiểu được layout này, và ghép lại đủ dữ liệu.
    Graph graph;
    const NodeId id = graph.add(builtinNodes()[typeNamed("Unpack")].make());
    Node& unpack = *graph.find(id);
    Bytes data(20);
    std::iota(data.begin(), data.end(), std::uint8_t{0});
    unpack.setLocal(0, data);
    unpack.setLocal(1, toBytes(layout.text));
    evaluate(graph);
    Bytes joined;
    for (int i = 0; i < 7; ++i)
        joined.insert(joined.end(), unpack.outputValue(i).begin(), unpack.outputValue(i).end());
    CHECK(unpack.error().empty() && joined == data && unpack.outputValue(2) == Bytes(data.begin() + 4, data.begin() + 12));

    const auto& types = builtinNodes();
    Project project;
    const NodeId first = project.graph.add(types[typeNamed("Text")].make());
    const NodeId hash = project.graph.add(types[typeNamed("Hash")].make());
    project.graph.remove(first);
    project.nodes = {{hash, typeNamed("Hash"), 0, 0}};
    project.marked = {{hash, false, 0, {{4, 8, "a \"name\"", 3}, {0, 1, "", 0}}}, {hash, true, 0, {{1, 1, "x", 5}}}};
    nlohmann::json root = nlohmann::json::parse(exportProject(project, types));
    const Project loaded = importProject(root.dump(), types);
    CHECK(loaded.marked.size() == 2 && loaded.marked[0].node == loaded.nodes[0].id && loaded.marked[0].marks == project.marked[0].marks
          && loaded.marked[1].input && loaded.marked[1].marks == project.marked[1].marks);
    const auto rejected = [&](const char* key, int value) {
        nlohmann::json bad = root;
        bad["marked"][0]["marks"][0][key] = value;
        try {
            importProject(bad.dump(), types);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    CHECK(rejected("begin", -1) && rejected("size", 0) && rejected("size", -3) && rejected("color", 6) && rejected("color", -1));
    CHECK(!rejected("begin", 1000));
}

// Dây nối hai nhóm khác nhau không vẽ được, nên file như vậy phải bị từ chối.
void testLinkAcrossGroups()
{
    int moved = 0;
    for (const Sample& sample : samples()) {
        const nlohmann::json root = nlohmann::json::parse(sample.project);
        for (std::size_t i = 0; i < root["nodes"].size(); ++i) {
            const nlohmann::json& node = root["nodes"][i];
            const auto touches = [&](const nlohmann::json& link) { return link["from"] == node["id"] || link["to"] == node["id"]; };
            const std::string type = node["type"];
            if (node.value("group", 0) == 0 || type == "Group Inputs" || type == "Group Outputs"
                || std::none_of(root["links"].begin(), root["links"].end(), touches))
                continue;
            nlohmann::json broken = root;
            broken["nodes"][i]["group"] = 0;
            std::string error;
            try {
                importProject(broken.dump(), builtinNodes());
            } catch (const std::exception& e) {
                error = e.what();
            }
            CHECK(error.find("crosses groups") != std::string::npos);
            ++moved;
        }
    }
    CHECK(moved > 0);
}

void testSamples()
{
    std::map<std::string, std::vector<std::string>> texts;
    for (const Sample& sample : samples()) {
        Project project = importProject(sample.project, builtinNodes());
        CHECK(!project.wires);  // không đổi setting của người dùng
        finishRepeats(project.graph, project.nodes);
        for (int i = 0; i < 1000 && std::any_of(project.graph.nodes().begin(), project.graph.nodes().end(),
                                                [](const auto& n) { return n.second->busy(); }); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            finishRepeats(project.graph, project.nodes);
        }
        for (const auto& [id, node] : project.graph.nodes()) {
            CHECK(node->error().empty());
            if (node->title() == "Text" || node->title() == "Analyze")
                texts[sample.name].push_back(toString(node->outputValue(node->title() == "Text" ? 0 : 1)));
        }
    }
    CHECK(samples().size() == 8);
    const auto count = [&](const char* sample, const std::string& text) {
        return std::count(texts[sample].begin(), texts[sample].end(), text);
    };
    CHECK(count("Find a PIN", texts["Find a PIN"][0]) == 2);
    CHECK(count("Try a password list", "xorbench") == 2);
    CHECK(count("See patterns in ECB", "23") == 1 && count("See patterns in ECB", "0") == 1);
    CHECK(count("Crack repeating XOR", "tiger") == 1);
    CHECK(count("Reuse a nonce", "The password is open sesame, John.") == 2);
    CHECK(count("Change a CBC message", "Pay 900 coins to Bob.") == 1);
    CHECK(count("Guess words in two messages", "o the north g") == 1);
}

void testRoundSeries()
{
    RoundTable table;
    table.columns = {{"n", ValueType::Number}, {"ok", ValueType::Bool}, {"entropy", ValueType::Text}, {"word", ValueType::Text}, {"data", ValueType::Bytes}};
    const auto row = [&](std::int64_t round, const char* n, bool ok, const char* entropy, const char* word) {
        table.add({round, {RoundTable::cell(toBytes(n)), RoundTable::cell(boolBytes(ok)), RoundTable::cell(toBytes(entropy)),
                           RoundTable::cell(toBytes(word)), RoundTable::cell(Bytes(static_cast<std::size_t>(round) * 2000))}});
    };
    row(0, "-5", true, "7.25", "12");
    row(1, "9", false, "0", "abc");
    row(2, "3", true, "1e1", "");
    table.rows[1].cells[0].present = false;
    const auto values = [&](int column, std::vector<int> rows) {
        std::vector<double> out;
        for (const RoundSeries::Point& point : seriesOf(table, std::move(rows), column).points)
            out.push_back(point.value);
        return out;
    };
    CHECK((values(0, {2, 0, 1}) == std::vector<double>{-5, 3}));  // thứ tự vòng, bỏ ô trống
    CHECK((values(1, {0, 1, 2}) == std::vector<double>{1, 0, 1}));
    CHECK((values(2, {0, 1, 2}) == std::vector<double>{7.25, 0, 10}) && !seriesOf(table, {0, 1, 2}, 2).lengths);
    CHECK((values(3, {0, 1, 2}) == std::vector<double>{2, 3, 0}) && seriesOf(table, {0, 1}, 3).lengths);
    CHECK((values(4, {1, 2}) == std::vector<double>{2000, 4000}));  // độ dài thật, dù chỉ giữ phần đầu
    table.rows[2].error = "failed";
    CHECK((values(4, {0, 1, 2}) == std::vector<double>{0, 2000}));
    CHECK(seriesOf(table, {}, 0).points.empty());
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

void testRepeat()
{
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const NodeId seed = bench.add("Hex");
    const NodeId hash = bench.add("Hash");
    const NodeId view = bench.add("Hex");
    graph.find(seed)->setLocal(0, toBytes("seed"));
    CHECK(graph.connect(seed, 0, hash, 0) && graph.connect(hash, 0, view, 0));
    const NodeId group = makeGroup(graph, bench.placed, {hash}, types).id;
    const NodeId inId = endOf(graph, bench.placed, group, GroupRole::Inputs);
    const NodeId outId = endOf(graph, bench.placed, group, GroupRole::Outputs);
    Node& out = *graph.find(outId);
    const auto finish = [&] { finishRepeats(graph, bench.placed); };
    const auto sha = [](Bytes data, int rounds) {
        Graph one;
        const NodeId id = add<HashNode>(one);
        for (int i = 0; i < rounds; ++i) {
            one.find(id)->setLocal(0, data);
            evaluate(one);
            data = one.find(id)->outputValue(0);
        }
        return data;
    };
    const auto result = [&] { return graph.find(view)->outputValue(0); };
    finish();
    CHECK(result() == sha(toBytes("seed"), 1) && out.actionLabel() == nullptr);

    // Vòng nào cũng như nhau, tới khi có node giữ kết quả của vòng trước. Nhóm vẫn chỉ có một input.
    out.setChoice(0, 1);
    out.setNumber(0, 1000);
    finish();
    CHECK(result() == sha(toBytes("seed"), 1) && !repeatPlan(graph, bench.placed, group).varies);
    const NodeId previous = addInside(bench, group, "Previous Round");
    CHECK(graph.connect(inId, 0, previous, 0) && graph.connect(previous, 0, hash, 0));
    evaluateGroups(graph, bench.placed, types);
    CHECK(graph.find(previous)->status() == "Connect next" && repeatPlan(graph, bench.placed, group).varies);
    CHECK(graph.connect(hash, 0, previous, 1) && !graph.connect(hash, 0, previous, 0));  // chỉ next được nối ngược
    evaluateGroups(graph, bench.placed, types);
    CHECK(out.busy() && graph.find(view)->waiting() && !out.progress().empty() && std::string(out.actionLabel()) == "Stop");
    finish();
    CHECK(result() == sha(toBytes("seed"), 1000) && out.status() == "Ran 1000 rounds" && !out.busy());
    CHECK(graph.find(hash)->outputValue(0) == sha(toBytes("seed"), 1));  // bên trong hiện vòng đầu

    // Cùng dữ liệu thì không chạy lại; di chuyển node cũng vậy.
    graph.find(seed)->setLocal(0, toBytes("seed"));
    for (ProjectNode& p : bench.placed)
        p.x += 50;
    evaluateGroups(graph, bench.placed, types);
    CHECK(!out.busy() && result() == sha(toBytes("seed"), 1000));
    // Đổi dữ liệu khi đang chạy: kết quả cuối là của dữ liệu mới.
    out.setNumber(0, 100000);
    evaluateGroups(graph, bench.placed, types);
    CHECK(out.busy());
    graph.find(seed)->setLocal(0, toBytes("other"));
    out.setNumber(0, 3);
    finish();
    CHECK(result() == sha(toBytes("other"), 3));

    // Dừng rồi chạy lại.
    out.setNumber(0, 100000);
    evaluateGroups(graph, bench.placed, types);
    out.runAction();
    finish();
    CHECK(result().empty() && out.status() == "Stopped" && std::string(out.actionLabel()) == "Run again");
    out.setNumber(0, 5);
    finish();
    CHECK(result() == sha(toBytes("other"), 5) && out.actionLabel() == nullptr);
    out.setNumber(0, 100000);
    evaluateGroups(graph, bench.placed, types);
    out.runAction();
    finish();
    out.runAction();
    evaluateGroups(graph, bench.placed, types);
    CHECK(out.busy());

    for (const std::int64_t bad : {0, 1000001, -1}) {
        out.setNumber(0, bad);
        finish();
        CHECK(out.error() == "rounds must be 1 to 1000000" && result().empty());
    }
    out.setNumber(0, 7);
    finish();

    // Lưu, nạp và undo giữ nguyên cách lặp.
    {
        Project project;
        copyNodes(graph, bench.placed, {seed, group, view}, true, project.graph, project.nodes, 0, 0, types);
        Project loaded = importProject(exportProject(project, types), types);
        finishRepeats(loaded.graph, loaded.nodes);
        bool found = false;
        for (const auto& [id, node] : loaded.graph.nodes())
            found = found || (node->title() == "Hex" && node->outputValue(0) == sha(toBytes("other"), 7));
        CHECK(found);
    }

    // Nhóm lặp trong nhóm lặp: 4 lần 7 vòng, mỗi nhóm có node Previous Round riêng.
    const NodeId outer = makeGroup(graph, bench.placed, {group}, types).id;
    const NodeId outerIn = endOf(graph, bench.placed, outer, GroupRole::Inputs);
    Node& outerOut = *graph.find(endOf(graph, bench.placed, outer, GroupRole::Outputs));
    const NodeId outerPrevious = addInside(bench, outer, "Previous Round");
    CHECK(graph.connect(outerIn, 0, outerPrevious, 0) && graph.connect(outerPrevious, 0, inId, 0)
          && graph.connect(outId, 0, outerPrevious, 1));
    outerOut.setChoice(0, 1);
    outerOut.setNumber(0, 4);
    finish();
    CHECK(result() == sha(toBytes("other"), 28));
    outerOut.setNumber(0, 100000);
    evaluateGroups(graph, bench.placed, types);
    outerOut.runAction();
    finish();
    CHECK(outerOut.status() == "Stopped");
}

// Nối một chuỗi N lần từ đúng một input, theo cả hai cách.
// Output của nhóm lặp vòng về input của chính nó, dù bên trong không có đường nối input đó với output.
void testRepeatFeedsItself()
{
    const auto& types = builtinNodes();
    Bench bench;
    Graph& graph = bench.graph;
    // Nhóm có một Text đi ra và một Hash nhận vào, không nối với nhau.
    const auto loose = [&] {
        const NodeId text = bench.add("Text");
        const NodeId hash = bench.add("Hash");
        const NodeId before = bench.add("Text");
        const NodeId after = bench.add("Hash");
        graph.find(text)->setLocal(0, toBytes("a"));
        CHECK(graph.connect(before, 0, hash, 0) && graph.connect(text, 0, after, 0));
        const NodeId group = makeGroup(graph, bench.placed, {text, hash}, types).id;
        CHECK(group != 0);
        bench.remove(before);
        Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
        out.setChoice(0, 1);
        out.setNumber(0, 3);
        return std::pair(group, after);
    };
    const auto end = [&](NodeId group, GroupRole role) { return endOf(graph, bench.placed, group, role); };
    const auto problem = [&](NodeId group) { return graph.find(end(group, GroupRole::Outputs))->error(); };

    const auto [group, after] = loose();
    finishRepeats(graph, bench.placed);
    CHECK(problem(group).empty());
    CHECK(graph.connect(after, 0, end(group, GroupRole::Inputs), 0));
    evaluateGroups(graph, bench.placed, types);  // trước đây không bao giờ dừng
    CHECK(problem(group) == "the result goes back into an input of the same group");
    graph.disconnect(end(group, GroupRole::Inputs), 0);
    finishRepeats(graph, bench.placed);
    CHECK(problem(group).empty());

    // Vòng đi qua một nhóm lặp khác cũng vậy.
    const auto [other, last] = loose();
    CHECK(graph.connect(after, 0, end(other, GroupRole::Inputs), 0));
    finishRepeats(graph, bench.placed);
    CHECK(problem(group).empty() && problem(other).empty());
    CHECK(graph.connect(last, 0, end(group, GroupRole::Inputs), 0));
    evaluateGroups(graph, bench.placed, types);
    CHECK(!problem(group).empty() && !problem(other).empty());
}

void testManyGates()
{
    const auto& types = builtinNodes();
    Project project;
    const auto place = [&](const char* name) {
        const auto type = std::find_if(types.begin(), types.end(), [&](const NodeType& t) { return t.name == name; });
        const NodeId id = project.graph.add(type->make());
        project.nodes.push_back({id, static_cast<int>(type - types.begin()), 0, 0});
        return id;
    };
    std::vector<NodeId> ids{place("Text"), place("Text")};
    project.graph.find(ids[0])->setLocal(0, toBytes("ab"));
    project.graph.find(ids[1])->setLocal(0, toBytes("cd"));
    for (std::size_t i = 2; i < 400; ++i) {
        ids.push_back(place("XOR"));
        CHECK(project.graph.connect(ids[i - 2], 0, ids[i], 0) && project.graph.connect(ids[i - 1], 0, ids[i], 1));
    }
    Project opened = importProject(exportProject(project, types), types);
    evaluate(opened.graph);
    CHECK(opened.graph.links().size() == 796);
    // Dãy lặp lại sau mỗi ba node: a, b, a xor b.
    CHECK(opened.graph.find(opened.nodes[399].id)->outputValue(0) == toBytes("ab"));
    // Bỏ một node thì dây của nó mất theo, node phía sau vẫn nối đúng.
    opened.graph.remove(opened.nodes[200].id);
    CHECK(opened.graph.links().size() == 792 && opened.graph.linkTo(opened.nodes[201].id, 1) == nullptr
          && opened.graph.linkTo(opened.nodes[201].id, 0) != nullptr && opened.graph.linksFrom(opened.nodes[199].id).size() == 1);
}

void testRepeatText()
{
    const auto& types = builtinNodes();
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId word = bench.add("Text");
    const NodeId pass = bench.add("Text");
    const NodeId view = bench.add("Text");
    graph.find(word)->setLocal(0, toBytes("abc"));
    CHECK(graph.connect(word, 0, pass, 0) && graph.connect(pass, 0, view, 0));
    const NodeId group = makeGroup(graph, bench.placed, {pass}, types).id;
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    const auto finish = [&] { finishRepeats(graph, bench.placed); };
    const auto result = [&] { return toString(graph.find(view)->outputValue(0)); };
    CHECK(!out.toggles()[0].visible && !out.toggles()[1].visible);
    out.setChoice(0, 1);
    out.setNumber(0, 5);
    finish();
    CHECK(result() == "abc" && out.toggles()[0].visible && !out.toggles()[1].visible);
    out.setToggle(0, true);
    finish();
    CHECK(result() == "abcabcabcabcabc");
    out.setToggle(0, false);

    // Cộng dồn bằng Previous Round, có dấu ngăn cách: bắt đầu từ chính chuỗi đó.
    const NodeId inId = endOf(graph, bench.placed, group, GroupRole::Inputs);
    const NodeId outId = endOf(graph, bench.placed, group, GroupRole::Outputs);
    const NodeId previous = addInside(bench, group, "Previous Round");
    const NodeId join = addInside(bench, group, "Concat");
    choose(*graph.find(previous), "Text");
    graph.find(join)->setChoice(1, 1);
    CHECK(graph.connect(previous, 0, join, 0) && graph.connect(inId, 0, join, 1) && graph.connect(join, 0, previous, 1)
          && graph.connect(join, 0, outId, 0));
    finish();
    CHECK(result() == "abcabcabcabcabc");  // start để trống
    CHECK(graph.connect(inId, 0, previous, 0));
    graph.find(join)->setLocal(8, toBytes(", "));
    out.setNumber(0, 4);
    finish();
    CHECK(result() == "abc, abc, abc, abc, abc");
    CHECK(graph.find(inId)->inputs()[0].visible && !graph.find(inId)->inputs()[1].visible);

    // Node chỉ ảnh hưởng tới vòng sau, không tới output của vòng này, đổi thì vẫn chạy lại.
    const NodeId upper = addInside(bench, group, "Concat");
    graph.find(upper)->setChoice(1, 1);
    CHECK(graph.connect(join, 0, upper, 0) && graph.connect(upper, 0, previous, 1));
    graph.find(upper)->setLocal(1, toBytes("!"));
    out.setNumber(0, 2);
    finish();
    CHECK(result() == "abc, abc!, abc");
    graph.find(upper)->setLocal(1, toBytes("?"));
    finish();
    CHECK(result() == "abc, abc?, abc");

    // Gom một phần của vòng lặp thành nhóm con không lặp: node vẫn theo nhóm lặp bên ngoài.
    const GroupResult inner = makeGroup(graph, bench.placed, {join}, types);
    CHECK(inner.error.empty());
    finish();
    CHECK(result() == "abc, abc?, abc");
    CHECK(!makeGroup(graph, bench.placed, {previous}, types).error.empty());  // vòng nối đi ra ngoài rồi quay lại
    CHECK(makeGroup(graph, bench.placed, {previous, inner.id, upper}, types).error.empty());
    finish();
    CHECK(result() == "abc, abc?, abc" && graph.find(previous)->status().empty());

    // Lưu, nạp và chép giữ dây nối ngược.
    {
        const Project loaded = importProject(exportProject({}, types), types);
        CHECK(loaded.nodes.empty());
        Project copy;
        copyNodes(graph, bench.placed, {word, group, view}, true, copy.graph, copy.nodes, 0, 0, types);
        CHECK(copy.graph.links().size() == graph.links().size());
        Project again = importProject(exportProject(copy, types), types);
        CHECK(again.graph.links().size() == graph.links().size());
        finishRepeats(again.graph, again.nodes);
        CHECK(std::any_of(again.graph.nodes().begin(), again.graph.nodes().end(), [](const auto& n) {
            return n.second->title() == "Text" && toString(n.second->outputValue(0)) == "abc, abc?, abc";
        }));
    }
    out.setChoice(0, 0);
    finish();
    CHECK(graph.find(previous)->status() == "Turn on Repeat in its group" && result() == "abc, abc");
}

// Bộ đếm vòng, lỗi giữa chừng, nhánh tắt và những node không được lặp.
// Nhóm dò PIN từ SHA-256 của nó: input là hash, output là pin và found.
struct PinSearch {
    Bench bench;
    NodeId target = bench.add("Hex");
    NodeId count = bench.add("Round Number");
    NodeId digits = bench.add("Number to Text");
    NodeId hash = bench.add("Hash");
    NodeId compare = bench.add("Compare");
    NodeId pin = bench.add("Text");
    NodeId group = 0;

    PinSearch()
    {
        Graph& graph = bench.graph;
        graph.find(digits)->setLocal(1, toBytes("4"));
        CHECK(graph.connect(count, 0, digits, 0) && graph.connect(digits, 0, hash, 0) && graph.connect(hash, 0, compare, 0)
              && graph.connect(target, 0, compare, 1) && graph.connect(digits, 0, pin, 0));
        group = makeGroup(graph, bench.placed, {count, digits, hash, compare}, builtinNodes()).id;
        CHECK(addPort(end(GroupRole::Outputs)) && graph.connect(compare, 0, endOf(graph, bench.placed, group, GroupRole::Outputs), 1));
        end(GroupRole::Outputs).setOutputLabel(1, "found");
        end(GroupRole::Outputs).setChoice(0, 1);
        look("0427");
    }
    Node& end(GroupRole role) { return *bench.graph.find(endOf(bench.graph, bench.placed, group, role)); }
    void look(const std::string& secret)
    {
        Graph one;
        const NodeId id = add<HashNode>(one);
        one.find(id)->setLocal(0, toBytes(secret));
        evaluate(one);
        bench.graph.find(target)->setLocal(0, one.find(id)->outputValue(0));
    }
    void finish() { finishRepeats(bench.graph, bench.placed); }
    std::string found() { return toString(bench.graph.find(pin)->outputValue(0)); }
};

void testRepeatStop()
{
    PinSearch search;
    Graph& graph = search.bench.graph;
    Node& out = search.end(GroupRole::Outputs);
    Node& in = search.end(GroupRole::Inputs);
    evaluateGroups(graph, search.bench.placed, builtinNodes());
    CHECK(canStop(out, 1) && !canStop(out, 0) && !canCount(in, 0));
    out.setNumber(Rounds, 10000);
    out.setNumber(StopWhen, 1);
    search.finish();
    CHECK(search.found() == "0427" && out.status() == "Found in round 428 of 10000" && boolText(out.outputValue(1)) == "true");
    search.look("0000");  // ngay vòng đầu
    search.finish();
    CHECK(search.found() == "0000" && out.status() == "Found in round 1 of 10000");

    // Không tìm thấy thì không đưa ra giá trị của vòng cuối.
    out.setNumber(Rounds, 300);
    search.look("0300");
    search.finish();
    CHECK(search.found().empty() && graph.find(search.pin)->inactive() && out.error().empty());
    CHECK(out.status() == "Ran 300 rounds, \"found\" was never true" && boolText(out.outputValue(1)) == "false");
    search.look("0299");  // vòng cuối
    search.finish();
    CHECK(search.found() == "0299" && out.status() == "Found in round 300 of 300");
    // Ghép các vòng: lấy tới hết vòng dừng.
    out.setToggle(0, true);
    search.look("0002");
    search.finish();
    CHECK(search.found() == "000000010002");
    search.look("9999");
    out.setNumber(Rounds, 2);
    search.finish();
    CHECK(search.found() == "00000001" && boolText(out.outputValue(1)) == "false");
    out.setToggle(0, false);

    // Số vòng lấy từ một input: port mới không cần nối vào đâu bên trong.
    const NodeId amount = search.bench.add("Math");
    graph.find(amount)->setLocal(0, toBytes("300"));
    graph.find(amount)->setLocal(1, toBytes("1"));
    CHECK(addPort(in) && canCount(in, 1) && graph.connect(amount, 0, endOf(graph, search.bench.placed, search.group, GroupRole::Inputs), 1));
    in.setInputLabel(1, "limit");
    out.setNumber(RoundsFrom, 1);
    search.look("0300");
    search.finish();
    CHECK(search.found() == "0300" && out.status() == "Found in round 301 of 301");
    graph.find(amount)->setLocal(1, toBytes("0"));  // chỉ đổi số vòng
    search.finish();
    CHECK(search.found().empty() && out.status().starts_with("Ran 300 rounds"));
    graph.find(amount)->setLocal(0, toBytes("0"));
    search.finish();
    CHECK(out.error() == "\"limit\" must be 1 to 1000000");
    graph.disconnect(endOf(graph, search.bench.placed, search.group, GroupRole::Inputs), 1);
    search.finish();
    CHECK(out.error() == "\"limit\" must be 1 to 1000000");
    removePort(in, 1);  // mất port thì lại dùng số trong panel
    search.finish();
    CHECK(out.error().empty() && out.status().starts_with("Ran 2 rounds"));

    // Lưu và nạp giữ điều kiện dừng. Port dừng không còn là bool thì báo lỗi, bị xóa thì chạy đủ số vòng.
    out.setNumber(Rounds, 10000);
    search.look("0042");
    Project copy;
    copyNodes(graph, search.bench.placed, {search.target, search.group, search.pin}, true, copy.graph, copy.nodes, 0, 0, builtinNodes());
    Project again = importProject(exportProject(copy, builtinNodes()), builtinNodes());
    finishRepeats(again.graph, again.nodes);
    CHECK(std::any_of(again.graph.nodes().begin(), again.graph.nodes().end(),
                      [](const auto& n) { return n.second->status() == "Found in round 43 of 10000"; }));
    out.setNumber(Rounds, 5);
    const NodeId outId = endOf(graph, search.bench.placed, search.group, GroupRole::Outputs);
    CHECK(graph.connect(search.digits, 0, outId, 1));
    search.finish();
    CHECK(out.error() == "\"found\" must be true or false to stop");
    removePort(out, 1);
    search.finish();
    CHECK(out.error().empty() && out.status() == "Ran 5 rounds" && search.found() == "0004");

    // Lặp theo khối cũng dừng được: ghép tới hết khối có "!".
    Bench blocks;
    const NodeId data = blocks.add("Text");
    const NodeId check = blocks.add("Check");
    const NodeId pass = blocks.add("Text");
    const NodeId view = blocks.add("Text");
    blocks.graph.find(data)->setLocal(0, toBytes("abcd!efg"));
    blocks.graph.find(check)->setChoice(0, 1);
    blocks.graph.find(check)->setLocal(1, toBytes("!"));
    CHECK(blocks.graph.connect(data, 0, pass, 0) && blocks.graph.connect(pass, 0, check, 0) && blocks.graph.connect(pass, 0, view, 0));
    const NodeId box = makeGroup(blocks.graph, blocks.placed, {pass, check}, builtinNodes()).id;
    const NodeId boxOut = endOf(blocks.graph, blocks.placed, box, GroupRole::Outputs);
    Node& ends = *blocks.graph.find(boxOut);
    CHECK(addPort(ends) && blocks.graph.connect(check, 0, boxOut, 1));
    ends.setChoice(0, 2);
    ends.setNumber(BlockSize, 2);
    ends.setNumber(StopWhen, 1);
    finishRepeats(blocks.graph, blocks.placed);
    CHECK(toString(blocks.graph.find(view)->outputValue(0)) == "abcd!e" && ends.status() == "Found in round 3 of 4");
}

// Mỗi vòng một dòng: thử từng từ trong danh sách tới khi trùng hash.
void testRepeatLines()
{
    PinSearch search;
    Graph& graph = search.bench.graph;
    Node& out = search.end(GroupRole::Outputs);
    Node& in = search.end(GroupRole::Inputs);
    const NodeId inId = endOf(graph, search.bench.placed, search.group, GroupRole::Inputs);
    const NodeId outId = endOf(graph, search.bench.placed, search.group, GroupRole::Outputs);
    const NodeId words = search.bench.add("Text");
    const NodeId word = addInside(search.bench, search.group, "Text");
    CHECK(addPort(in) && graph.connect(inId, 1, word, 0) && graph.connect(word, 0, search.hash, 0) && graph.connect(word, 0, outId, 0)
          && graph.connect(words, 0, inId, 1));
    out.setChoice(0, 3);
    out.setNumber(Split, 1);
    CHECK(out.toggles()[2].visible && out.toggles()[2].on && !out.toggles()[1].visible);
    const auto run = [&](const std::string& list) {
        graph.find(words)->setLocal(0, toBytes(list));
        search.finish();
        CHECK(out.error().empty());
        return search.found();
    };
    CHECK(run("one\ntwo\r\n\nmật khẩu\n") == "one\ntwo\n\nmật khẩu" && out.status() == "Ran 4 rounds");
    CHECK(graph.find(inId)->outputValue(1) == toBytes("one"));  // bên trong hiện dòng đầu
    CHECK(run("one") == "one" && run("\n") .empty() && out.status() == "Ran 1 round" && run("").empty() && out.status() == "Ran 0 rounds");

    out.setNumber(StopWhen, 1);
    out.setToggle(2, false);
    search.look("letmein");
    CHECK(run("123456\nletmein\nqwerty") == "letmein" && out.status() == "Found in round 2 of 3");
    CHECK(run("123456\nletmein \nqwerty").empty() && boolText(out.outputValue(1)) == "false");
    CHECK(run("").empty() && boolText(out.outputValue(1)) == "false");

    // Kết quả bytes thì ghép liền nhau, không thêm xuống dòng.
    out.setNumber(StopWhen, std::nullopt);
    out.setToggle(2, true);
    CHECK(graph.connect(search.hash, 0, outId, 0));
    run("a\nb\nc");
    CHECK(graph.find(search.pin)->outputValue(0).size() == 3 * 32);

    graph.find(words)->setLocal(0, Bytes(1'000'001, '\n'));
    search.finish();
    CHECK(out.error() == "1000001 lines, at most 1000000");
}

// Xem dữ liệu bên trong nhóm ở một vòng bất kỳ.
void testRepeatView()
{
    const auto& types = builtinNodes();
    PinSearch search;  // chỉ phụ thuộc số thứ tự vòng
    Graph& graph = search.bench.graph;
    Node& hashNode = *graph.find(search.hash);
    auto& out = static_cast<GroupEndNode&>(search.end(GroupRole::Outputs));
    out.setNumber(Rounds, 10000);
    out.setNumber(StopWhen, 1);
    CHECK(out.viewable() == 0);
    search.finish();
    CHECK(out.viewable() == 428 && out.viewed().round == 0 && toString(hashNode.inputValue(0)) == "0000");
    // Node phía sau nhóm không được tính lại khi đổi vòng, nếu không RSA hay PSS sẽ cho giá trị khác.
    const std::uint64_t behind = graph.find(search.pin)->computed();
    const std::uint64_t box = graph.find(search.compare)->computed();
    out.view(100);
    search.finish();
    CHECK(out.viewed().round == 100 && toString(hashNode.inputValue(0)) == "0100" && search.found() == "0427");
    CHECK(graph.find(search.pin)->computed() == behind && graph.find(search.compare)->computed() > box);
    CHECK(boolText(graph.find(search.compare)->outputValue(0)) == "false");
    out.view(1'000'000);  // quá thì lấy vòng cuối, là vòng tìm thấy
    search.finish();
    CHECK(toString(hashNode.inputValue(0)) == "0427" && boolText(graph.find(search.compare)->outputValue(0)) == "true");
    out.view(-5);
    search.finish();
    CHECK(out.viewed().round == 0 && toString(hashNode.inputValue(0)) == "0000" && graph.find(search.pin)->computed() == behind);
    // Đổi dữ liệu thì quay về vòng đầu; tắt Repeat cũng vậy.
    out.view(7);
    search.finish();
    CHECK(toString(hashNode.inputValue(0)) == "0007");
    search.look("0005");
    search.finish();
    CHECK(out.viewed().round == 0 && out.viewWanted() == 0 && toString(hashNode.inputValue(0)) == "0000" && search.found() == "0005");
    out.view(3);
    search.finish();
    out.setChoice(0, 0);
    search.finish();
    CHECK(toString(hashNode.inputValue(0)) == "0000" && out.viewable() == 0 && search.found() == "0000");
    out.setChoice(0, 1);
    search.finish();
    CHECK(toString(hashNode.inputValue(0)) == "0000" && out.viewable() == 6);

    // Nhóm có Previous Round: phải chạy tới vòng đó. Hai node giữ hai giá trị khác nhau, cắt theo dòng.
    Bench bench;
    Graph& chain = bench.graph;
    const NodeId list = bench.add("Text");
    const NodeId join = bench.add("Concat");
    const NodeId view = bench.add("Text");
    chain.find(join)->setChoice(1, 1);
    chain.find(list)->setLocal(0, toBytes("a\nb\nc\nd"));
    CHECK(chain.connect(list, 0, join, 1) && chain.connect(join, 0, view, 0));
    const NodeId group = makeGroup(chain, bench.placed, {join}, types).id;
    const NodeId inId = endOf(chain, bench.placed, group, GroupRole::Inputs);
    auto& ends = static_cast<GroupEndNode&>(*chain.find(endOf(chain, bench.placed, group, GroupRole::Outputs)));
    const NodeId last = addInside(bench, group, "Previous Round");  // dòng của vòng trước
    const NodeId sum = addInside(bench, group, "Previous Round");   // mọi thứ tới vòng trước
    for (const NodeId id : {last, sum})
        choose(*chain.find(id), "Text");
    chain.find(last)->setLocal(0, toBytes("-"));
    CHECK(chain.connect(inId, 0, last, 1) && chain.connect(sum, 0, join, 0) && chain.connect(join, 0, sum, 1));
    ends.setChoice(0, 3);
    ends.setToggle(2, false);
    const auto finish = [&] { finishRepeats(chain, bench.placed); };
    const auto value = [&](NodeId id) { return toString(chain.find(id)->outputValue(0)); };
    finish();
    CHECK(value(view) == "abcd" && value(last) == "-" && value(sum).empty() && value(join) == "a");
    ends.view(2);
    evaluateGroups(chain, bench.placed, types);
    CHECK(value(view) == "abcd");  // trong lúc chạy tới vòng cần xem, kết quả của nhóm vẫn còn
    finish();
    CHECK(value(last) == "b" && value(sum) == "ab" && value(join) == "abc" && value(view) == "abcd");
    ends.view(3);
    evaluateGroups(chain, bench.placed, types);
    ends.view(1);  // đổi ý khi đang chạy
    finish();
    CHECK(value(last) == "a" && value(join) == "ab" && ends.viewed().round == 1);
    ends.view(0);
    finish();
    CHECK(value(last) == "-" && value(join) == "a");

    // Dừng khi đang chạy tới vòng cần xem: giữ vòng cũ, không mất kết quả.
    ends.view(2);
    evaluateGroups(chain, bench.placed, types);
    if (ends.busy())
        ends.runAction();
    finish();
    CHECK(value(view) == "abcd" && ends.viewWanted() == ends.viewed().round);

    // Xem được vòng bị lỗi, và sửa xong thì chạy lại.
    chain.find(list)->setLocal(0, toBytes("1\n2\nx\n4"));
    const NodeId bytes = addInside(bench, group, "Decode");
    choose(*chain.find(bytes), "Hex");
    const NodeId twice = addInside(bench, group, "Concat");
    chain.find(twice)->setChoice(1, 1);
    CHECK(chain.connect(inId, 0, twice, 0) && chain.connect(inId, 0, twice, 1) && chain.connect(twice, 0, bytes, 0)
          && chain.connect(bytes, 0, endOf(chain, bench.placed, group, GroupRole::Outputs), 0));
    finish();
    CHECK(ends.error().starts_with("Round 3: ") && ends.viewable() == 3);
    ends.view(2);
    finish();
    CHECK(!chain.find(bytes)->error().empty() && value(twice) == "xx" && ends.error().starts_with("Round 3: "));
    chain.find(list)->setLocal(0, toBytes("1\n2\n3\n4"));
    finish();
    CHECK(ends.error().empty() && ends.viewed().round == 0 && value(twice) == "11" && chain.find(view)->outputValue(0) == Bytes{0x44});

    // Nhóm lặp bên trong chạy theo vòng đang xem của nhóm ngoài.
    const NodeId outer = makeGroup(chain, bench.placed, {group}, types).id;
    auto& outerOut = static_cast<GroupEndNode&>(*chain.find(endOf(chain, bench.placed, outer, GroupRole::Outputs)));
    outerOut.setChoice(0, 3);
    ends.setChoice(0, 1);
    ends.setNumber(Rounds, 2);
    finish();
    CHECK(outerOut.error().empty() && outerOut.viewable() == 4);
    outerOut.view(3);
    finish();
    CHECK(value(twice) == "44" && ends.outputValue(0) == Bytes{0x44} && chain.find(view)->outputValue(0) == Bytes({0x11, 0x22, 0x33, 0x44}));
}

// Các vòng chạy trên nhiều luồng phải cho kết quả như chạy lần lượt.
void testRepeatParallel()
{
    PinSearch search;
    Node& out = search.end(GroupRole::Outputs);
    out.setNumber(Rounds, 40000);
    search.finish();
    CHECK(search.found() == "39999");
    out.setNumber(StopWhen, 1);
    for (const char* pin : {"0003", "9876", "31234", "39999"}) {
        search.look(pin);
        search.finish();
        CHECK(search.found() == pin && out.status() == "Found in round " + std::to_string(std::stoi(pin) + 1) + " of 40000");
    }

    // Mỗi dòng một vòng: ghép đúng thứ tự, dừng ở dòng đạt điều kiện đầu tiên, báo lỗi của dòng hỏng đầu tiên.
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId list = bench.add("Text"), decode = bench.add("Decode"), check = bench.add("Check"), view = bench.add("Text");
    CHECK(graph.connect(list, 0, decode, 0) && graph.connect(decode, 0, check, 0) && graph.connect(decode, 0, view, 0));
    graph.find(decode)->setChoice(0, 2);
    graph.find(check)->setChoice(0, 1);
    graph.find(check)->setLocal(1, toBytes("stop"));
    const NodeId group = makeGroup(graph, bench.placed, {decode, check}, builtinNodes()).id;
    Node& end = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    CHECK(addPort(end) && graph.connect(check, 0, endOf(graph, bench.placed, group, GroupRole::Outputs), 1));
    end.setChoice(0, 3);
    const auto run = [&](const std::map<int, std::string>& special) {
        std::string text;
        std::string expected;
        for (int i = 0; i < 30000; ++i) {
            const auto at = special.find(i);
            const std::string word = at != special.end() ? at->second : "w" + std::to_string(i) + ".";
            for (const char c : word) {
                char hex[4];
                std::snprintf(hex, sizeof hex, "%02x", static_cast<unsigned>(c));
                text += word == "bad" ? "zz" : hex;
            }
            text += "\n";
            expected += word;
        }
        graph.find(list)->setLocal(0, toBytes(text));
        finishRepeats(graph, bench.placed);
        return expected;
    };
    const std::string whole = run({});
    CHECK(toString(graph.find(view)->outputValue(0)) == whole && end.status() == "Ran 30000 rounds");
    end.setNumber(StopWhen, 1);
    const std::string all = run({{20000, "stop"}, {20001, "stop"}, {29000, "bad"}});
    CHECK(end.status() == "Found in round 20001 of 30000" && toString(graph.find(view)->outputValue(0)) == all.substr(0, all.find("stop") + 4));
    run({{25000, "bad"}, {25500, "stop"}, {29000, "bad"}});
    CHECK(end.error().starts_with("Round 25001: ") && graph.find(view)->waiting());
}

void testRepeatSkip()
{
    // Thử lần lượt từng khóa AES-GCM: khóa sai làm node báo lỗi, khóa đúng ra dữ liệu.
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId keys = bench.add("Text"), decode = bench.add("Decode"), data = bench.add("Hex"), iv = bench.add("Hex"), tag = bench.add("Hex");
    const NodeId decrypt = bench.add("AES Decrypt"), view = bench.add("Text");
    Graph one;
    const NodeId encrypt = add<AesEncryptNode>(one);
    one.find(encrypt)->setLocal(0, toBytes("secret"));
    one.find(encrypt)->setLocal(1, Bytes(16, 0x33));
    one.find(encrypt)->setLocal(2, Bytes(12, 7));
    evaluate(one);
    graph.find(data)->setLocal(0, one.find(encrypt)->outputValue(0));
    graph.find(tag)->setLocal(0, one.find(encrypt)->outputValue(1));
    graph.find(iv)->setLocal(0, Bytes(12, 7));
    graph.find(decode)->setChoice(0, 2);
    const auto input = [&](const char* name) {
        const auto& inputs = graph.find(decrypt)->inputs();
        return static_cast<int>(std::find_if(inputs.begin(), inputs.end(), [&](const InputPort& p) { return p.name == name; }) - inputs.begin());
    };
    CHECK(graph.connect(keys, 0, decode, 0) && graph.connect(data, 0, decrypt, 0) && graph.connect(decode, 0, decrypt, input("key")));
    CHECK(graph.connect(iv, 0, decrypt, input("iv")) && graph.connect(tag, 0, decrypt, input("tag")) && graph.connect(decrypt, 0, view, 0));
    const auto list = [](int count, int right) {
        std::string text;
        for (int i = 0; i < count; ++i) {
            char hex[4];
            std::snprintf(hex, sizeof hex, "%02x", i == right ? 0x33 : 0x40 + i % 64);
            for (int k = 0; k < 16; ++k)
                text += hex;
            text += "\n";
        }
        return toBytes(text);
    };
    graph.find(keys)->setLocal(0, list(100, 60));
    const NodeId group = makeGroup(graph, bench.placed, {decode, decrypt}, builtinNodes()).id;
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    out.setChoice(0, 3);
    const auto result = [&] {
        finishRepeats(graph, bench.placed);
        return toString(graph.find(view)->outputValue(0));
    };
    result();
    CHECK(graph.find(view)->waiting() && out.toggles()[3].visible);
    CHECK(!errorSkipped(graph, bench.placed, decrypt, group));
    out.setToggle(3, true);
    CHECK(result() == "secret" && out.status() == "Ran 100 rounds, 99 failed" && out.error().empty());
    CHECK(errorSkipped(graph, bench.placed, decrypt, group) && !errorSkipped(graph, bench.placed, out.groupRole() == GroupRole::Outputs ? endOf(graph, bench.placed, group, GroupRole::Outputs) : 0, group));
    // Không ghép thì lấy của vòng thành công sau cùng, và nhiều luồng cũng cho kết quả đó.
    out.setToggle(2, false);
    CHECK(result() == "secret");
    graph.find(keys)->setLocal(0, list(20000, 11111));
    CHECK(result() == "secret" && out.status() == "Ran 20000 rounds, 19999 failed");
    // Không vòng nào được thì là lỗi, kèm lý do của vòng đầu.
    graph.find(keys)->setLocal(0, list(50, -1));
    result();
    CHECK(out.error().starts_with("Every round failed. Round 1: AES") && graph.find(view)->waiting());
    // Input chưa có dữ liệu thì chờ, không chạy.
    graph.disconnect(keys, 0);
    graph.disconnect(endOf(graph, bench.placed, group, GroupRole::Inputs), 0);
    result();
    CHECK(out.error().empty() && graph.find(view)->waiting());

    // Previous Round giữ giá trị của vòng thành công gần nhất.
    Bench chain;
    Graph& g = chain.graph;
    const NodeId lines = chain.add("Text"), hex = chain.add("Decode"), join = chain.add("Concat"), last = chain.add("Text");
    g.find(lines)->setLocal(0, toBytes("61\nzz\n62\nzz\nzz\n63"));
    g.find(hex)->setChoice(0, 2);
    CHECK(g.connect(lines, 0, hex, 0) && g.connect(hex, 0, join, 1) && g.connect(join, 0, last, 0));
    const NodeId shell = makeGroup(g, chain.placed, {hex, join}, builtinNodes()).id;
    const NodeId previous = chain.add("Previous Round");
    chain.placed.back().group = shell;
    CHECK(g.connect(previous, 0, join, 0) && g.connect(join, 0, previous, 1));
    Node& end = *g.find(endOf(g, chain.placed, shell, GroupRole::Outputs));
    end.setChoice(0, 3);
    end.setToggle(2, false);
    end.setToggle(3, true);
    finishRepeats(g, chain.placed);
    CHECK(toString(g.find(last)->outputValue(0)) == "abc" && end.status() == "Ran 6 rounds, 3 failed");
}

void testRoundTable()
{
    // Cắt theo dòng: cột đầu là dòng của vòng đó, vòng lỗi chỉ có lý do.
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId lines = bench.add("Text"), decode = bench.add("Decode"), length = bench.add("Length");
    CHECK(graph.connect(lines, 0, decode, 0) && graph.connect(decode, 0, length, 0));
    graph.find(decode)->setChoice(0, 2);
    graph.find(lines)->setLocal(0, toBytes("6162\nzz\n61\n616263646566676869\n"));
    const NodeId group = makeGroup(graph, bench.placed, {decode, length}, builtinNodes()).id;
    auto& out = static_cast<GroupEndNode&>(*graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs)));
    CHECK(addPort(out) && addPort(out) && graph.connect(decode, 0, endOf(graph, bench.placed, group, GroupRole::Outputs), 0));
    CHECK(graph.connect(length, 0, endOf(graph, bench.placed, group, GroupRole::Outputs), 1));
    out.setOutputLabel(0, "decoded, \"raw\"");
    out.setOutputLabel(1, "size");
    out.setChoice(0, 3);
    out.setToggle(3, true);
    finishRepeats(graph, bench.placed);
    CHECK(out.result() && out.result()->table.rows.empty());
    out.setToggle(4, true);
    evaluateGroups(graph, bench.placed, builtinNodes());
    finishRepeats(graph, bench.placed);
    const RoundTable& table = out.result()->table;
    CHECK(table.columns.size() == 3 && table.columns[1].name == "decoded, \"raw\"" && table.rows.size() == 4 && !table.cut);
    CHECK(cellText(table, table.rows[0], 0, 64) == "6162" && cellText(table, table.rows[0], 1, 64) == "6162"
          && cellText(table, table.rows[3], 1, 4) == "61626364... (9 bytes)");
    CHECK(!table.rows[1].cells[1].present && table.rows[1].error.find("Bad character") != std::string::npos);
    CHECK((pickRows(table, "", false, 2, false) == std::vector<int>{1, 2, 0, 3}) && (pickRows(table, "", true, 2, true) == std::vector<int>{3, 0, 2}));
    CHECK((pickRows(table, "BAD char", false, RoundColumn, false) == std::vector<int>{1}) && (pickRows(table, "6162", false, RoundColumn, true) == std::vector<int>{3, 0}));
    CHECK(toCsv(table, {0, 1}).starts_with("round,text,\"decoded, \"\"raw\"\"\",size,error\r\n1,6162,6162,2,\r\n2,zz,,,"));

    // Chạy nhiều luồng thì các hàng vẫn đúng thứ tự, và chỉ giữ những vòng đầu.
    PinSearch search;
    auto& end = static_cast<GroupEndNode&>(search.end(GroupRole::Outputs));
    end.setNumber(Rounds, RoundTable::maxRows + 500);
    end.setToggle(4, true);
    search.finish();
    const RoundTable& pins = end.result()->table;
    CHECK(pins.cut && static_cast<std::int64_t>(pins.rows.size()) == RoundTable::maxRows);
    bool ordered = true;
    for (std::size_t i = 0; i < pins.rows.size(); ++i)
        ordered = ordered && pins.rows[i].round == static_cast<std::int64_t>(i);
    CHECK(ordered && cellText(pins, pins.rows[427], 0, 64) == "0427" && cellText(pins, pins.rows[427], 1, 64) == "true");
    CHECK((pickRows(pins, "", false, 1, true).front() == 427));
}

void testRepeatRounds()
{
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const NodeId toNumber = bench.add("Number to Bytes");
    const NodeId concat = bench.add("Concat");
    const NodeId random = bench.add("Random");
    const NodeId start = bench.add("Hex");
    const NodeId view = bench.add("Hex");
    graph.find(random)->runAction();
    graph.find(toNumber)->setChoice(0, 0);
    CHECK(graph.connect(start, 0, concat, 0) && graph.connect(toNumber, 0, concat, 1) && graph.connect(concat, 0, view, 0));
    evaluate(graph);
    const NodeId group = makeGroup(graph, bench.placed, {toNumber, concat, random}, types).id;
    Node& in = *graph.find(endOf(graph, bench.placed, group, GroupRole::Inputs));
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    const auto finish = [&] { finishRepeats(graph, bench.placed); };
    const NodeId inId = endOf(graph, bench.placed, group, GroupRole::Inputs);
    const NodeId round = addInside(bench, group, "Round Number");
    const NodeId previous = addInside(bench, group, "Previous Round");
    CHECK(graph.connect(round, 0, toNumber, 0) && graph.connect(inId, 0, previous, 0)
          && graph.connect(previous, 0, concat, 0) && graph.connect(concat, 0, previous, 1));
    graph.find(start)->setLocal(0, {0xAA});
    out.setChoice(0, 1);
    out.setNumber(0, 3);
    finish();
    const Bytes one = graph.find(toNumber)->outputValue(0);
    CHECK(one == Bytes(one.size(), 0) && !one.empty());  // vòng đầu, round = 0
    CHECK(graph.find(view)->outputValue(0).size() == 1 + 3 * one.size() && !in.inputs()[1].visible);
    Bytes expected{0xAA};
    for (const std::uint8_t round : {0, 1, 2}) {
        Bytes number(one.size(), 0);
        number[0] = round;  // little endian
        expected.insert(expected.end(), number.begin(), number.end());
    }
    CHECK(graph.find(view)->outputValue(0) == expected);

    // Số vòng vượt quá một byte: lỗi nằm ở vòng 257.
    out.setNumber(0, 300);
    for (int i = 0; i < static_cast<int>(graph.find(toNumber)->choices().size()); ++i)
        for (int o = 0; o < static_cast<int>(graph.find(toNumber)->choices()[i].options.size()); ++o)
            if (graph.find(toNumber)->choices()[i].options[o].starts_with("1 byte"))
                graph.find(toNumber)->setChoice(i, o);
    finish();
    CHECK(out.error().starts_with("Round 257: ") && graph.find(view)->waiting());
    out.setNumber(0, 256);
    finish();
    CHECK(out.error().empty() && graph.find(view)->outputValue(0).size() == 257);

    const NodeId write = bench.add("Write File");
    bench.placed.back().group = group;
    finish();
    CHECK(out.error() == "Write File cannot run inside a repeated group");
    bench.remove(write);
    finish();
    CHECK(out.error().empty() && graph.find(view)->outputValue(0).size() == 257);
}

// Dựng CBC và CTR từ AES-ECB bằng nhóm lặp theo khối, so với node AES.
void testRepeatBlocks()
{
    const auto& types = builtinNodes();
    std::mt19937 random(11);
    const auto bytes = [&](std::size_t size) {
        Bytes data(size);
        for (std::uint8_t& byte : data)
            byte = static_cast<std::uint8_t>(random());
        return data;
    };
    const Bytes key = bytes(16);
    const Bytes iv = bytes(16);
    const Bytes plain = bytes(16 * 40);
    const auto aes = [&](const std::string& mode, const Bytes& data, const Bytes& start) {
        Graph graph;
        const NodeId id = add<AesEncryptNode>(graph);
        Node& node = *graph.find(id);
        choose(node, mode);
        node.setToggle(0, false);
        node.setLocal(0, data);
        node.setLocal(1, key);
        node.setLocal(2, start);
        evaluate(graph);
        CHECK(node.error().empty());
        return node.outputValue(0);
    };
    const auto port = [](const Node& node, const std::string& name) {
        for (int i = 0; i < maxGroupPorts; ++i)
            if (node.inputs()[i].visible && node.inputs()[i].shownName() == name)
                return i;
        return -1;
    };

    // CBC: khối ciphertext trước được XOR vào khối sau, bắt đầu từ iv.
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId data = bench.add("Hex");
    const NodeId start = bench.add("Hex");
    const NodeId mix = bench.add("XOR");
    const NodeId ecb = bench.add("AES Encrypt");
    const NodeId view = bench.add("Hex");
    graph.find(data)->setLocal(0, plain);
    graph.find(start)->setLocal(0, iv);
    choose(*graph.find(ecb), "ECB");
    graph.find(ecb)->setToggle(0, false);
    graph.find(ecb)->setLocal(1, key);
    // iv nối trước nên là port đầu tiên của nhóm: phải chọn đúng port để cắt.
    CHECK(graph.connect(start, 0, mix, 1) && graph.connect(data, 0, mix, 0) && graph.connect(mix, 0, ecb, 0)
          && graph.connect(ecb, 0, view, 0));
    const NodeId group = makeGroup(graph, bench.placed, {mix, ecb}, types).id;
    const NodeId outId = endOf(graph, bench.placed, group, GroupRole::Outputs);
    Node& in = *graph.find(endOf(graph, bench.placed, group, GroupRole::Inputs));
    Node& out = *graph.find(outId);
    const auto finish = [&] { finishRepeats(graph, bench.placed); };
    const NodeId inId = endOf(graph, bench.placed, group, GroupRole::Inputs);
    const NodeId previous = addInside(bench, group, "Previous Round");
    CHECK(graph.connect(inId, port(in, "b"), previous, 0) && graph.connect(previous, 0, mix, 1)
          && graph.connect(ecb, 0, previous, 1));
    out.setChoice(0, 2);
    out.setNumber(2, port(in, "a"));
    finish();
    CHECK(out.error().empty() && out.status() == "Ran 40 rounds");
    const Bytes cbc = graph.find(view)->outputValue(0);
    CHECK(cbc == aes("CBC", plain, iv));
    out.setToggle(1, false);
    finish();
    CHECK(graph.find(view)->outputValue(0) == Bytes(cbc.end() - 16, cbc.end()));  // chỉ khối cuối, như CBC-MAC
    out.setToggle(1, true);
    CHECK(graph.find(mix)->inputValue(0) == Bytes(plain.begin(), plain.begin() + 16));  // bên trong hiện khối đầu

    // Khối cuối thiếu byte thì AES báo lỗi ở đúng vòng đó.
    graph.find(data)->setLocal(0, Bytes(plain.begin(), plain.begin() + 40));
    finish();
    CHECK(out.error().starts_with("Round 3: "));
    graph.find(data)->setLocal(0, plain);
    for (const std::int64_t bad : {0, -5, 1 << 21}) {
        out.setNumber(1, bad);
        finish();
        CHECK(out.error() == "block size must be 1 to 1048576");
    }
    out.setNumber(1, 16);
    // Hai input đều cắt được, mặc định là input đầu, đổi được sang input kia.
    out.setNumber(2, std::nullopt);
    CHECK(repeatPlan(graph, bench.placed, group).splitPort == 0);
    out.setNumber(2, port(in, "a"));
    CHECK(repeatPlan(graph, bench.placed, group).splitPort == port(in, "a"));
    finish();
    CHECK(graph.find(view)->outputValue(0) == cbc);

    // Dữ liệu quá nhiều khối, và dữ liệu rỗng.
    out.setNumber(1, 1);
    graph.find(data)->setLocal(0, Bytes(1'000'001, 0));
    CHECK(graph.connect(data, 0, view, 0));
    choose(*graph.find(ecb), "ECB");
    graph.find(ecb)->setToggle(0, true);
    graph.find(mix)->setToggle(0, true);
    finish();
    CHECK(out.error() == "1000001 blocks, at most 1000000: use a larger block size");
    graph.find(data)->setLocal(0, {});
    finish();
    CHECK(out.error().empty() && out.outputValue(0).empty() && out.status() == "Ran 0 rounds");

    // CTR: mã hóa nonce cùng số thứ tự khối rồi XOR với dữ liệu.
    Bench other;
    Graph& ctr = other.graph;
    const NodeId plainId = other.add("Hex");
    const NodeId counter = other.add("Number to Bytes");
    const NodeId join = other.add("Concat");
    const NodeId cipher = other.add("AES Encrypt");
    const NodeId stream = other.add("XOR");
    const NodeId shown = other.add("Hex");
    ctr.find(plainId)->setLocal(0, plain);
    const Bytes nonce = bytes(8);
    ctr.find(join)->setLocal(0, nonce);
    choose(*ctr.find(cipher), "ECB");
    ctr.find(cipher)->setToggle(0, false);
    ctr.find(cipher)->setLocal(1, key);
    for (int c = 0; c < static_cast<int>(ctr.find(counter)->choices().size()); ++c)
        for (int o = 0; o < static_cast<int>(ctr.find(counter)->choices()[c].options.size()); ++o) {
            const std::string& option = ctr.find(counter)->choices()[c].options[o];
            if (option.starts_with("8 byte") || option.starts_with("Big"))
                ctr.find(counter)->setChoice(c, o);
        }
    CHECK(ctr.connect(counter, 0, join, 1) && ctr.connect(join, 0, cipher, 0) && ctr.connect(cipher, 0, stream, 1)
          && ctr.connect(plainId, 0, stream, 0) && ctr.connect(stream, 0, shown, 0));
    const NodeId box = makeGroup(ctr, other.placed, {counter, join, cipher, stream}, types).id;
    const NodeId boxIn = endOf(ctr, other.placed, box, GroupRole::Inputs);
    Node& boxOut = *ctr.find(endOf(ctr, other.placed, box, GroupRole::Outputs));
    const NodeId round = addInside(other, box, "Round Number");
    CHECK(ctr.connect(round, 0, counter, 0) && !ctr.find(boxIn)->inputs()[1].visible);
    boxOut.setChoice(0, 2);
    finishRepeats(ctr, other.placed);
    Bytes first = nonce;
    first.resize(16, 0);
    CHECK(boxOut.error().empty() && ctr.find(shown)->outputValue(0) == aes("CTR", plain, first));
}

void testDrafts()
{
    const fs::path folder = tempDir() / "drafts";
    CHECK(leftDrafts(folder).empty());
    const fs::path own = newDraftFile(folder);
    CHECK(writeDraft(own, {"/some/where/My project.json", "{\n1}"}));
    CHECK(newDraftFile(folder) != own);
    const auto draft = readDraft(own);
    CHECK(draft && draft->original == "/some/where/My project.json" && draft->project == "{\n1}");
    CHECK(writeDraft(own, {"", "x"}) && readDraft(own)->original.empty() && readDraft(own)->project == "x");
    CHECK(!readDraft(folder / "missing.json"));

    // Lúc khởi động, file mang pid của chính mình là do app cũ để lại; pid không tồn tại cũng vậy.
    const fs::path dead = folder / "draft-999999999.json";
    CHECK(writeDraft(dead, {"/a/b.json", "y"}));
    fs::last_write_time(own, fs::last_write_time(dead) - std::chrono::hours(1));
    writeFile(folder / "draft-1.txt", "");
    writeFile(folder / "draft-x.json", "");
    const std::vector<LeftDraft> left = leftDrafts(folder);
    CHECK(left.size() == 2 && left[0].file == dead && left[0].name == "b" && left[1].file == own && left[1].name.empty());
    CHECK(left[0].time.size() == std::string("14:05, 26/12/2026").size());

    // Một app khác đang chạy thì bản nháp của nó không phải là của ai bỏ lại.
    const pid_t child = fork();
    if (child == 0) {
        pause();
        _exit(0);
    }
    CHECK(writeDraft(folder / ("draft-" + std::to_string(child) + ".json"), {"", "z"}));
    CHECK(leftDrafts(folder).size() == 2);
    kill(child, SIGKILL);
    waitpid(child, nullptr, 0);
    CHECK(leftDrafts(folder).size() == 3);

    // Khôi phục xong thì vẫn là chưa lưu, cho tới khi lưu.
    Bench bench;
    CHECK(bench.history.isSaved(bench.graph, bench.placed));
    const unsigned before = bench.history.version();
    bench.add("Hex");
    bench.record();
    CHECK(bench.history.version() != before);
    bench.history.reset(bench.graph, bench.placed);
    bench.history.markUnsaved();
    CHECK(!bench.history.isSaved(bench.graph, bench.placed));
    bench.history.markSaved(bench.graph, bench.placed);
    CHECK(bench.history.isSaved(bench.graph, bench.placed));
}

void testLibrary()
{
    const fs::path folder = tempDir() / "groups";
    CHECK(listGroups(folder).empty());  // chưa có thư mục
    fs::create_directories(folder / "folder.json");
    CHECK(groupFile(folder, "a/b\\c\n") == folder / "a-b-c-.json");
    CHECK(groupFile(folder, "../x").parent_path() == folder && groupFile(folder, ".x").filename() == "-x.json");
    std::string longName;
    for (int i = 0; i < 100; ++i)
        longName += "ệ";
    const std::string cut = groupFile(folder, longName).stem().string();
    CHECK(cut.size() <= 200 && cut.size() > 190 && toUtf8(toBytes(cut)) == cut);

    writeFile(groupFile(folder, "Mã hóa"), "x");
    writeFile(groupFile(folder, "B"), "x");
    writeFile(folder / "note.txt", "x");
    writeFile(folder / "B.json.xorbench-tmp", "x");
    const std::vector<SavedGroup> groups = listGroups(folder);
    CHECK(groups.size() == 2 && groups[0].name == "B" && groups[1].name == "Mã hóa");
    CHECK(groups[1].file == groupFile(folder, "Mã hóa"));
}

// Bản sao của Write File không tự ghi file.
// Thời gian tính gồm cả việc chạy nền, và không bị lần đưa kết quả ra ghi đè.
void testTook()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId text = bench.add("Text");
    const NodeId kdf = bench.add("KDF");
    const NodeId hash = bench.add("Hash");
    graph.find(text)->setLocal(0, toBytes("password"));
    choose(*graph.find(kdf), "PBKDF2");
    CHECK(graph.connect(text, 0, kdf, 0));
    for (int i = 0; i < static_cast<int>(graph.find(kdf)->numbers().size()); ++i)
        if (graph.find(kdf)->numbers()[i].label == "iterations")
            graph.find(kdf)->setNumber(i, 300000);
    for (int i = 0; i < static_cast<int>(graph.find(kdf)->inputs().size()); ++i)
        if (graph.find(kdf)->inputs()[i].name == "salt")
            graph.find(kdf)->setLocal(i, toBytes("salt salt"));
    evaluate(graph);
    for (int i = 0; i < 1000 && graph.find(kdf)->busy(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        evaluate(graph);
    }
    CHECK(graph.find(kdf)->error().empty() && !graph.find(kdf)->outputValue(0).empty());
    CHECK(graph.find(kdf)->took() > 5 && graph.find(text)->took() < 5);

    // Dữ liệu dài được tính ở luồng khác.
    CHECK(graph.connect(kdf, 0, hash, 0));
    evaluate(graph);
    CHECK(graph.find(hash)->took() < 5);
    graph.find(hash)->setLocal(0, Bytes(std::size_t{64} << 20, 7));
    graph.disconnect(hash, 0);
    evaluate(graph);
    for (int i = 0; i < 1000 && graph.find(hash)->busy(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        evaluate(graph);
    }
    CHECK(!graph.find(hash)->outputValue(0).empty() && graph.find(hash)->took() > 5);
}

void testChangeType()
{
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const NodeId data = bench.add("Text");
    const NodeId key = bench.add("Random");
    const NodeId encrypt = bench.add("AES Encrypt", 300);
    const NodeId hash = bench.add("Hash", 600);
    graph.find(data)->setLocal(0, toBytes("secret text"));
    graph.find(key)->runAction();
    graph.find(encrypt)->setName("Seal");
    const auto portOf = [](const auto& ports, const std::string& name) {
        return static_cast<int>(std::find_if(ports.begin(), ports.end(), [&](const auto& p) { return p.name == name; }) - ports.begin());
    };
    const auto in = [&](NodeId id, const std::string& name) { return portOf(graph.find(id)->inputs(), name); };
    const auto out = [&](NodeId id, const std::string& name) { return portOf(graph.find(id)->outputs(), name); };
    CHECK(graph.connect(data, 0, encrypt, in(encrypt, "plaintext")) && graph.connect(key, 0, encrypt, in(encrypt, "key")));
    CHECK(graph.connect(encrypt, out(encrypt, "ciphertext"), hash, 0));
    bench.record();

    const auto can = [&](NodeId id, const std::string& name) { return canChangeType(graph, id, types[typeNamed(name)].make()); };
    CHECK(can(encrypt, "ChaCha20 Encrypt") && can(encrypt, "HMAC") && !can(encrypt, "AES Encrypt"));
    CHECK(!can(encrypt, "Text") && !can(encrypt, "Compare") && !can(encrypt, "Note"));  // thiếu input, output là bool
    CHECK(graph.nodes().size() == 4 && graph.links().size() == 3);

    // Node mới đúng chỗ cũ, giữ tên, dây vào đúng port cùng tên.
    const TypeChange change = changeType(graph, bench.placed, encrypt, typeNamed("ChaCha20 Encrypt"), types);
    const NodeId sealed = change.id;
    CHECK(change.lost == 0 && graph.find(encrypt) == nullptr && graph.find(sealed)->name() == "Seal");
    CHECK(bench.placed.size() == 4 && bench.placed[2].id == sealed && bench.placed[2].x == 300);
    CHECK(graph.linkTo(sealed, in(sealed, "plaintext"))->from == data && graph.linkTo(sealed, in(sealed, "key"))->from == key);
    CHECK(graph.linkTo(hash, 0)->from == sealed && graph.linkTo(hash, 0)->fromPort == out(sealed, "ciphertext"));
    bench.record();
    bench.undo();
    CHECK(graph.find(encrypt) != nullptr && graph.find(sealed) == nullptr && graph.links().size() == 3);
    bench.redo();
    CHECK(graph.find(sealed) != nullptr && graph.links().size() == 3);

    // Giá trị gõ tay đi theo, kể cả khi port khác tên; lựa chọn cùng tên cũng vậy.
    const NodeId hex = changeType(graph, bench.placed, data, typeNamed("Hex"), types).id;
    evaluate(graph);
    CHECK(graph.find(hex)->outputValue(0) == toBytes("secret text") && graph.linkTo(sealed, in(sealed, "plaintext"))->from == hex);
    const NodeId encode = bench.add("Encode");
    choose(*graph.find(encode), "Hex");
    const std::string format = graph.find(encode)->choices()[0].value();
    const NodeId decode = changeType(graph, bench.placed, encode, typeNamed("Decode"), types).id;
    CHECK(graph.find(decode)->choices()[0].value() == format);

    // Không đủ chỗ thì dây bị bỏ và được đếm.
    CHECK(changeType(graph, bench.placed, sealed, typeNamed("Text"), types).lost == 1);
}

void testCopyAutoWrite()
{
    const fs::path out = tempDir() / "copy.bin";
    Bench bench;
    const NodeId data = bench.add("Hex");
    const NodeId writer = bench.add("Write File");
    bench.graph.find(data)->setLocal(0, toBytes("one"));
    bench.graph.find(writer)->setLocal(1, toBytes(out.string()));
    bench.graph.find(writer)->setToggle(0, true);
    Project copy;
    copyNodes(bench.graph, bench.placed, {data, writer}, true, copy.graph, copy.nodes, 0, 0.0f, builtinNodes());
    CHECK(bench.graph.connect(data, 0, writer, 0));
    evaluate(bench.graph);
    CHECK(fs::remove(out));
    copyNodes(bench.graph, bench.placed, {data, writer}, true, copy.graph, copy.nodes, 0, 0.0f, builtinNodes());
    evaluate(copy.graph);
    CHECK(copy.graph.links().size() == 1 && !fs::exists(out));
}

void testGroupFiles()
{
    const auto fails = [](const std::string& nodes) {
        try {
            importProject(R"({"format": "xorbench", "version": 1, "pan": {"x": 0, "y": 0}, "links": [], "nodes": [)" + nodes + "]}",
                          builtinNodes());
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    const auto node = [](int id, const char* type, int group) {
        return R"({"id": )" + std::to_string(id) + R"(, "type": ")" + type + R"(", "group": )" + std::to_string(group)
               + R"(, "x": 0, "y": 0, "inputs": {}, "toggles": {}})";
    };
    const std::string ends = node(2, "Group Inputs", 1) + "," + node(3, "Group Outputs", 1);
    CHECK(!fails(node(1, "Group", 0) + "," + ends));
    CHECK(fails(node(1, "Group", 0)));                                                // thiếu hai đầu
    CHECK(fails(node(1, "Group", 0) + "," + ends + "," + node(4, "Group Inputs", 1)));  // thừa
    CHECK(fails(node(1, "Hash", 0) + "," + node(2, "Hash", 1)));
    CHECK(fails(node(1, "Hash", 9)));
    CHECK(fails(node(1, "Group Inputs", 0)));
    CHECK(fails(node(1, "Group", 1) + "," + ends));  // nằm trong chính nó
}

// Ghép IV, ciphertext và tag thành một khối rồi tách ra để giải mã.
void testPackAes()
{
    Graph graph;
    const NodeId encrypt = add<AesEncryptNode>(graph);
    const NodeId decrypt = add<AesDecryptNode>(graph);
    const NodeId packed = add<ConcatNode>(graph);
    const Bytes key(32, 7);
    const Bytes iv(12, 9);
    graph.find(encrypt)->setLocal(0, toBytes("hello"));
    graph.find(encrypt)->setLocal(1, key);
    graph.find(encrypt)->setLocal(2, iv);
    graph.find(decrypt)->setLocal(1, key);
    graph.find(packed)->setChoice(0, 1);
    graph.find(packed)->setLocal(0, iv);
    CHECK(graph.connect(encrypt, 0, packed, 1));
    CHECK(graph.connect(encrypt, 1, packed, 2));
    const NodeId parts = add<SliceNode>(graph);
    graph.find(parts)->setChoice(0, 2);
    CHECK(graph.connect(packed, 0, parts, 0));
    const auto cut = [&](int output, Number64 start, Number64 length, int input) {
        graph.find(parts)->setNumber(output * 2, start);
        graph.find(parts)->setNumber(output * 2 + 1, length);
        CHECK(graph.connect(parts, output, decrypt, input));
    };
    cut(0, 12, 5, 0);
    cut(1, 0, 12, 2);
    cut(2, -16, {}, 4);
    evaluate(graph);
    CHECK(graph.find(packed)->outputValue(0).size() == 12 + 5 + 16);
    CHECK(graph.find(decrypt)->error().empty() && graph.find(decrypt)->outputValue(0) == toBytes("hello"));
}

// Start, length và tên output: undo, lưu file, và file của bản cũ.
void testNumbersKept()
{
    Bench bench;
    const NodeId id = bench.add("Slice");
    const auto node = [&]() -> Node& { return *bench.graph.find(id); };
    bench.record();
    node().setNumber(0, -4);
    node().setChoice(0, 1);
    node().setNumber(3, 7);
    node().setOutputLabel(1, "chữ ký");
    bench.record();
    bench.undo();
    CHECK(!node().numbers()[0].value && !node().numbers()[3].value && !node().outputs()[1].visible
          && node().outputs()[1].label.empty());
    bench.redo();
    CHECK(node().numbers()[0].value == -4 && node().numbers()[3].value == 7 && node().outputs()[1].visible
          && node().outputs()[1].label == "chữ ký");
    const NodeId target = bench.add("Hex");
    CHECK(bench.graph.connect(id, 1, target, 0));

    Project project;
    project.graph = std::move(bench.graph);
    project.nodes = bench.placed;
    const std::string saved = exportProject(project, builtinNodes());
    const Project loaded = importProject(saved, builtinNodes());
    const Node& copy = *loaded.graph.nodes().at(loaded.nodes[0].id);
    CHECK(copy.numbers()[0].value == -4 && !copy.numbers()[1].value && !copy.numbers()[2].value
          && copy.numbers()[3].value == 7 && copy.outputs()[1].visible && copy.outputs()[1].label == "chữ ký"
          && copy.outputs()[0].label.empty() && loaded.graph.links().size() == 1);

    // Bản cũ: start và length là input text, có thể đang nối dây.
    Project old = importProject(R"({"format": "xorbench", "version": 1, "pan": {"x": 0, "y": 0}, "nodes": [
        {"id": 1, "type": "Hex", "x": 0, "y": 0, "inputs": {"data": "0001020304"}, "toggles": {}},
        {"id": 2, "type": "Slice", "x": 0, "y": 0, "toggles": {}, "choices": {"Slice as": "Bytes"},
         "inputs": {"data": "", "start": " -3", "length": "abc"}},
        {"id": 3, "type": "Hex", "x": 0, "y": 0, "inputs": {"data": ""}, "toggles": {}}],
        "links": [{"from": 1, "output": "data", "to": 2, "input": "data"},
                  {"from": 1, "output": "data", "to": 2, "input": "length"},
                  {"from": 2, "output": "result", "to": 3, "input": "data"}]})", builtinNodes());
    evaluate(old.graph);
    CHECK(old.graph.links().size() == 2 && (old.graph.nodes().at(old.nodes[2].id)->outputValue(0) == Bytes{2, 3, 4}));
}

// Tên người dùng đặt cho input của Concat.
void testInputLabels()
{
    Bench bench;
    const NodeId id = bench.add("Concat");
    const NodeId source = bench.add("Hex");
    CHECK(bench.graph.connect(source, 0, id, 1));
    bench.record();
    bench.graph.find(id)->setInputLabel(1, "tag");
    bench.record();
    CHECK(bench.graph.find(id)->inputs()[1].shownName() == "tag");
    bench.undo();
    CHECK(bench.graph.find(id)->inputs()[1].shownName() == "b");
    bench.redo();
    CHECK(bench.graph.find(id)->inputs()[1].shownName() == "tag");

    Project project;
    project.graph = std::move(bench.graph);
    project.nodes = bench.placed;
    const Project loaded = importProject(exportProject(project, builtinNodes()), builtinNodes());
    const Node& copy = *loaded.graph.nodes().at(loaded.nodes[0].id);
    CHECK(copy.inputs()[1].label == "tag" && copy.inputs()[0].label.empty());
    CHECK(loaded.graph.linkTo(loaded.nodes[0].id, 1) != nullptr);
}

std::string exportNodes(const Bench& bench)
{
    std::string text;
    for (const auto& [id, node] : bench.graph.nodes()) {
        const auto p = std::find_if(bench.placed.begin(), bench.placed.end(), [id = id](const ProjectNode& n) { return n.id == id; });
        text += std::to_string(id) + " " + node->title() + " " + node->name() + " " + std::to_string(p->x) + " " + std::to_string(p->group);
        for (const InputPort& input : node->inputs())
            text += " " + toString(input.local);
        for (const Choice& choice : node->choices())
            text += " " + std::to_string(choice.selected);
        text += "\n";
    }
    std::set<Link> links(bench.graph.links().begin(), bench.graph.links().end());
    for (const Link& l : links)
        text += std::to_string(l.from) + "." + std::to_string(l.fromPort) + ">" + std::to_string(l.to) + "." + std::to_string(l.toPort) + "\n";
    return text;
}

void testHistoryList()
{
    Bench bench;
    const auto& types = builtinNodes();
    const auto last = [&] {
        bench.record();
        return bench.history.describe(bench.history.current(), types);
    };
    CHECK(last() == "Start");
    const NodeId text = bench.add("Text");
    CHECK(last() == "Add Text");
    const NodeId aes = bench.add("AES Encrypt");
    const NodeId note = bench.add("Note");
    CHECK(last() == "Add 2 nodes");
    CHECK(bench.graph.connect(text, 0, aes, 0));
    CHECK(last() == "Connect Text to AES Encrypt");
    bench.graph.disconnect(aes, 0);
    CHECK(last() == "Disconnect AES Encrypt from Text" || last() == "Disconnect Text from AES Encrypt");
    const Choice& mode = bench.graph.find(aes)->choices()[0];
    bench.graph.find(aes)->setChoice(0, 1);
    CHECK(last() == "AES Encrypt: " + mode.label + " " + mode.options[1]);
    bench.graph.find(text)->setLocal(0, toBytes("abc"));
    CHECK(last().starts_with("Edit ") && last().ends_with(" of Text"));
    bench.graph.find(text)->setName("Message");
    CHECK(last() == "Rename Text to Message");
    bench.graph.find(note)->setName("hello");
    CHECK(last() == "Edit a note");
    bench.placed[0].x = 70;
    CHECK(last() == "Move Message");
    bench.placed[0].x = 90;
    bench.placed[1].x = 90;
    CHECK(last() == "Move 2 nodes");
    const NodeId group = makeGroup(bench.graph, bench.placed, {text, aes}, types).id;
    CHECK(group != 0 && last() == "Group nodes");
    bench.graph.find(group)->setName("Box");
    CHECK(last() == "Rename Group to Box");
    const std::size_t grouped = bench.history.current();
    ungroup(bench.graph, bench.placed, group);
    CHECK(last() == "Ungroup Box");
    bench.remove(note);
    CHECK(last() == "Delete Note");
    const std::size_t end = bench.history.current();
    CHECK(end + 1 == bench.history.size());

    // Tới bước bất kỳ thì giống hệt hoàn tác từng bước, và các bước sau vẫn còn.
    const auto state = [&] { return exportNodes(bench); };
    std::vector<std::string> states(bench.history.size());
    for (std::size_t i = end;; --i) {
        states[i] = state();
        if (i == 0)
            break;
        bench.undo();
    }
    for (const std::size_t i : {end, std::size_t{0}, grouped, std::size_t{3}, end, std::size_t{1}, grouped}) {
        bench.history.goTo(i, bench.graph, bench.placed, types);
        evaluate(bench.graph);
        CHECK(bench.history.current() == i && bench.history.size() == end + 1 && state() == states[i]);
        bench.record();  // về một bước không phải là thay đổi mới
        CHECK(bench.history.current() == i && bench.history.size() == end + 1);
    }
    bench.history.goTo(end + 5, bench.graph, bench.placed, types);
    CHECK(bench.history.current() == grouped);
    bench.add("Hex");
    CHECK(last() == "Add Hex" && bench.history.size() == grouped + 2);
}

void testHistory()
{
    Bench bench;
    bench.record();
    CHECK(!bench.history.canUndo() && !bench.history.canRedo());

    const NodeId hexId = bench.add("Hex", 10);
    bench.record();
    const NodeId aes = bench.add("AES Encrypt");
    bench.record();
    bench.graph.find(hexId)->setLocal(0, {1, 2});
    bench.record();
    CHECK(bench.graph.connect(hexId, 0, aes, 3));  // aad
    bench.record();
    bench.graph.find(aes)->setChoice(0, 3);  // CBC: ẩn aad, dây tự ngắt trong cùng một bước
    bench.record();
    CHECK(bench.graph.links().empty());
    bench.placed[0].x = 50;
    bench.record();

    // Chọn node đổi thứ tự vẽ và làm vị trí lệch rất ít: không phải là thay đổi.
    std::swap(bench.placed[0], bench.placed[1]);
    bench.placed[1].x += 0.0001f;
    bench.record();
    bench.undo();
    CHECK(bench.placed[1].id == hexId && bench.placed[1].x == 10);
    bench.undo();
    CHECK(bench.graph.links().size() == 1 && bench.graph.find(aes)->choices()[0].selected == 0);
    bench.undo();
    CHECK(bench.graph.links().empty());
    bench.undo();
    CHECK(bench.graph.find(hexId)->inputs()[0].local.empty());
    bench.undo();
    CHECK(bench.graph.find(aes) == nullptr && bench.placed.size() == 1);
    bench.undo();
    CHECK(bench.graph.nodes().empty() && !bench.history.canUndo());
    bench.undo();  // hết bước: không làm gì

    for (int i = 0; i < 6; ++i) {
        CHECK(bench.history.canRedo());
        bench.redo();
        bench.record();  // ghi lại sau redo không tạo bước mới
    }
    CHECK(!bench.history.canRedo());
    CHECK(bench.graph.find(aes)->choices()[0].selected == 3 && bench.graph.links().empty());
    CHECK((bench.graph.find(hexId)->inputs()[0].local == Bytes{1, 2}));

    // Sửa sau khi undo thì bỏ nhánh redo; node mới không dùng lại id.
    bench.undo();
    const NodeId next = bench.add("Text");
    CHECK(next > aes);
    bench.record();
    CHECK(!bench.history.canRedo());
}

void testHistoryDelete()
{
    Bench bench;
    const NodeId random = bench.add("Random", 5);
    const NodeId hash = bench.add("Hash", 7);
    const NodeId view = bench.add("Hex");
    CHECK(bench.graph.connect(random, 0, hash, 0));
    CHECK(bench.graph.connect(hash, 0, view, 0));
    bench.graph.find(random)->runAction();
    bench.record();
    const Bytes made = bench.graph.find(random)->outputValue(0);
    const Bytes digest = bench.graph.find(view)->outputValue(0);
    CHECK(!made.empty() && digest.size() == 32);

    bench.remove(random);
    bench.remove(hash);
    bench.record();
    CHECK(bench.graph.find(view)->outputValue(0).empty());
    bench.undo();
    CHECK(bench.graph.nodes().size() == 3 && bench.graph.links().size() == 2);
    CHECK(bench.graph.find(random)->outputValue(0) == made && bench.graph.find(view)->outputValue(0) == digest);

    bench.graph.find(random)->runAction();  // tạo lại giá trị cũng undo được
    bench.record();
    bench.undo();
    CHECK(bench.graph.find(random)->outputValue(0) == made);

    // Import thay cả graph: id trùng nhưng loại node khác.
    Project other;
    other.graph.add(builtinNodes()[typeNamed("Text")].make());
    bench.graph = std::move(other.graph);
    bench.placed = {{1, typeNamed("Text"), 0, 0}};
    bench.record();
    bench.undo();
    CHECK(bench.graph.nodes().size() == 3 && bench.graph.find(1)->title() == "Random");
    CHECK(bench.graph.find(view)->outputValue(0) == digest);
    bench.redo();
    CHECK(bench.graph.nodes().size() == 1 && bench.graph.find(1)->title() == "Text");
}

void testHistorySaved()
{
    Bench bench;
    const auto saved = [&] {
        evaluate(bench.graph);
        return bench.history.isSaved(bench.graph, bench.placed);
    };
    CHECK(saved());  // canvas trống, chưa làm gì
    const NodeId hexId = bench.add("Hex", 10);
    const NodeId hash = bench.add("Hash");
    CHECK(!saved());
    bench.history.markSaved(bench.graph, bench.placed);
    CHECK(saved());

    // Mỗi loại thay đổi đều tính, và undo thì trở lại đã lưu.
    const auto changes = [&](const auto& change) {
        change();
        CHECK(!saved());  // kể cả khi chưa ghi thành bước
        bench.record();
        CHECK(!saved());
        bench.undo();
        CHECK(saved());
    };
    changes([&] { bench.graph.find(hexId)->setLocal(0, {1}); });
    changes([&] { bench.graph.find(hash)->setChoice(0, 2); });
    changes([&] { bench.graph.connect(hexId, 0, hash, 0); });
    changes([&] { bench.placed[0].x = 99; });
    changes([&] { bench.remove(hash); });
    changes([&] { bench.add("Text"); });

    // Sửa tay về giá trị cũ cũng là đã lưu; thứ tự vẽ không tính.
    bench.graph.find(hexId)->setLocal(0, {1});
    bench.record();
    bench.graph.find(hexId)->setLocal(0, {});
    bench.record();
    std::swap(bench.placed[0], bench.placed[1]);
    CHECK(saved());

    // Lưu ở giữa: undo qua điểm đó thì lại thành chưa lưu.
    bench.graph.find(hexId)->setLocal(0, {2});
    bench.history.markSaved(bench.graph, bench.placed);
    bench.undo();
    CHECK(!saved());
    bench.redo();
    CHECK(saved());

    // Mở project: đã lưu, và không undo được về trước đó.
    bench.graph.find(hexId)->setLocal(0, {3});
    bench.history.reset(bench.graph, bench.placed);
    CHECK(saved() && !bench.history.canUndo() && !bench.history.canRedo());
    changes([&] { bench.graph.find(hexId)->setLocal(0, {4}); });
    CHECK((bench.graph.find(hexId)->inputs()[0].local == Bytes{3}) && !bench.history.canUndo());
}

void testReplaceFile()
{
    const fs::path dir = tempDir() / "projects";
    fs::create_directories(dir);
    const fs::path path = dir / "a.json";
    const auto files = [&] { return std::distance(fs::directory_iterator(dir), fs::directory_iterator()); };
    CHECK(replaceFile(path, "one") && readFile(path) == "one");
    fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read);
    CHECK(replaceFile(path, "two") && readFile(path) == "two");
    CHECK(fs::status(path).permissions() == (fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read));

    const fs::path link = dir / "link.json";
    fs::create_symlink(path, link);
    CHECK(replaceFile(link, "three") && readFile(path) == "three" && fs::is_symlink(link));
    CHECK(files() == 2);  // không để lại file tạm

    // Không ghi được thì báo lỗi, file cũ còn nguyên.
    CHECK(!replaceFile(dir / "missing" / "b.json", "x"));
    CHECK(!replaceFile(dir, "x"));
    const fs::path blocked = dir / "a.json.xorbench-tmp";
    fs::create_directories(blocked / "in");
    CHECK(!replaceFile(path, "four") && readFile(path) == "three");
}

void testHistoryLimit()
{
    Bench bench;
    const NodeId id = bench.add("Hex");
    for (int i = 0; i < 150; ++i) {
        bench.graph.find(id)->setLocal(0, {static_cast<std::uint8_t>(i)});
        bench.record();
    }
    int steps = 0;
    for (; bench.history.canUndo(); ++steps)
        bench.undo();
    CHECK(steps == 100);
    CHECK((bench.graph.find(id)->inputs()[0].local == Bytes{49}));
}

void testHistoryAutoWrite()
{
    const fs::path out = tempDir() / "undo.bin";
    Bench bench;
    const NodeId data = bench.add("Hex");
    const NodeId writer = bench.add("Write File");
    bench.graph.find(writer)->setLocal(1, toBytes(out.string()));
    bench.graph.find(data)->setLocal(0, toBytes("one"));
    CHECK(bench.graph.connect(data, 0, writer, 0));
    bench.record();
    bench.graph.find(writer)->setToggle(0, true);
    bench.record();

    // Khôi phục công tắc hoặc node Write File không ghi file.
    bench.undo();
    bench.redo();
    CHECK(bench.graph.find(writer)->toggles()[0].on && !fs::exists(out));
    bench.remove(writer);
    bench.record();
    bench.undo();
    bench.record();
    CHECK(bench.graph.find(writer)->toggles()[0].on && !fs::exists(out));
    CHECK(bench.history.canRedo());

    // Dữ liệu đổi vì undo thì Auto write vẫn ghi.
    bench.graph.find(data)->setLocal(0, toBytes("two"));
    bench.record();
    CHECK(readFile(out) == "two");
    bench.undo();
    CHECK(readFile(out) == "one");
}

void testBackgroundJob()
{
    // Xóa node đang tạo khóa thì dừng ngay, không chờ tạo xong.
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 5; ++i) {
        Graph graph;
        const NodeId id = add<RsaKeygenNode>(graph);
        graph.find(id)->setChoice(0, 2);
        evaluate(graph);
        graph.find(id)->runAction();
        CHECK(graph.find(id)->busy());
        std::this_thread::sleep_for(std::chrono::milliseconds(10));  // để nó thực sự bắt đầu
        graph.remove(id);
    }
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    std::printf("cancel 5 jobs: %.3f s\n", took.count());
    CHECK(took.count() < 2.0);
}

void testRandom()
{
    Graph graph;
    Node& node = *graph.find(add<RandomNode>(graph));
    evaluate(graph);
    CHECK(node.outputValue(0).empty());  // chưa bấm nút

    choose(node, "32 bytes");
    node.runAction();
    evaluate(graph);
    const Bytes first = node.outputValue(0);
    CHECK(first.size() == 32);
    CHECK(node.status().empty());

    choose(node, "16 bytes");  // đổi độ dài: giữ giá trị cũ tới khi bấm nút
    evaluate(graph);
    CHECK(node.outputValue(0) == first);
    CHECK(!node.status().empty());
    node.runAction();
    evaluate(graph);
    CHECK(node.outputValue(0).size() == 16);
}

void testProjectChoices()
{
    const auto& types = builtinNodes();
    Project project;
    const NodeId random = project.graph.add(types[typeNamed("Random")].make());
    const NodeId hash = project.graph.add(types[typeNamed("Hash")].make());
    project.nodes = {{random, typeNamed("Random"), 0, 0}, {hash, typeNamed("Hash"), 0, 0}};
    choose(*project.graph.find(random), "24 bytes");
    project.graph.find(random)->runAction();
    choose(*project.graph.find(hash), "SHA3-512");
    CHECK(project.graph.connect(random, 0, hash, 0));
    evaluate(project.graph);

    std::string saved = exportProject(project, types);
    Project loaded = importProject(saved, types);
    evaluate(loaded.graph);
    CHECK(loaded.graph.find(loaded.nodes[0].id)->outputValue(0).size() == 24);
    CHECK(loaded.graph.find(loaded.nodes[1].id)->choices()[0].value() == "SHA3-512");
    CHECK(loaded.graph.find(loaded.nodes[1].id)->outputValue(0) == project.graph.find(hash)->outputValue(0));

    saved.replace(saved.find("SHA3-512"), 8, "SHA3-999");
    bool rejected = false;
    try {
        importProject(saved, types);
    } catch (const std::exception&) {
        rejected = true;
    }
    CHECK(rejected);

    // File của bản cũ không có choices và stored.
    const Project old = importProject(
        R"({"format":"xorbench","version":1,"pan":{"x":0,"y":0},"links":[],
            "nodes":[{"id":1,"type":"Hex","x":0,"y":0,"inputs":{"data":"ff"},"toggles":{}}]})",
        types);
    CHECK(old.nodes.size() == 1);
}

void testSettings()
{
    const fs::path path = tempDir() / "config" / "settings.json";
    CHECK(loadSettings(path).flow == FlowMode::OnChange);  // chưa có file
    CHECK(saveSettings(path, {FlowMode::Always, false}));
    CHECK(loadSettings(path).flow == FlowMode::Always);
    CHECK(!loadSettings(path).showFps && loadSettings(path).wire == WireStyle::Curved);
    for (const WireStyle style : {WireStyle::Straight, WireStyle::Angled, WireStyle::Stepped}) {
        CHECK(saveSettings(path, {FlowMode::Off, true, style}));
        CHECK(loadSettings(path).wire == style && loadSettings(path).flow == FlowMode::Off);
    }
    CHECK(saveSettings(path, {FlowMode::Off, true, WireStyle::Curved, ThemeId::Light}));
    CHECK(loadSettings(path).theme == ThemeId::Light);
    writeFile(path, "{\"flow\": 2, \"showFps\": false, \"theme\": 99}");
    CHECK(loadSettings(path).flow == FlowMode::Always && loadSettings(path).theme == ThemeId::Dark);
    writeFile(path, "{\"flow\": 2, \"showFps\": false}");  // file của bản cũ
    CHECK(loadSettings(path).theme == ThemeId::Dark);
    CHECK(loadSettings(path).flow == FlowMode::Always && loadSettings(path).wire == WireStyle::Curved);
    writeFile(path, "{\"flow\": 2, \"showFps\": false, \"wire\": 7}");
    CHECK(loadSettings(path).flow == FlowMode::Always && loadSettings(path).wire == WireStyle::Curved);
    writeFile(path, "{\"flow\": 9, \"showFps\": true}");
    CHECK(loadSettings(path).flow == FlowMode::OnChange);
    Settings recent;
    for (int i = 0; i < 10; ++i)
        addRecent(recent, "/p/" + std::to_string(i) + ".json");
    addRecent(recent, "/p/5.json");
    addRecent(recent, "/p/\xff.json");  // không phải UTF-8: không lưu được vào JSON
    CHECK(recent.recent.size() == 8 && recent.recent[0] == "/p/5.json" && recent.recent[1] == "/p/9.json");
    CHECK(saveSettings(path, recent) && loadSettings(path).recent == recent.recent);
    CHECK(loadSettings(path).insertOnWire);
    recent.insertOnWire = false;
    CHECK(saveSettings(path, recent) && !loadSettings(path).insertOnWire && loadSettings(path).snapNodes);
    recent.snapNodes = false;
    CHECK(saveSettings(path, recent) && !loadSettings(path).snapNodes && loadSettings(path).size == 100);
    CHECK(loadSettings(path).showMinimap && !loadSettings(path).wireValues);
    recent.wireValues = true;
    CHECK(saveSettings(path, recent) && loadSettings(path).wireValues);
    recent.showMinimap = false;
    CHECK(saveSettings(path, recent) && !loadSettings(path).showMinimap && loadSettings(path).showFps);
    CHECK(loadSettings(path).libraryWidth == Settings{}.libraryWidth && loadSettings(path).propertiesWidth == Settings{}.propertiesWidth);
    recent.libraryWidth = 300;
    recent.propertiesWidth = 1000000;
    CHECK(saveSettings(path, recent) && loadSettings(path).libraryWidth == 300 && loadSettings(path).propertiesWidth == maxPropertiesWidth);
    recent.size = 150;
    CHECK(saveSettings(path, recent) && loadSettings(path).size == 150);
    recent.size = 100000;
    CHECK(saveSettings(path, recent) && loadSettings(path).size == 200);
    CHECK(loadSettings(path).windowWidth == 1280 && !loadSettings(path).maximized && !loadSettings(path).libraryCollapsed);
    recent.windowWidth = 1900;
    recent.windowHeight = 5;
    recent.maximized = recent.libraryCollapsed = true;
    CHECK(saveSettings(path, recent) && loadSettings(path).windowWidth == 1900 && loadSettings(path).windowHeight == 300);
    CHECK(loadSettings(path).maximized && loadSettings(path).libraryCollapsed);
    writeFile(path, "{\"flow\": 2, \"showFps\": false}");  // file của bản cũ
    CHECK(loadSettings(path).insertOnWire);
    writeFile(path, "broken");
    CHECK(loadSettings(path).showFps);

    // Không ghi được thì cài đặt cũ còn nguyên.
    CHECK(saveSettings(path, recent));
    const Settings before = loadSettings(path);
    fs::path blocked = path;
    blocked += ".xorbench-tmp";
    fs::create_directories(blocked / "in");
    CHECK(!saveSettings(path, {}) && loadSettings(path).libraryWidth == before.libraryWidth && before.libraryWidth == 300);
    fs::remove_all(blocked);
}

void testWireBounds()
{
    std::mt19937 random(3);
    const auto pick = [&](float most) { return static_cast<float>(random() % 1000) / 1000.0f * most; };
    for (int i = 0; i < 4000; ++i) {
        const float fromY = pick(600);
        const float toY = pick(600);
        const WireEnds ends{{pick(900), fromY},     {pick(900), toY}, fromY - pick(80), fromY + pick(200), toY - pick(80),
                            toY + pick(200), static_cast<float>(random() % 12) * 0.5f};
        const float scale = 0.2f + pick(2);
        const auto [min, max] = wireBounds(ends, scale);
        for (const WireStyle style : {WireStyle::Curved, WireStyle::Straight, WireStyle::Angled, WireStyle::Stepped})
            for (const WirePoint p : wirePath(style, ends, scale))
                CHECK(p.x >= min.x - 0.01f && p.x <= max.x + 0.01f && p.y >= min.y - 0.01f && p.y <= max.y + 0.01f);
    }
}

void testWirePath()
{
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    // Node rộng 200, cao 100; port cách mép trên 40. Node gửi ở (0, 0), node nhận ở (x, y).
    const auto between = [](float x, float y, float lane = 0) {
        return WireEnds{{200, 40}, {x, y + 40}, 0, 100, y, y + 100, lane};
    };
    const WirePoint targets[] = {{400, 0}, {400, 300}, {400, -300}, {215, 200}, {200, 300}, {-300, 300}, {-300, -300}, {-300, 0}, {0, 0}};
    for (const WireStyle style : {WireStyle::Curved, WireStyle::Straight, WireStyle::Angled, WireStyle::Stepped}) {
        for (const WirePoint target : targets) {
            for (const float lane : {0.0f, 1.5f, 40.0f}) {
                const WireEnds ends = between(target.x, target.y, lane);
                const auto path = wirePath(style, ends, 1.0f);
                CHECK(near(path.front().x, ends.from.x) && near(path.front().y, ends.from.y));
                CHECK(near(path.back().x, ends.to.x) && near(path.back().y, ends.to.y));
                for (const WirePoint p : path)
                    CHECK(std::isfinite(p.x) && std::isfinite(p.y));
                const WirePoint start = wirePointAt(path, 0);
                const WirePoint end = wirePointAt(path, 1);
                CHECK(near(start.x, ends.from.x) && near(end.x, ends.to.x) && near(end.y, ends.to.y));
                if (style != WireStyle::Angled && style != WireStyle::Stepped)
                    continue;
                // Rời port output và vào port input theo chiều ngang, từ trái sang phải.
                CHECK(path[1].x > path[0].x && near(path[1].y, path[0].y));
                const WirePoint last = path[path.size() - 2];
                CHECK(last.x < path.back().x && near(last.y, path.back().y));
            }
        }
    }

    // Đi ngược: đoạn ngang nằm trong khoảng trống giữa hai node, hoặc bên dưới cả hai.
    const auto middle = [&](float y) { return wirePointAt(wirePath(WireStyle::Stepped, between(-300, y), 1.0f), 0.5f).y; };
    CHECK(middle(300) > 100 && middle(300) < 300);
    CHECK(middle(-300) > -200 && middle(-300) < 0);
    CHECK(middle(0) > 100 && middle(50) > 150);

    // Dây khác làn rẽ ở chỗ khác nhau.
    const auto turn = [&](float y, float lane) { return wirePointAt(wirePath(WireStyle::Stepped, between(400, y, lane), 1.0f), 0.5f).x; };
    CHECK(near(turn(300, 0), 300) && turn(300, 1) < turn(300, 0) && turn(-300, 1) > turn(-300, 0));

    // Chấm chạy đều: nửa thời gian là nửa chiều dài. Dây dài bằng 0 cũng không lỗi.
    const std::vector<WirePoint> bent = {{0, 0}, {30, 0}, {30, 10}};
    CHECK(near(wireLength(bent), 40) && near(wirePointAt(bent, 0.5f).x, 20) && near(wirePointAt(bent, 0.875f).y, 5));
    const WireEnds none{{5, 5}, {5, 5}, 5, 5, 5, 5};
    CHECK(near(wirePointAt(wirePath(WireStyle::Straight, none, 1.0f), 0.5f).x, 5));
}

void testBypass()
{
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const NodeId text = bench.add("Text");
    const NodeId aes = bench.add("AES Encrypt");
    const NodeId view = bench.add("Hex");
    const NodeId tag = bench.add("Hex");
    graph.find(text)->setLocal(0, toBytes("hello"));
    int gcm = 0;
    while (graph.find(aes)->choices()[0].options[gcm] != "GCM")
        ++gcm;
    graph.find(aes)->setChoice(0, gcm);
    CHECK(graph.connect(text, 0, aes, 0) && graph.connect(aes, 0, view, 0) && graph.connect(aes, 1, tag, 0));
    History history;
    history.reset(graph, bench.placed);
    evaluate(graph);
    CHECK(!graph.find(aes)->error().empty() && graph.find(view)->waiting());  // chưa có khóa

    CHECK(graph.find(aes)->bypassInput() == 0);
    graph.find(aes)->setBypassed(true);
    evaluate(graph);
    CHECK(graph.find(aes)->error().empty() && graph.find(aes)->status() == "Bypassed");
    CHECK(graph.find(view)->outputValue(0) == toBytes("hello") && graph.find(tag)->inactive());
    graph.find(text)->setLocal(0, toBytes("changed"));
    evaluate(graph);
    CHECK(graph.find(view)->outputValue(0) == toBytes("changed"));

    Project project;
    project.graph = std::move(graph);
    project.nodes = bench.placed;
    const Project saved = importProject(exportProject(project, types), types);
    int bypassed = 0;
    for (const auto& [id, node] : saved.graph.nodes())
        bypassed += node->bypassed();
    CHECK(bypassed == 1);

    // Hoàn tác không làm node tính lại khi trạng thái này không đổi: RSA có kết quả ngẫu nhiên.
    Bench other;
    const NodeId hash = other.add("Hash");
    const NodeId file = other.add("Read File");
    const NodeId compare = other.add("Compare");
    const NodeId random = other.add("Random");
    Node& node = *other.graph.find(hash);
    node.setLocal(0, toBytes("abc"));
    evaluate(other.graph);
    History steps;
    steps.reset(other.graph, other.placed);
    const std::uint64_t computed = node.computed();
    node.setBypassed(false);
    evaluate(other.graph);
    CHECK(node.computed() == computed);
    node.setBypassed(true);
    evaluate(other.graph);
    CHECK(node.outputValue(0) == toBytes("abc"));
    steps.record(other.graph, other.placed);
    CHECK(steps.canUndo() && steps.describe(1, types) == "Bypass Hash");
    steps.undo(other.graph, other.placed, types);
    evaluate(other.graph);
    CHECK(!node.bypassed() && node.outputValue(0).size() == 32);
    for (const NodeId id : {file, compare, random})
        CHECK(other.graph.find(id)->bypassInput() == -1);

    // Trong nhóm lặp: bản sao dùng để lặp cũng bỏ qua node đó.
    Bench loop;
    const NodeId seed = loop.add("Hex");
    const NodeId inner = loop.add("Hash");
    const NodeId result = loop.add("Hex");
    loop.graph.find(seed)->setLocal(0, toBytes("seed"));
    CHECK(loop.graph.connect(seed, 0, inner, 0) && loop.graph.connect(inner, 0, result, 0));
    const NodeId group = makeGroup(loop.graph, loop.placed, {inner}, types).id;
    const NodeId inId = endOf(loop.graph, loop.placed, group, GroupRole::Inputs);
    const NodeId previous = addInside(loop, group, "Previous Round");
    CHECK(loop.graph.connect(inId, 0, previous, 0) && loop.graph.connect(previous, 0, inner, 0) && loop.graph.connect(inner, 0, previous, 1));
    CHECK(loop.graph.find(previous)->bypassInput() == -1);
    Node& out = *loop.graph.find(endOf(loop.graph, loop.placed, group, GroupRole::Outputs));
    out.setChoice(0, 1);
    out.setNumber(0, 5);
    finishRepeats(loop.graph, loop.placed);
    CHECK(loop.graph.find(result)->outputValue(0).size() == 32);
    loop.graph.find(inner)->setBypassed(true);
    finishRepeats(loop.graph, loop.placed);
    CHECK(loop.graph.find(result)->outputValue(0) == toBytes("seed"));
}

void testRemoveAndReconnect()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId text = bench.add("Text");
    const NodeId decode = bench.add("Decode");
    const NodeId hash = bench.add("Hash");
    const NodeId view = bench.add("Hex");
    const NodeId other = bench.add("Hex");
    CHECK(graph.connect(text, 0, decode, 0) && graph.connect(decode, 0, hash, 0) && graph.connect(hash, 0, view, 0) && graph.connect(hash, 0, other, 0));
    removeAndReconnect(graph, bench.placed, {decode, hash});
    CHECK(graph.nodes().size() == 3 && bench.placed.size() == 3 && graph.links().size() == 2);
    CHECK(graph.linkTo(view, 0) != nullptr && graph.linkTo(view, 0)->from == text && graph.linkTo(other, 0)->from == text);

    // Compare không có input nào hợp với output: chỉ xóa. Nhóm thì xóa cả những gì bên trong.
    const NodeId compare = bench.add("Compare");
    const NodeId check = bench.add("Check");
    CHECK(graph.connect(text, 0, compare, 0));
    const NodeId group = makeGroup(graph, bench.placed, {view, check}, builtinNodes()).id;
    removeAndReconnect(graph, bench.placed, {compare, group});
    CHECK(graph.nodes().size() == 2 && graph.links().size() == 1);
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

void testRevision()
{
    Graph graph;
    Node& node = *graph.find(add<HexNode>(graph));
    evaluate(graph);
    const unsigned before = node.revision();
    node.setLocal(0, {1});
    evaluate(graph);
    CHECK(node.revision() == before + 1);
    node.setLocal(0, {1});  // tính lại nhưng giá trị không đổi
    evaluate(graph);
    CHECK(node.revision() == before + 1);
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

int main()
{
    testXor();
    testReadFileErrors();
    testReadFileReload();
    testPropagation();
    testConnectRules();
    testUtf8();
    testBytesToText();
    testWriteFile();
    testPortHelp();
    testNodeSearch();
    testSamples();
    testLooksLikeProject();
    testProject();
    testProjectChoices();
    testLinkAcrossGroups();
    testWatchedSaved();
    testMarks();
    testPng();
    testBrokenTextSaved();
    testFarNodesSaved();
    testManyPaths();
    testHash();
    testHmac();
    testRandom();
    testAesVectors();
    testAesBehaviour();
    testHiddenPorts();
    testCurve25519();
    testEc();
    testEcdsaRaw();
    testRsa();
    testKeyVectors();
    testLabels();
    testCompare();
    testBool();
    testBranch();
    testSelect();
    testBranchWriteFile();
    testCheck();
    testGates();
    testSharedValues();
    testLongData();
    testFittingPort();
    testWireGap();
    testArrange();
    testPurpose();
    testNodeShape();
    testDetect();
    testRandomness();
    testStatistics();
    testBlockMap();
    testColumns();
    testTextRows();
    testDifferentBits();
    testInspect();
    testFindAndStrings();
    testGateTypes();
    testProjectBranch();
    testConcat();
    testSlice();
    testSliceOutputs();
    testNumbersKept();
    testInputLabels();
    testNumberBytes();
    testChaCha();
    testEncode();
    testPad();
    testLength();
    testKdf();
    testKdfChanges();
    testKdfAutoWrite();
    testUnpack();
    testUnpackWires();
    testPack();
    testPackWires();
    testGroup();
    testGroupTypes();
    testGroupRandom();
    testGroupFiles();
    testCopyAutoWrite();
    testChangeType();
    testTook();
    testLibrary();
    testDrafts();
    testAnalyze();
    testReport();
    testCribDrag();
    testXorCrack();
    testPatch();
    testFlipBits();
    testMath();
    testShift();
    testGroupActions();
    testRoundSeries();
    testLineUp();
    testRepeat();
    testRepeatText();
    testRepeatFeedsItself();
    testManyGates();
    testRepeatStop();
    testRepeatLines();
    testRepeatView();
    testRepeatParallel();
    testRepeatSkip();
    testRoundTable();
    testRepeatRounds();
    testRepeatBlocks();
    testNodeGroups();
    testNote();
    testPackAes();
    testHistory();
    testHistoryList();
    testHistoryDelete();
    testHistorySaved();
    testReplaceFile();
    testHistoryLimit();
    testDer();
    testHistoryAutoWrite();
    testBackgroundJob();
    testSettings();
    testWireBounds();
    testWirePath();
    testBypass();
    testRemoveAndReconnect();
    testFindNext();
    testFindData();
    testRevision();
    testHexEdit();
    fs::remove_all(tempDir());
    if (failures == 0)
        std::puts("all tests passed");
    return failures == 0 ? 0 : 1;
}
