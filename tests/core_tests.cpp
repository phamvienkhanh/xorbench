#include "common.h"

#include <numeric>
#include <set>

#include <openssl/sha.h>

#include "core/node_search.h"
#include "core/port_help.h"
#include "project/change_type.h"
#include "project/group.h"

namespace {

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
    CHECK(finds("sha-256", "Hash") && finds("SHA256", "HMAC") && !finds("sha256", "Text") && finds("base64", "Encode") && finds("entropy", "Byte Statistics"));
    CHECK(option("sha512", "Hash") == "SHA-512" && option("gcm", "AES Encrypt") == "GCM" && option("aes ctr", "AES Decrypt") == "CTR");
    CHECK(option("pbkdf2 sha512", "KDF") == "PBKDF2, SHA-512" && option("argon", "KDF") == "Argon2id" && option("hash", "Hash").empty());
    CHECK(!finds("aes sha512", "AES Encrypt") && !finds("q", "Hash") && finds("curve25519", "Ed25519 Sign") && finds("ecc", "ECDH"));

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
    CHECK(found == 50);  // số dòng trong bảng: tên gõ sai thì không khớp port nào
    CHECK(portHelp("iv", true) != nullptr && portHelp("iv", false) == nullptr && portHelp("data", true) == nullptr);
    CHECK(std::string(portHelp("tag", true)) != portHelp("tag", false));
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
    CHECK(fit(math, 0, true, "Hex") == -1 && fit(math, 0, true, "Find Pattern") == 1);
    CHECK(graph.nodes().size() == nodes + 2 && graph.links().empty());
    CHECK(graph.connect(text, 0, hash, 0) && add<TextNode>(graph) == math + 1);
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
    const NodeId key = bench.add("Random Bytes");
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
    const NodeId random = other.add("Random Bytes");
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
    const NodeId check = bench.add("Test Data");
    CHECK(graph.connect(text, 0, compare, 0));
    const NodeId group = makeGroup(graph, bench.placed, {view, check}, builtinNodes()).id;
    removeAndReconnect(graph, bench.placed, {compare, group});
    CHECK(graph.nodes().size() == 2 && graph.links().size() == 1);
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

}  // namespace

void coreTests()
{
    testPropagation();
    testConnectRules();
    testUtf8();
    testPortHelp();
    testNodeSearch();
    testLabels();
    testSharedValues();
    testLongData();
    testFittingPort();
    testNumbersKept();
    testInputLabels();
    testChangeType();
    testTook();
    testNodeGroups();
    testBackgroundJob();
    testBypass();
    testRemoveAndReconnect();
    testRevision();
}
