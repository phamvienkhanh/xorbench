#include "common.h"

#include "core/code_trust.h"
#include "core/function_examples.h"
#include "core/matrix.h"
#include "core/group_test.h"
#include "core/sbox.h"
#include "core/state.h"
#include "core/table_node.h"
#include "core/test_vectors.h"
#include "project/group.h"
#include "project/test_runner.h"

// Công cụ của nhánh thiết kế: bảng test của nhóm, S-box, hoán vị, kiểm tra giải mã, khuếch tán.

namespace {

// Nhóm chỉ có một node, các input nối từ Hex hoặc State ở ngoài.
struct XorGroup {
    Bench bench;
    NodeId state = bench.add("State"), key = bench.add("Hex"), gate = bench.add("XOR"), view = bench.add("Hex");
    NodeId group = 0;

    XorGroup()
    {
        bench.graph.find(key)->setLocal(0, Bytes(16, 0x11));
        CHECK(bench.graph.connect(state, 0, gate, 0) && bench.graph.connect(key, 0, gate, 1) && bench.graph.connect(gate, 0, view, 0));
        group = makeGroup(bench.graph, bench.placed, {gate}, builtinNodes()).id;
        finish();
    }
    Node& end(GroupRole role) { return *bench.graph.find(endOf(bench.graph, bench.placed, group, role)); }
    void finish() { finishRepeats(bench.graph, bench.placed); }
    void setTests(const std::vector<TestVector>& tests) { bench.graph.find(group)->setStored(saveTests(tests)); }
};

const TestRunner::Results* runTests(TestRunner& runner, Graph& graph, const std::vector<ProjectNode>& placed, NodeId group)
{
    do {
        evaluateGroups(graph, placed, builtinNodes());
        runner.update(graph, placed, builtinNodes());
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    } while (runner.busy());
    return runner.results(group);
}

void testVectorCells()
{
    const std::vector<TestVector> tests = {{"zero \"key\"", {{0, Bytes{1, 2}}, {3, {}}}, {{1, Bytes{0xFF}}}}, {}};
    CHECK(loadTests(saveTests(tests)) == tests && saveTests({}).empty() && loadTests({}).empty());

    std::string error;
    const TestPort bytes{0, "data", ValueType::Bytes};
    CHECK(readTestCell(bytes, true, " 0x01, 02 ff", error) == (Bytes{1, 2, 0xFF}) && error.empty());
    CHECK(!readTestCell(bytes, true, "", error) && error.empty());
    CHECK(!readTestCell(bytes, true, "123", error) && error.find("two digits") != std::string::npos);
    CHECK(readTestCell({0, "n", ValueType::Number}, true, " 007 ", error) == toBytes("7"));
    CHECK(!readTestCell({0, "n", ValueType::Number}, true, "7x", error) && !error.empty());
    CHECK(readTestCell({0, "b", ValueType::Bool}, true, "true", error) == yes && !readTestCell({0, "b", ValueType::Bool}, true, "yes", error));
    TestPort state{0, "s", ValueType::State};
    CHECK(!readTestCell(state, true, "00", error) && error.find("Connect a State") == 0);
    CHECK(readTestCell(state, false, "00", error) == Bytes{0});  // output thì không cần hình dạng
    state.shape = StateShape{false, 2, 1, 16};
    CHECK(!readTestCell(state, true, "00", error) && error.find("needs 4 bytes, got 1 byte") != std::string::npos);
    const auto value = readTestCell(state, true, "01020304", error);
    CHECK(value && *value == makeState(*state.shape, {1, 2, 3, 4}) && testCellText(ValueType::State, *value) == "01020304");

    CHECK(differenceText(ValueType::Bytes, {1, 2, 3}, {1, 0, 0}) == "2 of 3 bytes wrong, the first at offset 1");
    CHECK(differenceText(ValueType::Bytes, {1}, {1, 2}) == "expected 1 byte, got 2 bytes" && differenceText(ValueType::Bytes, {1}, {1}).empty());
    CHECK(differenceText(ValueType::Bool, yes, no) == "expected true, got false");
}

void testVectorCsv()
{
    const std::vector<TestPort> inputs = {{0, "state", ValueType::Bytes}, {2, "key", ValueType::Text}};
    const std::vector<TestPort> outputs = {{1, "state", ValueType::Bytes}};
    const TestImport good = testsFromCsv("\xEF\xBB\xBFname,state,key,state\r\n\"a, \"\"b\"\"\",0102,\"x\ny\",ff\r\n\r\n,03,,\r\n", inputs, outputs);
    CHECK(good.error.empty() && good.tests.size() == 2);
    CHECK((good.tests[0] == TestVector{"a, \"b\"", {{0, Bytes{1, 2}}, {2, toBytes("x\ny")}}, {{1, Bytes{0xFF}}}}));
    CHECK((good.tests[1] == TestVector{"", {{0, Bytes{3}}}, {}}));
    CHECK(testsFromCsv("", inputs, outputs).error == "The file is empty");
    CHECK(testsFromCsv("nonce\n00\n", inputs, outputs).error == "Column \"nonce\" is not a port of this group. Its ports are: state, key, state");
    CHECK(testsFromCsv("state\n0\n", inputs, outputs).error.find("Row 1: \"state\" must be hex") == 0);
    CHECK(testsFromCsv("state\n00,01\n", inputs, outputs).error.find("more cells") != std::string::npos);
}

void testGroupVectors()
{
    XorGroup x;
    TestRunner runner;
    CHECK(runTests(runner, x.bench.graph, x.bench.placed, x.group) == nullptr);

    TestVector good = currentTest(x.bench.graph, x.bench.placed, x.group);
    CHECK(good.inputs.size() == 2 && good.outputs.size() == 1 && shapeOf(good.inputs.begin()->second) && good.outputs.begin()->second == Bytes(16, 0x11));
    TestVector wrong = good;
    wrong.outputs.begin()->second[5] = 0;
    TestVector missing = good;
    missing.inputs.erase(missing.inputs.begin());
    TestVector nothing = good;
    nothing.outputs.clear();
    x.setTests({good, wrong, missing, nothing});
    const TestRunner::Results* results = runTests(runner, x.bench.graph, x.bench.placed, x.group);
    CHECK(results != nullptr && results->passed == 1 && results->outcomes[0].error.empty());
    CHECK(results->outcomes[1].error.find("1 of 16 bytes wrong, the first at offset 5") != std::string::npos);
    CHECK(results->outcomes[2].error.find("has no value") != std::string::npos && results->outcomes[3].error.find("Nothing to compare") == 0);

    // Dữ liệu ngoài nhóm đổi thì kết quả vẫn dùng được; nội dung nhóm đổi thì chạy lại.
    x.bench.graph.find(x.key)->setLocal(0, Bytes(16, 0x22));
    evaluateGroups(x.bench.graph, x.bench.placed, builtinNodes());
    runner.update(x.bench.graph, x.bench.placed, builtinNodes());
    CHECK(!runner.busy() && runner.results(x.group) != nullptr);
    const NodeId flip = addInside(x.bench, x.group, "NOT");
    const NodeId out = endOf(x.bench.graph, x.bench.placed, x.group, GroupRole::Outputs);
    const int port = x.bench.graph.links().empty() ? 0 : x.bench.graph.linksFrom(x.gate)[0].toPort;
    CHECK(x.bench.graph.connect(x.gate, 0, flip, 0) && x.bench.graph.connect(flip, 0, out, port));
    results = runTests(runner, x.bench.graph, x.bench.placed, x.group);
    CHECK(results != nullptr && results->passed == 0 && results->outcomes[0].got.begin()->second == Bytes(16, 0xEE));

    // Lặp hai lần: vẫn là bảng đó, và khóa cộng một lần vì vòng sau không nối với vòng trước.
    x.end(GroupRole::Outputs).setChoice(0, 1);
    good.outputs.begin()->second = Bytes(16, 0xEE);
    x.setTests({good});
    results = runTests(runner, x.bench.graph, x.bench.placed, x.group);
    CHECK(results != nullptr && results->passed == 1);

    // Đi cùng nhóm khi lưu, chép và undo.
    Project project;
    project.nodes = x.bench.placed;
    const std::set<NodeId> copies = copyNodes(x.bench.graph, x.bench.placed, {x.group}, false, project.graph, project.nodes = {}, 0, 0, builtinNodes());
    CHECK(loadTests(project.graph.find(*copies.begin())->stored()) == std::vector{good});
    const Project loaded = importProject(exportProject(project, builtinNodes()), builtinNodes());
    CHECK(std::any_of(loaded.nodes.begin(), loaded.nodes.end(), [&](const ProjectNode& p) { return loadTests(loaded.graph.nodes().at(p.id)->stored()) == std::vector{good}; }));
    x.bench.record();
    x.setTests({good, good});
    x.bench.record();
    x.bench.undo();
    CHECK(loadTests(x.bench.graph.find(x.group)->stored()).size() == 1);

    // Nhóm bị xóa trong lúc đang chạy.
    x.setTests({good, good, good});
    evaluateGroups(x.bench.graph, x.bench.placed, builtinNodes());
    runner.update(x.bench.graph, x.bench.placed, builtinNodes());
    removeNodes(x.bench.graph, x.bench.placed, {x.group});
    CHECK(runTests(runner, x.bench.graph, x.bench.placed, x.group) == nullptr);
}

// State đi thẳng vào XOR trong nhóm lặp.
void testStateIntoGate()
{
    XorGroup x;
    x.end(GroupRole::Outputs).setChoice(0, 1);
    x.finish();
    CHECK(x.end(GroupRole::Outputs).error().empty() && x.bench.graph.find(x.view)->outputValue(0) == Bytes(16, 0x11));
}

void testInParallel()
{
    RepeatProgress progress;
    std::vector<std::atomic<int>> seen(1000);
    std::atomic<int> after = 0;
    inParallel(1000, progress, [&](std::int64_t i) {
        ++seen[static_cast<std::size_t>(i)];
        after += i > 400 ? 1 : 0;
        return i != 400;
    });
    CHECK(std::all_of(seen.begin(), seen.begin() + 401, [](const auto& n) { return n == 1; }) && after < 599);
    progress.cancel = true;
    inParallel(1000, progress, [&](std::int64_t) { CHECK(!"cancelled"); return true; });
}

// Nhóm một chuỗi node, dữ liệu vào port đầu tiên của node đầu, khóa vào port thứ hai của `keyed`.
struct Chain {
    NodeId group;
    int data;
    int key;
};
Chain makeChain(Bench& bench, const std::vector<std::string>& names, std::size_t keyed, NodeId data, NodeId key)
{
    std::set<NodeId> ids;
    NodeId last = data;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const NodeId id = bench.add(names[i]);
        CHECK(bench.graph.connect(last, 0, id, 0) && (i != keyed || bench.graph.connect(key, 0, id, 1)));
        ids.insert(last = id);
    }
    CHECK(bench.graph.connect(last, 0, bench.add("Hex"), 0));
    evaluate(bench.graph);
    const NodeId group = makeGroup(bench.graph, bench.placed, ids, builtinNodes()).id;
    Node& in = *bench.graph.find(endOf(bench.graph, bench.placed, group, GroupRole::Inputs));
    Chain chain{group, -1, -1};
    for (const Link& link : bench.graph.links())
        if (link.to == endOf(bench.graph, bench.placed, group, GroupRole::Inputs)) {
            (link.from == key ? chain.key : chain.data) = link.toPort;
            in.setInputLabel(link.toPort, link.from == key ? "key" : "data");
        }
    return chain;
}

void testCheckDecryption()
{
    using D = DecryptionTestNode;
    Bench bench;
    const NodeId data = bench.add("Hex");
    const NodeId key = bench.add("Hex");
    const NodeId hidden = bench.add("Hex");
    for (const NodeId id : {data, key, hidden})
        bench.graph.find(id)->setLocal(0, Bytes(8, 1));
    const Chain encrypt = makeChain(bench, {"XOR", "NOT"}, 0, data, key);
    const Chain decrypt = makeChain(bench, {"NOT", "XOR"}, 1, hidden, key);
    const Chain wrong = makeChain(bench, {"XOR"}, 0, hidden, key);
    const NodeId check = bench.add("Check Decryption");
    Node& node = *bench.graph.find(check);
    const auto finish = [&] { finishRepeats(bench.graph, bench.placed); };
    finish();
    CHECK(node.error().empty() && node.status() == "Choose a group in the panel" && node.outputState(D::Ok) == OutputState::Waiting && !node.canAct());

    node.setNumber(D::EncryptGroup, encrypt.group);
    node.setNumber(D::DecryptGroup, decrypt.group);
    node.setNumber(D::Plaintext, encrypt.data);
    node.setNumber(D::Ciphertext, decrypt.data);
    finish();
    CHECK(node.error().empty() && node.outputValue(D::Ok) == yes && node.outputValue(D::Failure).empty() && node.status() == "100 tests pass");

    // Dữ liệu ở ngoài đổi mà không đổi độ dài thì không chạy lại.
    const unsigned revision = node.revision();
    bench.graph.find(key)->setLocal(0, Bytes(8, 2));
    finish();
    CHECK(node.revision() == revision && node.outputValue(D::Ok) == yes);

    // Thiếu bước NOT: sai ngay từ dữ liệu toàn 0.
    node.setNumber(D::DecryptGroup, wrong.group);
    node.setNumber(D::Ciphertext, wrong.data);
    finish();
    CHECK(node.error().empty() && node.outputValue(D::Ok) == no && node.status() == "Test 1 fails");
    CHECK(toString(node.outputValue(D::Failure)) == "Test 1 of 100\ndata: 0000000000000000\nkey: 0000000000000000\nencrypted: ffffffffffffffff\ndecrypted: ffffffffffffffff\n");
    CHECK(node.canAct());
    node.runAction();
    finish();
    CHECK(node.outputValue(D::Ok) == no && node.numbers()[D::Seed].value != 1);

    // Tên khóa khác nhau thì không ghép được.
    Node& in = *bench.graph.find(endOf(bench.graph, bench.placed, wrong.group, GroupRole::Inputs));
    in.setInputLabel(wrong.key, "k");
    node.setNumber(D::Tests, 7);
    finish();
    CHECK(node.error().find("needs \"k\"") != std::string::npos);
    in.setInputLabel(wrong.key, "key");
    node.setNumber(D::Tests, 0);
    finish();
    CHECK(node.error() == "Tests must be 1 to 100000");
    node.setNumber(D::Tests, 7);

    // Sửa bên trong nhóm thì tự chạy lại: thêm NOT vào cuối.
    const NodeId out = endOf(bench.graph, bench.placed, wrong.group, GroupRole::Outputs);
    const NodeId flip = addInside(bench, wrong.group, "NOT");
    for (const Link link : std::vector<Link>(bench.graph.links()))
        if (link.to == out) {
            bench.graph.disconnect(out, link.toPort);
            CHECK(bench.graph.connect(link.from, 0, flip, 0) && bench.graph.connect(flip, 0, out, link.toPort));
        }
    finish();
    CHECK(node.error().empty() && node.outputValue(D::Ok) == yes && node.status() == "7 tests pass");

    // Lưu rồi nạp: nhóm có id mới. Chép cả ba thì bản sao thử bản sao, chép một mình thì vẫn thử nhóm cũ.
    Project project;
    project.nodes = bench.placed;
    const std::set<NodeId> copies = copyNodes(bench.graph, bench.placed, {data, encrypt.group, wrong.group, check}, false, project.graph, project.nodes = {}, 0, 0, builtinNodes());
    CHECK(copies.size() == 4);
    Project loaded = importProject(exportProject(project, builtinNodes()), builtinNodes());
    finishRepeats(loaded.graph, loaded.nodes);
    const auto tester = [](const Graph& graph) {
        return std::find_if(graph.nodes().rbegin(), graph.nodes().rend(), [](const auto& n) { return dynamic_cast<const D*>(n.second.get()) != nullptr; })->second.get();
    };
    CHECK(tester(loaded.graph)->outputValue(D::Ok) == yes && loaded.graph.find(static_cast<NodeId>(*tester(loaded.graph)->numbers()[D::EncryptGroup].value))->groupRole() == GroupRole::Shell);
    copyNodes(bench.graph, bench.placed, {check}, false, bench.graph, bench.placed, 0, 0, builtinNodes());
    CHECK(tester(bench.graph) != &node && tester(bench.graph)->numbers()[D::EncryptGroup].value == encrypt.group);
    Project alone;
    copyNodes(bench.graph, bench.placed, {check}, false, alone.graph, alone.nodes, 0, 0, builtinNodes());
    CHECK(!tester(alone.graph)->numbers()[D::EncryptGroup].value);

    // Nhóm mã hóa lỗi, rồi bị xóa, rồi undo.
    bench.record();
    removeNodes(bench.graph, bench.placed, {wrong.group});
    finish();
    CHECK(node.error() == "The decrypt group no longer exists, choose another" && node.outputState(D::Ok) == OutputState::Waiting);
    bench.record();
    bench.undo();
    finish();
    CHECK(node.error().empty() && node.outputValue(D::Ok) == yes);
}

// AES-GCM: tag lấy từ output cùng tên của nhóm mã hóa.
void testCheckDecryptionTag()
{
    using D = DecryptionTestNode;
    Bench bench;
    const auto box = [&](const char* type) {
        const NodeId id = bench.add(type);
        Node& node = *bench.graph.find(id);
        for (int i = 0; i < static_cast<int>(node.choices().size()); ++i)
            for (int option = 0; option < static_cast<int>(node.choices()[i].options.size()); ++option)
                if (node.choices()[i].options[static_cast<std::size_t>(option)] == "GCM")
                    node.setChoice(i, option);
        for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i) {
            if (!node.inputs()[i].visible)
                continue;
            const NodeId from = bench.add("Hex");
            const std::string& name = node.inputs()[i].name;
            bench.graph.find(from)->setLocal(0, Bytes(name == "iv" || name == "nonce" ? 12 : 16, 0));
            CHECK(bench.graph.connect(from, 0, id, i));
        }
        for (int i = 0; i < static_cast<int>(node.outputs().size()); ++i)
            if (node.outputs()[i].visible)
                CHECK(bench.graph.connect(id, i, bench.add("Hex"), 0));
        const NodeId group = makeGroup(bench.graph, bench.placed, {id}, builtinNodes()).id;
        return group;
    };
    const NodeId encrypt = box("AES Encrypt");
    const NodeId decrypt = box("AES Decrypt");
    const NodeId check = bench.add("Check Decryption");
    Node& node = *bench.graph.find(check);
    node.setNumber(D::EncryptGroup, encrypt);
    node.setNumber(D::DecryptGroup, decrypt);
    finishRepeats(bench.graph, bench.placed);
    if (!node.error().empty())
        std::printf("%s\n", node.error().c_str());
    CHECK(node.error().empty() && node.outputValue(D::Ok) == yes);
}

// Một State nối vào input đầu tiên của node.
struct OnState {
    Bench bench;
    NodeId state;
    NodeId id;
    explicit OnState(const char* type) : state(bench.add("State")), id(bench.add(type)) { CHECK(bench.graph.connect(state, 0, id, 0)); }
    Node& node() { return *bench.graph.find(id); }
    Node& source() { return *bench.graph.find(state); }
    // size: vị trí trong danh sách 1, 4, 8, 16, 32, 64 bit.
    void shape(int size, int length, const Bytes& data, bool little = false)
    {
        source().setChoice(0, 0);
        source().setChoice(1, size);
        source().setChoice(2, little ? 1 : 0);
        source().setNumber(0, length);
        source().setLocal(0, data);
    }
    std::string run()
    {
        evaluate(bench.graph);
        return node().error().empty() ? hex(stateData(node().outputValue(0))) : node().error();
    }
};

void testSboxTables()
{
    const Bytes aes = aesSbox();
    CHECK(hex(Bytes(aes.begin(), aes.begin() + 16)) == "637c777bf26b6fc53001672bfed7ab76" && aes[0x53] == 0xED && aes[0xFF] == 0x16);
    Sbox box;
    CHECK(readSbox(unhex("C56B90AD3EF84712"), box).empty() && box == (Sbox{12, 5, 6, 11, 9, 0, 10, 13, 3, 14, 15, 8, 4, 7, 1, 2}));
    CHECK(readSbox({0, 1, 2, 3, 4, 5, 6, 7}, box).empty() && box.size() == 8);
    CHECK(readSbox(Bytes(12, 0), box) == "An S-box has 8, 16, 32, 64, 128 or 256 entries, got 12" && !readSbox({}, box).empty() && !readSbox(Bytes(512, 0), box).empty());
    CHECK(readSbox(Bytes(16, 0x1f), box) == "Entry 0x00 is 0x1f, but with 16 entries the largest value is 0x0f");

    // Các chỉ số đã công bố.
    const auto facts = [](const Bytes& data) {
        Sbox table;
        CHECK(readSbox(data, table).empty());
        const SboxFacts f = studySbox(table);
        return std::to_string(f.invertible) + " " + std::to_string(f.uniformity) + " " + std::to_string(f.nonlinearity) + " " + std::to_string(f.degree);
    };
    CHECK(facts(aes) == "1 4 112 7" && facts(unhex("C56B90AD3EF84712")) == "1 4 4 3");
    CHECK(facts(unhex("040b1f141a1509021b0508121d03061c1e13070e000d1118100c0119160a0f17")) == "1 8 8 2");  // Ascon
    CHECK(facts({0, 1, 2, 3, 4, 5, 6, 7}) == "1 8 0 1" && facts(Bytes(8, 3)) == "0 8 0 0");
    CHECK(facts({0, 1, 3, 6, 7, 4, 5, 2}) == "1 2 2 2");  // PRINTcipher: tốt nhất có thể với 3 bit

    // DDT và LAT, các chỉ số thêm ở Bước 145.
    Sbox aesBox(aes.begin(), aes.end());
    const std::vector<int> ddt = differenceTable(aesBox);
    bool rows = true;
    for (std::size_t a = 1; a < 256; ++a)
        rows = rows && std::count(ddt.begin() + a * 256, ddt.begin() + a * 256 + 256, 4) == 1 && std::count(ddt.begin() + a * 256, ddt.begin() + a * 256 + 256, 2) == 126;
    CHECK(rows && ddt[0] == 256);
    const std::vector<int> lat = linearTable(aesBox);
    int largest = 0;
    for (std::size_t i = 1; i < lat.size(); ++i)
        largest = std::max(largest, std::abs(lat[i]));
    CHECK(largest == 16 && lat[0] == 128);
    const SboxFacts aesFacts = studySbox(aesBox);
    CHECK(aesFacts.linearity == 16 && aesFacts.fixedPoints == 0 && aesFacts.differentialBranch == 2);
    const SboxFacts present = studySbox({12, 5, 6, 11, 9, 0, 10, 13, 3, 14, 15, 8, 4, 7, 1, 2});
    CHECK(present.uniformity == 4 && present.differentialBranch == 3 && present.linearBranch == 2 && present.fixedPoints == 0 && present.linearity == 4);
    const Sbox heys = {0xE, 4, 0xD, 1, 2, 0xF, 0xB, 8, 3, 0xA, 6, 0xC, 5, 9, 0, 7};
    const std::vector<int> heysDdt = differenceTable(heys);
    const std::vector<int> heysLat = linearTable(heys);
    CHECK(heysDdt[0xB * 16 + 2] == 8 && heysDdt[4 * 16 + 6] == 6 && heysDdt[2 * 16 + 5] == 6);
    CHECK(heysLat[0xB * 16 + 4] == 4 && heysLat[4 * 16 + 5] == -4);
}

void testSboxNode()
{
    OnState s("S-box");
    Node& node = s.node();
    CHECK(s.run() == std::string("63636363636363636363636363636363"));
    s.source().setLocal(0, unhex("00102030405060708090a0b0c0d0e0f0"));  // FIPS 197, vòng 1
    CHECK(s.run() == "63cab7040953d051cd60e0e7ba70e18c" && shapeOf(node.outputValue(0)) == shapeOf(node.inputValue(0)));
    const std::string once = s.run();
    node.setToggle(0, true);
    s.source().setLocal(0, unhex(once));
    CHECK(s.run() == "00102030405060708090a0b0c0d0e0f0" && node.label() == "Inverse S-box");
    node.setToggle(0, false);

    // S-box 4 bit trên mọi cỡ phần tử và thứ tự byte: mỗi nửa byte được thay như nhau.
    node.setLocal(1, unhex("C56B90AD3EF84712"));
    for (const bool little : {false, true})
        for (int size = 0; size < 6; ++size) {
            constexpr int bits[] = {1, 4, 8, 16, 32, 64};
            s.shape(size, 64 / bits[size], unhex("0123456789abcdef"), little);
            CHECK(s.run() == "c56b90ad3ef84712");
        }
    // 1 bit: ba bit liên tiếp, bit đứng trước là bit cao.
    node.setLocal(1, {0, 1, 3, 6, 7, 4, 5, 2});
    s.shape(0, 24, unhex("2ac000"));  // 001 010 101 100 0...
    CHECK(s.run() == "2e7000");      // 001 011 100 111 0...
    s.shape(0, 32, Bytes(4, 0));
    CHECK(s.run() == "32 elements of 1 bit cannot be cut into groups of 3");
    s.shape(2, 4, Bytes(4, 0));
    CHECK(s.run() == "A 3-bit S-box does not fit elements of 8 bits. Use elements of 1 bit");
    node.setLocal(1, Bytes(16, 5));
    node.setToggle(0, true);
    CHECK(s.run() == "This S-box has no inverse: entries 0x00 and 0x01 are both 0x05");
    node.setLocal(1, Bytes(9, 0));
    CHECK(s.run().find("got 9") != std::string::npos);

    // Bảng có sẵn nào cũng đảo được, và panel đọc được tính chất của nó.
    auto& table = dynamic_cast<TableNode&>(node);
    CHECK(table.facts().empty() && table.presets().size() == 4);
    s.shape(0, 40, unhex("0123456789"));
    for (int i = 0; i < 3; ++i) {
        table.usePreset(i);
        node.setToggle(0, false);
        const std::string there = s.run();
        CHECK(table.facts().size() == 9 && table.facts()[1].value == "yes");
        s.source().setLocal(0, unhex(there));
        node.setToggle(0, true);
        CHECK(there != "0123456789" && s.run() == "0123456789");
        s.source().setLocal(0, unhex("0123456789"));
    }
    // Chưa nối State thì chờ, không báo lỗi.
    s.bench.graph.disconnect(s.id, 0);
    evaluate(s.bench.graph);
    CHECK(node.error().empty() && node.outputState(0) == OutputState::Waiting);
}

void testPermutation()
{
    OnState s("Permutation");
    Node& node = s.node();
    auto& table = dynamic_cast<TableNode&>(node);
    const auto choose = [&](int moves, int reads, int counts, int zero) {
        node.setChoice(0, moves);
        node.setChoice(1, reads);
        node.setChoice(2, counts);
        node.setChoice(3, zero);
    };
    // ShiftRows, FIPS 197 vòng 1.
    s.source().setLocal(0, unhex("63cab7040953d051cd60e0e7ba70e18c"));
    CHECK(s.run() == "6353e08c0960e104cd70b751bacad0e7");
    node.setToggle(0, true);
    s.source().setLocal(0, unhex("6353e08c0960e104cd70b751bacad0e7"));
    CHECK(s.run() == "63cab7040953d051cd60e0e7ba70e18c" && node.label() == "Inverse permutation");
    node.setToggle(0, false);

    // Hai cách đọc bảng, đếm từ 0 hoặc từ 1.
    s.shape(2, 4, unhex("0a0b0c0d"));
    node.setLocal(1, toBytes("[1, 2, 3, 0]"));
    CHECK(s.run() == "0b0c0d0a");
    choose(0, 1, 0, 0);
    CHECK(s.run() == "0d0a0b0c");
    node.setToggle(0, true);
    CHECK(s.run() == "0b0c0d0a");
    node.setToggle(0, false);
    choose(0, 0, 1, 0);
    CHECK(s.run() == "Position 0 is outside 1 to 4");
    node.setLocal(1, toBytes("2\n3\n4\n1\n"));
    CHECK(s.run() == "0b0c0d0a");

    // Lớp bit của PRESENT, so với cách tính từ định nghĩa: bit i đi tới 16i mod 63, bit 0 là bit thấp nhất.
    table.usePreset(1);
    const std::string text = "0123456789abcdef";
    std::uint64_t value = 0x0123456789ABCDEF;
    std::uint64_t moved = 0;
    for (int i = 0; i < 64; ++i)
        moved |= (value >> i & 1) << (i == 63 ? 63 : 16 * i % 63);
    char expected[17];
    std::snprintf(expected, sizeof expected, "%016llx", static_cast<unsigned long long>(moved));
    for (int size = 0; size < 6; ++size) {
        constexpr int bits[] = {1, 4, 8, 16, 32, 64};
        s.shape(size, 64 / bits[size], unhex(text));
        CHECK(s.run() == expected);
    }
    // Cả một vòng của PRESENT với state 0: S-box cho toàn C, rồi hoán vị (khóa 0).
    s.shape(1, 16, Bytes(8, 0xCC));
    CHECK(s.run() == "ffffffff00000000");
    node.setToggle(0, true);
    s.shape(1, 16, unhex("ffffffff00000000"));
    CHECK(s.run() == "cccccccccccccccc" && node.label() == "Inverse bit permutation");
    node.setToggle(0, false);
    // Đếm từ bit cao nhất của phần tử đầu tiên: đảo ngược cả 8 bit.
    choose(1, 0, 0, 0);
    s.shape(2, 1, unhex("c1"));
    node.setLocal(1, toBytes("7 6 5 4 3 2 1 0"));
    CHECK(s.run() == "83");
    node.setLocal(1, toBytes("1 0 2 3 4 5 6 7"));
    s.shape(2, 1, unhex("80"));
    CHECK(s.run() == "40");

    choose(0, 0, 0, 0);
    s.shape(2, 4, unhex("0a0b0c0d"));
    const auto error = [&](const char* positions) {
        node.setLocal(1, toBytes(positions));
        return s.run();
    };
    CHECK(error("0 1 1 3") == "Used more than once: 1. Missing: 2");
    CHECK(error("0 1 2") == "The table has 3 positions, but the state has 4 elements. Missing: 3.");
    CHECK(error("") == "The table has 0 positions, but the state has 4 elements");
    CHECK(error("0 1 2 4") == "Position 4 is outside 0 to 3" && error("0 1 2 -1") == "Position -1 is outside 0 to 3");
    CHECK(error("0 1 x 3") == "\"x\" is not a position" && error("0 1 2.5 3") == "\"2.5\" is not a position");
    CHECK(error("99999999999999999999").find("is outside 0 to 3") != std::string::npos);
    s.shape(2, 16, Bytes(16, 1));
    CHECK(error("0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0") == "Used more than once: 0. Missing: 1, 2, 3, 4, 5, 6, 7, 8 and 7 more");
}

void testDiffusion()
{
    using D = DiffusionTestNode;
    // Một nhóm chỉ XOR khóa: mỗi bit vào đổi đúng một bit ra, ở cùng chỗ.
    XorGroup x;
    const NodeId test = x.bench.add("Diffusion Test");
    Node& node = *x.bench.graph.find(test);
    auto& tester = dynamic_cast<GroupTestNode&>(node);
    x.finish();
    CHECK(node.error().empty() && node.status() == "Choose a group in the panel");
    node.setNumber(D::Group, x.group);
    x.finish();
    CHECK(node.error().empty() && tester.result() != nullptr && node.status() == "No full diffusion seen in 100 samples, 0.8% of bit pairs linked");
    const Diffusion& one = *tester.result()->diffusion;
    CHECK(one.inputs == 128 && one.outputs == 128 && one.samples == 100 && one.rounds.size() == 1 && one.full() == 0);
    bool diagonal = true;
    for (std::size_t in = 0; in < 128; ++in)
        for (std::size_t out = 0; out < 128; ++out)
            diagonal = diagonal && one.rounds[0].changed[in * 128 + out] == (in == out ? 100 : 0);
    CHECK(diagonal && one.rounds[0].average == 1.0 / 128 && one.rounds[0].linked == 1.0 / 128);
    CHECK(toString(node.outputValue(0)).find("    1     0.8%         0 (0.8%)  0.8%") != std::string::npos);

    // Số mẫu, độ dài và kiểu của port.
    node.setNumber(D::Samples, 0);
    x.finish();
    CHECK(node.error() == "Samples must be 1 to 1000");
    node.setNumber(D::Samples, 3);
    node.setNumber(D::Output, 9);
    x.finish();
    CHECK(node.error().find("needs an input and an output") != std::string::npos);
    node.setNumber(D::Output, std::nullopt);
    x.bench.graph.find(x.state)->setNumber(1, 16);
    x.bench.graph.find(x.state)->setNumber(2, 8);
    x.bench.graph.find(x.key)->setLocal(0, Bytes(128, 1));
    x.finish();
    CHECK(node.error().find("has 128 bytes, this test needs at most 64") != std::string::npos);
}

// SPN lặp N vòng: cộng khóa, S-box trên từng phần tử 4 bit, hoán vị bit. Hai input của nhóm: bản rõ và khóa.
struct SpnGroup {
    Bench bench;
    Graph& graph = bench.graph;
    NodeId start = bench.add("State"), key = bench.add("Hex"), add = bench.add("XOR"), box = bench.add("S-box"), bits = bench.add("Permutation"),
           view = bench.add("Hex");
    NodeId group = 0;
    int plaintext = 0;  // port của nhóm

    // sbox: bảng có sẵn của S-box; layer: bảng hoán vị bit, rỗng = lớp bit của PRESENT.
    SpnGroup(int rounds, int elements, int sbox, const char* layer, const Bytes& roundKey)
    {
        Node& state = *graph.find(start);
        state.setChoice(0, 0);  // mảng các phần tử 4 bit
        state.setChoice(1, 1);
        state.setNumber(0, elements);
        graph.find(key)->setLocal(0, roundKey);
        static_cast<TableNode&>(*graph.find(box)).usePreset(sbox);
        if (*layer == 0) {
            static_cast<TableNode&>(*graph.find(bits)).usePreset(1);
        } else {
            graph.find(bits)->setChoice(0, 1);
            graph.find(bits)->setLocal(1, toBytes(layer));
        }
        CHECK(graph.connect(start, 0, add, 0) && graph.connect(key, 0, add, 1) && graph.connect(add, 0, box, 0) && graph.connect(box, 0, bits, 0)
              && graph.connect(bits, 0, view, 0));
        evaluate(graph);
        group = makeGroup(graph, bench.placed, {add, box, bits}, builtinNodes()).id;
        const NodeId in = endOf(graph, bench.placed, group, GroupRole::Inputs);
        const Link first = *graph.linkTo(add, 0);
        plaintext = first.fromPort;
        const NodeId previous = addInside(bench, group, "Previous Round");
        graph.find(previous)->setChoice(0, 3);
        graph.disconnect(add, 0);
        CHECK(graph.connect(in, first.fromPort, previous, 0) && graph.connect(previous, 0, add, 0) && graph.connect(bits, 0, previous, 1));
        Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
        out.setChoice(0, 1);
        out.setNumber(Rounds, rounds);
    }
};

// SPN 16 bit của Heys.
struct HeysGroup : SpnGroup {
    explicit HeysGroup(int rounds) : SpnGroup(rounds, 4, 3, "0 4 8 12 1 5 9 13 2 6 10 14 3 7 11 15", unhex("1234")) {}
};

// PRESENT dùng một khóa cho mọi vòng (không có lịch khóa), 64 bit, bit 0 là bit thấp nhất như trong bài báo.
struct PresentGroup : SpnGroup {
    explicit PresentGroup(int rounds) : SpnGroup(rounds, 16, 1, "", unhex("0123456789abcdef")) {}
};

// GIFT-64 (Banik và cộng sự, CHES 2017): S-box GS và lớp bit P64, cũng đánh số bit từ bit thấp nhất. Một khóa cho mọi vòng.
struct GiftGroup : SpnGroup {
    explicit GiftGroup(int rounds) : SpnGroup(rounds, 16, 1, giftLayer().c_str(), unhex("0123456789abcdef"))
    {
        graph.find(box)->setLocal(1, unhex("1a4c6f392db7508e"));
        graph.find(bits)->setChoice(1, 1);  // bảng ghi chỗ mỗi bit đi tới
        graph.find(bits)->setChoice(3, 1);  // bit 0 là bit thấp nhất
    }

    static std::string giftLayer()
    {
        std::string table;
        for (int i = 0; i < 64; ++i)
            table += std::to_string(4 * (i / 16) + 16 * ((3 * (i % 16 / 4) + i % 4) % 4) + i % 4) + " ";
        return table;
    }
};

// State 64 bit của PRESENT viết thành 8 byte, byte đầu chứa các bit cao nhất; bit 0 là bit thấp nhất như trong bài báo.
Bytes presentWord(std::uint64_t word)
{
    Bytes data(8);
    for (int i = 0; i < 8; ++i)
        data[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(word >> (56 - 8 * i));
    return data;
}

// Đường đi 2 vòng PRESENT, mỗi vòng một S-box hoạt động; lớp bit đưa bit i tới 16i mod 63.
// Vi sai: DDT(7, 1) = 4 ở nibble 0, bit 0 đứng yên, DDT(1, 3) = 4, ra bit 0 và 16: p = 2^-4.
constexpr std::uint64_t presentDiffIn = 0x7, presentDiffOut = 0x10001;
// Tuyến tính: LAT(7, 4) = +4 ở nibble 0, bit 2 tới bit 32, LAT(1, 5) = -4, ra bit 32 -> 8 và 34 -> 40: |bias| = 2 (1/4)^2 = 1/8.
constexpr std::uint64_t presentMaskIn = 0x7, presentMaskOut = 0x10000000100;

// PRESENT: một bit vào tới 1, 4 rồi 16 S-box, nên khuếch tán hết sau 3 vòng (lớp bit đưa 4 bit ra của mỗi S-box tới 4 S-box khác nhau, bài báo PRESENT).
void testPresentDiffusion()
{
    using D = DiffusionTestNode;
    PresentGroup present(4);
    Node& onPresent = *present.graph.find(present.bench.add("Diffusion Test"));
    onPresent.setNumber(D::Group, present.group);
    onPresent.setNumber(D::Input, present.plaintext);
    finishRepeats(present.graph, present.bench.placed);
    std::printf("PRESENT 4 rounds: %s %s\n", onPresent.error().c_str(), onPresent.status().c_str());
    const auto spread = dynamic_cast<GroupTestNode&>(onPresent).result();
    CHECK(onPresent.error().empty() && onPresent.status() == "Full diffusion after 3 rounds" && spread != nullptr && spread->diffusion != nullptr);
    if (spread != nullptr && spread->diffusion != nullptr)
        CHECK(spread->diffusion->rounds[0].linked == 4.0 / 64 && spread->diffusion->rounds[1].linked == 16.0 / 64);
}

void testDifferential()
{
    using D = DifferentialTestNode;
    // Một S-box Heys trên 2 phần tử 4 bit, thử mọi input: số cặp đúng bằng DDT nhân 16.
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId start = bench.add("State"), box = bench.add("S-box"), view = bench.add("Hex");
    graph.find(start)->setChoice(0, 0);
    graph.find(start)->setChoice(1, 1);
    graph.find(start)->setNumber(0, 2);
    static_cast<TableNode&>(*graph.find(box)).usePreset(3);
    CHECK(graph.connect(start, 0, box, 0) && graph.connect(box, 0, view, 0));
    evaluate(graph);
    const NodeId group = makeGroup(graph, bench.placed, {box}, builtinNodes()).id;
    const NodeId test = bench.add("Differential Test");
    Node& node = *graph.find(test);
    node.setNumber(D::Group, group);
    finishRepeats(graph, bench.placed);
    CHECK(node.error() == "Type a difference of 1 byte for \"s\", now it has 0 bytes");
    node.setLocal(D::Difference, unhex("00"));
    finishRepeats(graph, bench.placed);
    CHECK(node.error().find("all zeros") != std::string::npos);
    node.setLocal(D::Difference, unhex("b0"));
    node.setLocal(D::Expected, unhex("20"));
    node.setToggle(D::everyInput, true);
    finishRepeats(graph, bench.placed);
    const auto result = dynamic_cast<GroupTestNode&>(node).result();
    CHECK(node.error().empty() && result != nullptr && result->differences != nullptr);
    if (result == nullptr || result->differences == nullptr)
        return;
    const OutputDifferences& found = *result->differences;
    CHECK(found.pairs == 256 && found.rounds.size() == 1 && found.rounds[0].expected == 128);
    const std::vector<int> ddt = differenceTable({0xE, 4, 0xD, 1, 2, 0xF, 0xB, 8, 3, 0xA, 6, 0xC, 5, 9, 0, 7});
    bool same = true;
    for (const auto& [value, count] : found.rounds[0].common)
        same = same && value.size() == 1 && (value[0] & 15) == 0 && count == ddt[0xB * 16 + (value[0] >> 4)] * 16;
    CHECK(same && found.rounds[0].common[0].first == unhex("20"));
    CHECK(toString(node.outputValue(D::Probability)) == "0.5" && node.outputValue(D::Best) == unhex("20"));
    CHECK(node.status() == "Expected difference: 128 of 256 pairs, p = 0.5 = 2^-1.00");
    node.setLocal(D::Expected, unhex("2000"));
    finishRepeats(graph, bench.placed);
    CHECK(node.error() == "Type an expected difference of 1 byte for \"state\", now it has 2 bytes");

    // SPN của Heys, 3 vòng: 0B00 thành 0606 với xác suất gần 27/1024.
    HeysGroup heys(3);
    const NodeId spn = heys.bench.add("Differential Test");
    Node& tester = *heys.graph.find(spn);
    tester.setNumber(D::Group, heys.group);
    tester.setNumber(D::Input, heys.plaintext);
    tester.setLocal(D::Difference, unhex("0b00"));
    tester.setLocal(D::Expected, unhex("0606"));
    finishRepeats(heys.graph, heys.bench.placed);
    const auto spnResult = dynamic_cast<GroupTestNode&>(tester).result();
    CHECK(tester.error().empty() && spnResult != nullptr && spnResult->differences != nullptr);
    if (spnResult == nullptr || spnResult->differences == nullptr)
        return;
    const OutputDifferences& spnFound = *spnResult->differences;
    const double p = static_cast<double>(spnFound.rounds.back().expected) / 10000;
    std::printf("Heys 3 rounds: %s\n", tester.status().c_str());
    CHECK(spnFound.rounds.size() == 3 && p > 0.021 && p < 0.032 && tester.status().find("within noise") == std::string::npos);
    // 20 cặp: hiệu hay gặp nhất sau 3 vòng chỉ là tình cờ.
    tester.setLocal(D::Expected, {});
    tester.setNumber(D::Pairs, 20);
    finishRepeats(heys.graph, heys.bench.placed);
    CHECK(tester.error().empty() && tester.status().ends_with(", within noise"));

    // PRESENT 2 vòng: S-box có xác suất vi sai lớn nhất 2^-2 (Bogdanov và cộng sự, CHES 2007), đường đi hai S-box nên p = 2^-4.
    PresentGroup present(2);
    Node& onPresent = *present.graph.find(present.bench.add("Differential Test"));
    onPresent.setNumber(D::Group, present.group);
    onPresent.setNumber(D::Input, present.plaintext);
    onPresent.setLocal(D::Difference, presentWord(presentDiffIn));
    onPresent.setLocal(D::Expected, presentWord(presentDiffOut));
    finishRepeats(present.graph, present.bench.placed);
    const auto presentResult = dynamic_cast<GroupTestNode&>(onPresent).result();
    std::printf("PRESENT 2 rounds: %s %s\n", onPresent.error().c_str(), onPresent.status().c_str());
    CHECK(onPresent.error().empty() && presentResult != nullptr && presentResult->differences != nullptr);
    if (presentResult == nullptr || presentResult->differences == nullptr)
        return;
    const double q = static_cast<double>(presentResult->differences->rounds.back().expected) / 10000;
    CHECK(std::abs(q - 1.0 / 16) < 0.01 && onPresent.status().find("within noise") == std::string::npos);
}

void testLinear()
{
    using L = LinearTestNode;
    // Một S-box Heys trên 2 phần tử 4 bit, thử mọi input: đúng bằng LAT.
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId start = bench.add("State"), box = bench.add("S-box"), view = bench.add("Hex");
    graph.find(start)->setChoice(0, 0);
    graph.find(start)->setChoice(1, 1);
    graph.find(start)->setNumber(0, 2);
    static_cast<TableNode&>(*graph.find(box)).usePreset(3);
    CHECK(graph.connect(start, 0, box, 0) && graph.connect(box, 0, view, 0));
    evaluate(graph);
    const NodeId group = makeGroup(graph, bench.placed, {box}, builtinNodes()).id;
    Node& node = *graph.find(bench.add("Linear Test"));
    node.setNumber(L::Group, group);
    node.setLocal(L::InputMask, unhex("b0"));
    node.setToggle(L::everyInput, true);
    finishRepeats(graph, bench.placed);
    CHECK(node.error().find("Type an output mask of 1 byte") == 0);
    node.setLocal(L::OutputMask, unhex("40"));
    finishRepeats(graph, bench.placed);
    const auto result = dynamic_cast<GroupTestNode&>(node).result();
    CHECK(node.error().empty() && result != nullptr && result->linear != nullptr);
    if (result == nullptr || result->linear == nullptr)
        return;
    CHECK(result->linear->samples == 256 && result->linear->holds[0][0] == 192 && toString(node.outputValue(L::Bias)) == "0.25");
    CHECK(node.status() == "Bias: +0.2500 (correlation +0.5000, |bias| = 2^-2.00)");
    node.setLocal(L::OutputMask, unhex("50"));  // LAT (B, 5) = 0
    finishRepeats(graph, bench.placed);
    CHECK(node.error().empty() && toString(node.outputValue(L::Bias)) == "0");

    // SPN của Heys, 3 vòng: mặt nạ 0B00 và 0505 lệch khoảng 1/32, dấu đổi theo khóa.
    HeysGroup heys(3);
    Node& tester = *heys.graph.find(heys.bench.add("Linear Test"));
    tester.setNumber(L::Group, heys.group);
    tester.setNumber(L::Input, heys.plaintext);
    tester.setLocal(L::InputMask, unhex("0b00"));
    tester.setLocal(L::OutputMask, unhex("0505"));
    tester.setNumber(L::Keys, 3);
    finishRepeats(heys.graph, heys.bench.placed);
    const auto spn = dynamic_cast<GroupTestNode&>(tester).result();
    CHECK(tester.error().empty() && spn != nullptr && spn->linear != nullptr);
    if (spn == nullptr || spn->linear == nullptr)
        return;
    std::printf("Heys 3 rounds: %s\n", tester.status().c_str());
    bool near = spn->linear->holds.size() == 3;
    for (std::size_t k = 0; k < 3; ++k)
        near = near && std::abs(std::abs(spn->linear->bias(2, k)) - 1.0 / 32) < 0.015;
    CHECK(near && tester.status().starts_with("RMS bias after round 3: 0.0") && tester.status().find("within noise") == std::string::npos);
    // Mặt nạ không có liên hệ: nhiều khóa vẫn báo là nhiễu.
    tester.setLocal(L::InputMask, unhex("0001"));
    tester.setLocal(L::OutputMask, unhex("8000"));
    finishRepeats(heys.graph, heys.bench.placed);
    std::printf("unrelated masks: %s\n", tester.status().c_str());
    CHECK(tester.error().empty() && tester.status().ends_with(", within noise"));
    tester.setLocal(L::InputMask, unhex("0b00"));
    tester.setLocal(L::OutputMask, unhex("0505"));
    // Một khóa: dùng khóa đang nối.
    tester.setNumber(L::Keys, 1);
    finishRepeats(heys.graph, heys.bench.placed);
    CHECK(tester.error().empty() && std::abs(std::abs(dynamic_cast<GroupTestNode&>(tester).result()->linear->bias(2, 0)) - 1.0 / 32) < 0.015);
    heys.graph.find(heys.key)->setLocal(0, {});
    finishRepeats(heys.graph, heys.bench.placed);
    CHECK(tester.error().find("Connect a value to") == 0);

    // PRESENT 2 vòng: |bias| lớn nhất của S-box là 2^-2 (Bogdanov và cộng sự, CHES 2007), hai S-box nên |bias| = 2 (2^-2)^2 = 1/8.
    PresentGroup present(2);
    Node& onPresent = *present.graph.find(present.bench.add("Linear Test"));
    onPresent.setNumber(L::Group, present.group);
    onPresent.setNumber(L::Input, present.plaintext);
    onPresent.setLocal(L::InputMask, presentWord(presentMaskIn));
    onPresent.setLocal(L::OutputMask, presentWord(presentMaskOut));
    onPresent.setNumber(L::Keys, 3);
    finishRepeats(present.graph, present.bench.placed);
    const auto presentResult = dynamic_cast<GroupTestNode&>(onPresent).result();
    std::printf("PRESENT 2 rounds: %s %s\n", onPresent.error().c_str(), onPresent.status().c_str());
    CHECK(onPresent.error().empty() && presentResult != nullptr && presentResult->linear != nullptr);
    if (presentResult == nullptr || presentResult->linear == nullptr)
        return;
    bool eighth = true;
    for (std::size_t k = 0; k < 3; ++k)
        eighth = eighth && std::abs(std::abs(presentResult->linear->bias(1, k)) - 1.0 / 8) < 0.02;
    CHECK(eighth && onPresent.status().find("within noise") == std::string::npos);
}

// SPN thêm một vòng cuối không hoán vị (cộng khóa, S-box, cộng khóa), nhóm lùi một vòng và node Last Round Attack đã chọn hai nhóm.
template <class Spn>
struct SpnAttack {
    using A = LastRoundAttackNode;
    Spn spn;
    Graph& graph = spn.graph;
    Bench& bench = spn.bench;
    NodeId cipher = 0;
    NodeId undo = 0;
    NodeId attack = 0;

    // count: số vòng của nhóm SPN; sbox: bảng có sẵn của S-box; elements: số phần tử 4 bit; last, final: hai khóa của vòng cuối.
    SpnAttack(int count, int sbox, int elements, const Bytes& last, const Bytes& final) : spn(count)
    {
        // Vòng cuối: cộng khóa, S-box, cộng khóa (không hoán vị).
        const NodeId k4 = bench.add("Hex"), x4 = bench.add("XOR"), box4 = bench.add("S-box"), k5 = bench.add("Hex"), x5 = bench.add("XOR"), result = bench.add("Hex");
        graph.find(k4)->setLocal(0, last);
        graph.find(k5)->setLocal(0, final);
        static_cast<TableNode&>(*graph.find(box4)).usePreset(sbox);
        finishRepeats(graph, bench.placed);
        const Link rounds = *graph.linkTo(spn.view, 0);  // dây ra khỏi nhóm đi từ node Outputs bên trong
        graph.disconnect(spn.view, 0);
        CHECK(graph.connect(rounds.from, rounds.fromPort, x4, 0));
        CHECK(graph.connect(k4, 0, x4, 1));
        evaluate(graph);  // XOR theo kiểu của dây vào, nên phải tính xong mới nối được ra port state
        CHECK(graph.connect(x4, 0, box4, 0) && graph.connect(box4, 0, x5, 0) && graph.connect(k5, 0, x5, 1));
        evaluate(graph);
        CHECK(graph.connect(x5, 0, result, 0));
        finishRepeats(graph, bench.placed);
        cipher = makeGroup(graph, bench.placed, {spn.group, x4, box4, x5}, builtinNodes()).id;
        // Lùi một vòng: cộng khóa đoán rồi S-box ngược.
        const NodeId seen = bench.add("State"), guess = bench.add("Hex"), xu = bench.add("XOR"), boxu = bench.add("S-box"), u4 = bench.add("Hex");
        graph.find(seen)->setChoice(0, 0);
        graph.find(seen)->setChoice(1, 1);
        graph.find(seen)->setNumber(0, elements);
        graph.find(guess)->setLocal(0, final);
        static_cast<TableNode&>(*graph.find(boxu)).usePreset(sbox);
        graph.find(boxu)->setToggle(0, true);
        CHECK(graph.connect(seen, 0, xu, 0) && graph.connect(guess, 0, xu, 1));
        evaluate(graph);
        CHECK(graph.connect(xu, 0, boxu, 0) && graph.connect(boxu, 0, u4, 0));
        evaluate(graph);
        undo = makeGroup(graph, bench.placed, {xu, boxu}, builtinNodes()).id;
        const Node& undoIn = *graph.find(endOf(graph, bench.placed, undo, GroupRole::Inputs));
        int cipherPort = -1, keyPort = -1;
        for (int i = 0; i < maxGroupPorts; ++i)
            if (undoIn.inputs()[i].visible)
                (undoIn.inputs()[i].type == ValueType::State ? cipherPort : keyPort) = i;
        finishRepeats(graph, bench.placed);

        attack = bench.add("Last Round Attack");
        Node& node = *graph.find(attack);
        node.setNumber(A::EncryptGroup, cipher);
        node.setNumber(A::UndoGroup, undo);
        node.setNumber(A::UndoInput, cipherPort);
        node.setNumber(A::UndoKey, keyPort);
    }
};

// SPN đủ 4 vòng của Heys.
struct HeysAttack : SpnAttack<HeysGroup> {
    HeysAttack() : SpnAttack(3, 3, 4, unhex("9e07"), unhex("7a3c")) {}
};

// PRESENT 3 vòng: 2 vòng đủ rồi vòng cuối.
struct PresentAttack : SpnAttack<PresentGroup> {
    PresentAttack() : SpnAttack(2, 1, 16, unhex("f0e1d2c3b4a59687"), unhex("0123456789abcdef")) {}
};

// Tấn công vòng cuối trên SPN đủ 4 vòng của Heys: tìm 8 bit khóa cuối ở S-box 2 và 4.
void testLastRoundAttack()
{
    using A = LastRoundAttackNode;
    HeysAttack setup;
    Graph& graph = setup.graph;
    Bench& bench = setup.bench;
    Node& node = *graph.find(setup.attack);
    finishRepeats(graph, bench.placed);
    CHECK(node.error().find("Type \"key bits\"") == 0);
    node.setLocal(A::KeyBits, unhex("0f0f"));
    node.setLocal(A::Difference, unhex("0b00"));
    node.setLocal(A::Expected, unhex("0606"));
    node.setLocal(A::CheckMask, unhex("0f0f"));
    node.setNumber(A::Pairs, 500);  // mỗi lần lùi một vòng là một lần chép nhóm, nên test dùng ít cặp hơn bài hướng dẫn
    const auto start = std::chrono::steady_clock::now();
    finishRepeats(graph, bench.placed);
    std::printf("differential attack: %s | %s, %.1f s\n", node.error().c_str(), node.status().c_str(),
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    auto ranking = dynamic_cast<GroupTestNode&>(node).result();
    CHECK(node.error().empty() && ranking != nullptr && ranking->ranking != nullptr);
    if (ranking == nullptr || ranking->ranking == nullptr)
        return;
    CHECK(ranking->ranking->keys.size() == 256 && ranking->ranking->realRank == 1 && node.outputValue(A::Key) == unhex("0a0c"));
    // Không lọc theo bản mã như bài hướng dẫn, nên cặp đúng nhiều hơn 27/1024 một chút.
    CHECK(ranking->ranking->keys[0].second > 0.02 && ranking->ranking->keys[0].second < 0.06 && node.status() == "Best guess 0a0c, the key now connected");
    // Đoán thiếu: nibble cuối được kiểm nhưng không đoán.
    node.setLocal(A::KeyBits, unhex("0f00"));
    finishRepeats(graph, bench.placed);
    CHECK(node.error().find("also depend on key bits") != std::string::npos);
    node.setLocal(A::KeyBits, unhex("0f0f"));
    // Quá ít cặp: nhiều khóa cùng điểm.
    node.setNumber(A::Pairs, 10);
    finishRepeats(graph, bench.placed);
    std::printf("10 pairs: %s\n", node.status().c_str());
    CHECK(node.error().empty() && node.status().find("shares ranks") != std::string::npos);
    node.setNumber(A::Pairs, 500);

    node.setChoice(0, A::Linear);
    CHECK(!node.inputs()[A::Difference].visible && node.inputs()[A::InputMask].visible);
    node.setLocal(A::InputMask, unhex("0b00"));
    node.setLocal(A::OutputMask, unhex("0505"));
    node.setNumber(A::Pairs, 2000);
    const auto again = std::chrono::steady_clock::now();
    finishRepeats(graph, bench.placed);
    std::printf("linear attack: %s | %s, %.1f s\n", node.error().c_str(), node.status().c_str(),
                std::chrono::duration<double>(std::chrono::steady_clock::now() - again).count());
    ranking = dynamic_cast<GroupTestNode&>(node).result();
    CHECK(node.error().empty() && ranking != nullptr && ranking->ranking != nullptr && ranking->ranking->realRank == 1);
    if (ranking != nullptr && ranking->ranking != nullptr)
        CHECK(std::abs(ranking->ranking->keys[0].second - 1.0 / 32) < 0.02);

    // PRESENT 3 vòng, dùng hai đường đi 2 vòng ở trên: đoán 8 bit khóa cuối ở nibble 0 và 4 (vi sai), 2 và 10 (tuyến tính).
    // Hiệu (mặt nạ) vào S-box cuối chỉ có một bit, nên vài khóa cho đúng cùng điểm: khóa thật nằm trong nhóm đứng đầu,
    // và node phải báo nhóm đó chứ không chọn bừa một khóa.
    PresentAttack present;
    Node& onPresent = *present.graph.find(present.attack);
    const auto topTie = [&](std::uint64_t real, const char* tie) {
        finishRepeats(present.graph, present.bench.placed);
        std::printf("PRESENT attack: %s | %s\n", onPresent.error().c_str(), onPresent.status().c_str());
        const auto found = dynamic_cast<GroupTestNode&>(onPresent).result();
        if (!onPresent.error().empty() || found == nullptr || found->ranking == nullptr || found->ranking->realRank == 0)
            return -1.0;
        const auto& keys = found->ranking->keys;
        const double best = keys[0].second;
        CHECK(keys[static_cast<std::size_t>(found->ranking->realRank) - 1] == std::make_pair(presentWord(real), best));
        CHECK(onPresent.status().find(tie) != std::string::npos);
        return best;
    };
    onPresent.setLocal(A::KeyBits, presentWord(0xf000f));
    onPresent.setLocal(A::Difference, presentWord(presentDiffIn));
    onPresent.setLocal(A::Expected, presentWord(presentDiffOut));
    onPresent.setLocal(A::CheckMask, presentWord(0xf000f));
    onPresent.setNumber(A::Pairs, 300);
    CHECK(topTie(0xb000f, "tied with 3 other keys") > 1.0 / 16);  // chỉ kiểm hai nibble, nên nhiều cặp hơn p = 2^-4
    onPresent.setChoice(0, A::Linear);
    onPresent.setLocal(A::KeyBits, presentWord(0xf0000000f00));
    onPresent.setLocal(A::InputMask, presentWord(presentMaskIn));
    onPresent.setLocal(A::OutputMask, presentWord(presentMaskOut));
    onPresent.setNumber(A::Pairs, 2000);
    CHECK(std::abs(topTie(0x50000000d00, "tied with") - 1.0 / 8) < 0.04);
}

// Các vòng của AES: S-box, ShiftRows, MixColumns, cộng khóa. Khuếch tán hết sau 2 vòng.
void testAesDiffusion()
{
    using D = DiffusionTestNode;
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId start = bench.add("State");
    const NodeId key = bench.add("State");
    const NodeId box = bench.add("S-box");
    const NodeId rows = bench.add("Permutation");
    const NodeId mix = bench.add("Function");
    const NodeId add = bench.add("XOR");
    const NodeId view = bench.add("Hex");
    for (const NodeId id : {start, key})
        graph.find(id)->setChoice(3, 1);  // đầy từng cột, như AES
    for (const FunctionExample& example : functionExamples())
        if (std::string(example.name) == "MixColumns")
            graph.find(mix)->setStored(writeFunction(example.setup));
    trustCode(graph.find(mix)->codeKey());
    CHECK(graph.connect(start, 0, box, 0) && graph.connect(box, 0, rows, 0) && graph.connect(rows, 0, mix, 0) && graph.connect(mix, 0, add, 0)
          && graph.connect(key, 0, add, 1) && graph.connect(add, 0, view, 0));
    evaluate(graph);
    const NodeId group = makeGroup(graph, bench.placed, {box, rows, mix, add}, builtinNodes()).id;
    // Vòng sau bắt đầu từ kết quả của vòng trước.
    const NodeId in = endOf(graph, bench.placed, group, GroupRole::Inputs);
    const Link first = *graph.linkTo(box, 0);
    const NodeId previous = addInside(bench, group, "Previous Round");
    graph.find(previous)->setChoice(0, 3);
    graph.disconnect(box, 0);
    CHECK(graph.connect(in, first.fromPort, previous, 0) && graph.connect(previous, 0, box, 0) && graph.connect(add, 0, previous, 1));
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    out.setChoice(0, 1);
    out.setNumber(Rounds, 3);
    const NodeId test = bench.add("Diffusion Test");
    Node& node = *graph.find(test);
    node.setNumber(D::Group, group);
    node.setNumber(D::Input, first.fromPort);
    finishRepeats(graph, bench.placed);
    if (!node.error().empty())
        std::printf("%s\n", node.error().c_str());
    const auto result = dynamic_cast<GroupTestNode&>(node).result();
    CHECK(result != nullptr && result->diffusion != nullptr && node.status() == "Full diffusion after 2 rounds");
    if (result == nullptr || result->diffusion == nullptr)
        return;
    const Diffusion& diffusion = *result->diffusion;
    CHECK(diffusion.rounds.size() == 3 && diffusion.rounds[0].linked < 0.26 && diffusion.rounds[0].linked > 0.24);  // một cột
    CHECK(diffusion.rounds[1].linked == 1 && std::abs(diffusion.rounds[2].average - 0.5) < 0.01 && diffusion.rounds[2].weakestShare > 0.4);

    // Nhóm cắt theo khối thì không đo được.
    out.setChoice(0, 2);
    finishRepeats(graph, bench.placed);
    CHECK(!node.error().empty() && node.outputState(0) == OutputState::Waiting);
}

// Square: một byte active trong AES, sau 3 vòng mọi byte balanced, sau 4 vòng thì không.
void testIntegral()
{
    using I = IntegralTestNode;
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId start = bench.add("State"), key = bench.add("State"), box = bench.add("S-box"), rows = bench.add("Permutation"),
                 mix = bench.add("Function"), add = bench.add("XOR"), view = bench.add("Hex");
    for (const NodeId id : {start, key})
        graph.find(id)->setChoice(3, 1);
    graph.find(key)->setLocal(0, unhex("000102030405060708090a0b0c0d0e0f"));
    for (const FunctionExample& example : functionExamples())
        if (std::string(example.name) == "MixColumns")
            graph.find(mix)->setStored(writeFunction(example.setup));
    trustCode(graph.find(mix)->codeKey());
    CHECK(graph.connect(start, 0, box, 0) && graph.connect(box, 0, rows, 0) && graph.connect(rows, 0, mix, 0) && graph.connect(mix, 0, add, 0)
          && graph.connect(key, 0, add, 1) && graph.connect(add, 0, view, 0));
    evaluate(graph);
    const NodeId group = makeGroup(graph, bench.placed, {box, rows, mix, add}, builtinNodes()).id;
    const NodeId in = endOf(graph, bench.placed, group, GroupRole::Inputs);
    const Link first = *graph.linkTo(box, 0);
    const NodeId previous = addInside(bench, group, "Previous Round");
    graph.find(previous)->setChoice(0, 3);
    graph.disconnect(box, 0);
    CHECK(graph.connect(in, first.fromPort, previous, 0) && graph.connect(previous, 0, box, 0) && graph.connect(add, 0, previous, 1));
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    out.setChoice(0, 1);
    out.setNumber(Rounds, 4);

    Node& node = *graph.find(bench.add("Integral Test"));
    node.setNumber(I::Group, group);
    node.setNumber(I::Input, first.fromPort);
    finishRepeats(graph, bench.placed);
    const auto result = dynamic_cast<GroupTestNode&>(node).result();
    CHECK(node.error().empty() && result != nullptr && result->integral != nullptr);
    if (result == nullptr || result->integral == nullptr)
        return;
    const auto row = [&](std::size_t r) { return std::string(reinterpret_cast<const char*>(result->integral->rounds[r].data()), 16); };
    std::printf("%s", toString(node.outputValue(I::Report)).c_str());
    CHECK(result->integral->inputs == 256 && result->integral->rounds.size() == 4);
    CHECK(row(0) == "AAAACCCCCCCCCCCC" && row(1) == std::string(16, 'A') && row(2).find_first_not_of("AB") == std::string::npos);
    CHECK(row(3).find('?') != std::string::npos && toString(node.outputValue(I::LastBalanced)) == "3");
    CHECK(node.status() == "Every element balanced after round 3");
    CHECK(toString(node.outputValue(I::Report)).find("Each letter holds in 2 runs with other constants and keys, so a B by chance has probability 2^-16") != std::string::npos);

    // Phần tử 1 bit: 8 bit đầu active cũng là một byte active, nên mọi bit balanced sau 3 vòng.
    node.setChoice(0, 0);
    node.setLocal(I::Active, toBytes("0 1 2 3 4 5 6 7"));
    finishRepeats(graph, bench.placed);
    CHECK(node.error().empty() && node.status() == "Every element balanced after round 3");
    node.setChoice(0, 4);  // 5 bit: 128 bit không chia hết
    finishRepeats(graph, bench.placed);
    CHECK(node.error() == "\"s\" has 128 bits, not a whole number of elements of 5 bits");
    node.setChoice(0, 7);

    // Vị trí sai, quá nhiều bit active.
    const auto error = [&](const char* active) {
        node.setLocal(I::Active, toBytes(active));
        finishRepeats(graph, bench.placed);
        return node.error();
    };
    CHECK(error("16") == "Position 16 is outside 0 to 15: \"s\" has 16 elements of 8 bits" && error("1 x") == "\"x\" is not a position");
    CHECK(error("0, 0") == "Position 0 is used more than once" && error("0 1 2") == "At most 16 active bits, so at most 2 active elements of 8 bits");
    CHECK(error(" ") == "Type the active elements, such as 0 or 0 5 10 15");

    // PRESENT: 16 bản rõ khác nhau ở một nibble thì mọi bit balanced sau 3.5 vòng (Z'aba, Raddum, Henricksen, Dawson, FSE 2008).
    // Ở đây là sau vòng 4, vì nửa vòng còn lại chỉ có lớp bit, giữ nguyên tính balanced.
    PresentGroup present(5);
    Node& onPresent = *present.graph.find(present.bench.add("Integral Test"));
    onPresent.setNumber(I::Group, present.group);
    onPresent.setNumber(I::Input, present.plaintext);
    onPresent.setChoice(0, 0);
    onPresent.setLocal(I::Active, toBytes("0 1 2 3"));
    finishRepeats(present.graph, present.bench.placed);
    const auto bits = dynamic_cast<GroupTestNode&>(onPresent).result();
    CHECK(onPresent.error().empty() && bits != nullptr && bits->integral != nullptr);
    if (bits == nullptr || bits->integral == nullptr)
        return;
    const auto balanced = [&](std::size_t r) {
        const std::string kinds(reinterpret_cast<const char*>(bits->integral->rounds[r].data()), 64);
        return 64 - static_cast<int>(std::count(kinds.begin(), kinds.end(), '?'));
    };
    // Bit 63 là điểm bất động của lớp bit nên vài bit còn balanced sau vòng 5, nhưng không phải tất cả.
    CHECK(balanced(3) == 64 && balanced(4) < 64);
}

// MixColumnsSerial của LED, trên GF(2^4) với x^4 + x + 1.
const char* const ledMatrix = "4 1 2 2\n8 6 5 6\nB E A 9\n2 2 F B";

void testActiveSboxes()
{
    // AES: SubBytes, ShiftRows, MixColumns, AddRoundKey lặp 4 vòng. Wide trail: 1, 5, 9, 25 S-box hoạt động.
    using A = ActiveSboxesNode;
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId start = bench.add("State"), key = bench.add("State"), box = bench.add("S-box"), rows = bench.add("Permutation"),
                 mix = bench.add("Matrix"), add = bench.add("XOR"), view = bench.add("Hex");
    for (const NodeId id : {start, key})
        graph.find(id)->setChoice(3, 1);
    graph.find(key)->setLocal(0, unhex("000102030405060708090a0b0c0d0e0f"));
    CHECK(graph.connect(start, 0, box, 0) && graph.connect(box, 0, rows, 0) && graph.connect(rows, 0, mix, 0) && graph.connect(mix, 0, add, 0)
          && graph.connect(key, 0, add, 1) && graph.connect(add, 0, view, 0));
    evaluate(graph);
    const NodeId group = makeGroup(graph, bench.placed, {box, rows, mix, add}, builtinNodes()).id;
    const NodeId in = endOf(graph, bench.placed, group, GroupRole::Inputs);
    const Link first = *graph.linkTo(box, 0);
    const NodeId previous = addInside(bench, group, "Previous Round");
    graph.find(previous)->setChoice(0, 3);
    graph.disconnect(box, 0);
    CHECK(graph.connect(in, first.fromPort, previous, 0) && graph.connect(previous, 0, box, 0) && graph.connect(add, 0, previous, 1));
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    out.setChoice(0, 1);
    out.setNumber(Rounds, 4);

    Node& node = *graph.find(bench.add("Active S-boxes"));
    node.setNumber(A::Group, group);
    finishRepeats(graph, bench.placed);
    const std::string report = toString(node.outputValue(A::Report));
    std::printf("%s", report.c_str());
    CHECK(node.error().empty() && toString(node.outputValue(A::Active)) == "25");
    CHECK(report.find("\n    1             1") != std::string::npos && report.find("\n    2             5") != std::string::npos);
    CHECK(report.find("\n    3             9") != std::string::npos && report.find("2^-150") != std::string::npos);
    CHECK(node.status() == "At least 25 active S-boxes in 4 rounds, so a differential trail has p at most 2^-150, below 2^-128 from round 4");
    CHECK(report.find("Every differential trail has p below 2^-128 (the state size) from round 4") != std::string::npos);
    CHECK(report.find("Every linear trail has correlation squared below 2^-128 from round 4") != std::string::npos);

    // Bỏ MixColumns thì mỗi vòng chỉ cần 1 S-box hoạt động.
    graph.find(mix)->setBypassed(true);
    finishRepeats(graph, bench.placed);
    CHECK(node.error().empty() && toString(node.outputValue(A::Active)) == "4");
    graph.find(mix)->setBypassed(false);

    // S-box không khả nghịch thì số đếm không còn là chặn dưới.
    Bytes flat = aesSbox();
    flat[1] = flat[0];
    graph.find(box)->setLocal(1, flat);
    finishRepeats(graph, bench.placed);
    CHECK(node.error().find("is not invertible") != std::string::npos);
    graph.find(box)->setLocal(1, aesSbox());

    // ShiftRows dựng bằng Function cũng đọc được, vì node chỉ dời phần tử; MixColumns dựng bằng Function thì không.
    const auto function = [&](const char* name) {
        const NodeId id = addInside(bench, group, "Function");
        for (const FunctionExample& example : functionExamples())
            if (std::string(example.name) == name)
                graph.find(id)->setStored(writeFunction(example.setup));
        trustCode(graph.find(id)->codeKey());
        return id;
    };
    const NodeId shift = function("ShiftRows");
    graph.disconnect(rows, 0);
    graph.disconnect(mix, 0);
    CHECK(graph.connect(box, 0, shift, 0) && graph.connect(shift, 0, mix, 0));
    finishRepeats(graph, bench.placed);
    CHECK(node.error().empty() && toString(node.outputValue(A::Active)) == "25");
    const NodeId columns = function("MixColumns");
    graph.disconnect(add, 0);
    CHECK(graph.connect(mix, 0, columns, 0) && graph.connect(columns, 0, add, 0));
    graph.find(mix)->setBypassed(true);
    finishRepeats(graph, bench.placed);
    CHECK(node.error().find("does more than move whole elements") != std::string::npos);
    graph.disconnect(add, 0);
    graph.disconnect(shift, 0);
    CHECK(graph.connect(mix, 0, add, 0) && graph.connect(box, 0, rows, 0) && graph.connect(rows, 0, mix, 0));
    graph.find(mix)->setBypassed(false);
    finishRepeats(graph, bench.placed);
    CHECK(node.error().empty() && toString(node.outputValue(A::Active)) == "25");

    // Hoán vị bit thì chưa đọc được.
    graph.find(rows)->setChoice(0, 1);
    finishRepeats(graph, bench.placed);
    CHECK(node.error().find("moves bits") != std::string::npos);

    // Đếm theo bit: lớp không tuyến tính trên GF(2) thì báo lỗi kèm tên node.
    node.setChoice(ActiveSboxesNode::Count, ActiveSboxesNode::Bits);
    const NodeId nonlinear = function("S-box");
    graph.disconnect(rows, 0);
    CHECK(graph.connect(box, 0, nonlinear, 0) && graph.connect(nonlinear, 0, rows, 0));
    finishRepeats(graph, bench.placed);
    CHECK(node.error().find("is not linear over bits") != std::string::npos);
    graph.disconnect(rows, 0);
    CHECK(graph.connect(box, 0, rows, 0));
    node.setChoice(ActiveSboxesNode::Count, ActiveSboxesNode::WholeElements);

    // LED: S-box 4 bit, ShiftRows và MixColumnsSerial trên GF(2^4). Cũng 25 S-box hoạt động sau 4 vòng (bài báo LED).
    graph.find(rows)->setChoice(0, 0);
    for (const NodeId id : {start, key})
        graph.find(id)->setChoice(1, 1);
    graph.find(key)->setLocal(0, unhex("0123456789abcdef"));
    static_cast<TableNode&>(*graph.find(box)).usePreset(1);
    graph.find(mix)->setLocal(1, toBytes(ledMatrix));
    finishRepeats(graph, bench.placed);
    std::printf("LED: %s %s\n", node.error().c_str(), node.status().c_str());
    CHECK(node.error().empty() && toString(node.outputValue(A::Active)) == "25");
    CHECK(node.status().starts_with("At least 25 active S-boxes in 4 rounds, so a differential trail has p at most 2^-50"));
}

// Đếm theo từng bit, khớp số đã công bố: PRESENT (Bogdanov và cộng sự 2007), GIFT-64 (Banik và cộng sự 2017, bảng số S-box hoạt động).
void testActiveBits()
{
    using A = ActiveSboxesNode;
    const auto count = [](SpnGroup& spn) {
        Node& node = *spn.graph.find(spn.bench.add("Active S-boxes"));
        node.setNumber(A::Group, spn.group);
        node.setChoice(A::Count, A::Bits);
        const auto start = std::chrono::steady_clock::now();
        finishRepeats(spn.graph, spn.bench.placed);
        std::printf("%s (%.2f s)\n%s", node.error().c_str(), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(),
                    toString(node.outputValue(A::Report)).c_str());
        return &node;
    };
    const auto rows = [](const Node& node, const std::vector<std::pair<int, int>>& expected) {
        const std::string report = toString(node.outputValue(A::Report));
        bool all = node.error().empty();
        for (std::size_t r = 0; r < expected.size(); ++r) {
            char line[64];
            std::snprintf(line, sizeof line, "\n%5zu  %12d", r + 1, expected[r].first);
            const std::size_t at = report.find(line);
            all = all && at != std::string::npos;
            if (at != std::string::npos && expected[r].second > 0) {
                std::snprintf(line, sizeof line, "  %6d  ", expected[r].second);
                all = all && report.find(line, at) < report.find('\n', at + 1);
            }
        }
        return all;
    };
    PresentGroup present(5);
    const Node& onPresent = *count(present);
    // Tuyến tính: PRESENT có đường đi một S-box mỗi vòng (bit đơn sang bit đơn), nên số đếm tuyến tính là 1 mỗi vòng.
    CHECK(rows(onPresent, {{1, 1}, {2, 2}, {4, 3}, {6, 4}, {10, 5}}) && toString(onPresent.outputValue(A::Active)) == "10");
    CHECK(onPresent.status() == "At least 10 active S-boxes in 5 rounds, so a differential trail has p at most 2^-20");

    GiftGroup gift(6);
    const Node& onGift = *count(gift);
    CHECK(rows(onGift, {{1, 1}, {2, 2}, {3, 3}, {5, 5}, {7, 7}, {10, 9}}));

    // Hai lớp S-box trong một vòng thì chưa đọc được.
    const NodeId second = addInside(present.bench, present.group, "S-box");
    static_cast<TableNode&>(*present.graph.find(second)).usePreset(1);
    present.graph.disconnect(present.bits, 0);
    CHECK(present.graph.connect(present.box, 0, second, 0) && present.graph.connect(second, 0, present.bits, 0));
    finishRepeats(present.graph, present.bench.placed);
    CHECK(onPresent.error().find("are both S-box layers") != std::string::npos);
}

void testMatrix()
{
    // Phép nhân trên trường và các chỉ số của ma trận.
    CHECK(gfMultiply(0x57, 0x83, 8, 0x11B) == 0xC1 && gfMultiply(0x57, 0x13, 8, 0x11B) == 0xFE);  // FIPS 197, mục 4.2
    GfMatrix mix;
    CHECK(readMatrix("02 03 01 01\n01 02 03 01\n01 01 02 03\n03 01 01 02", 8, 0x11B, mix).empty() && mix.size == 4);
    const MatrixFacts facts = studyMatrix(mix);
    CHECK(facts.invertible && facts.differentialBranch == 5 && facts.linearBranch == 5 && facts.mds);
    GfMatrix inverse;
    CHECK(invertMatrix(mix, inverse).empty() && inverse.cells == (std::vector<unsigned>{14, 11, 13, 9, 9, 14, 11, 13, 13, 9, 14, 11, 11, 13, 9, 14}));
    GfMatrix one;
    CHECK(readMatrix("1 0 0\n0 1 0\n0 0 1", 1, 3, one).empty() && studyMatrix(one).differentialBranch == 2 && !studyMatrix(one).mds);
    GfMatrix bad;
    CHECK(readMatrix("1 1\n1 1", 4, 0x13, bad).empty() && !studyMatrix(bad).invertible && studyMatrix(bad).differentialBranch == 2);
    CHECK(readMatrix("02 03\n01", 8, 0x11B, bad) == "Row 2 has 1 elements, row 1 has 2" && readMatrix("1 2\n3 4\n5 6", 8, 0x11B, bad).find("square") != std::string::npos);
    CHECK(readMatrix("1g", 8, 0x11B, bad) == "\"1g\" is not a hex number" && readMatrix("10", 4, 0x13, bad) == "Row 1: 10 does not fit in 4 bits");
    CHECK(readMatrix("1", 8, 0x13, bad).find("degree 8") != std::string::npos);
    // LED: MixColumnsSerial trên GF(2^4) là MDS (Guo, Peyrin, Poschmann, Robshaw, CHES 2011).
    GfMatrix led;
    CHECK(readMatrix(ledMatrix, 4, 0x13, led).empty() && studyMatrix(led).invertible && studyMatrix(led).mds && studyMatrix(led).differentialBranch == 5);
    // Midori: ma trận nhị phân circ(0, 1, 1, 1) có số nhánh 4, không MDS (Banik và cộng sự, ASIACRYPT 2015).
    GfMatrix midori;
    CHECK(readMatrix("0 1 1 1\n1 0 1 1\n1 1 0 1\n1 1 1 0", 4, 0x13, midori).empty());
    const MatrixFacts almost = studyMatrix(midori);
    CHECK(almost.invertible && almost.differentialBranch == 4 && almost.linearBranch == 4 && !almost.mds);

    // Node: MixColumns trên state 4x4 xếp theo cột, FIPS 197 vòng 1.
    OnState s("Matrix");
    Node& node = s.node();
    s.source().setChoice(3, 1);
    s.source().setLocal(0, unhex("d4bf5d30e0b452aeb84111f11e2798e5"));
    CHECK(s.run() == "046681e5e0cb199a48f8d37a2806264c");
    node.setToggle(0, true);
    s.source().setLocal(0, unhex("046681e5e0cb199a48f8d37a2806264c"));
    CHECK(s.run() == "d4bf5d30e0b452aeb84111f11e2798e5" && node.label() == "Inverse Matrix");
    node.setToggle(0, false);
    CHECK(dynamic_cast<TableNode&>(node).facts().size() == 5 && dynamic_cast<TableNode&>(node).facts()[4].value == "yes");
    // Mảng một chiều 4 phần tử, và hình dạng không khớp.
    s.shape(2, 4, unhex("db135345"));
    CHECK(s.run() == "8e4da1bc");
    s.shape(2, 8, Bytes(8, 0));
    CHECK(s.run() == "A 4x4 matrix needs an array of 4 elements, this one is 8, 8 bit");
    s.shape(1, 4, unhex("1234"));  // 4 bit, đa thức x^4 + x + 1
    node.setLocal(2, toBytes("1"));
    CHECK(s.run().find("degree 4") != std::string::npos);
    node.setLocal(2, {});
    CHECK(s.run().size() == 4);
}

}  // namespace

void designTests()
{
    testVectorCells();
    testVectorCsv();
    testStateIntoGate();
    testInParallel();
    testGroupVectors();
    testCheckDecryption();
    testCheckDecryptionTag();
    testSboxTables();
    testSboxNode();
    testPermutation();
    testDiffusion();
    testAesDiffusion();
    testPresentDiffusion();
    testDifferential();
    testLinear();
    testLastRoundAttack();
    testIntegral();
    testActiveSboxes();
    testActiveBits();
    testMatrix();
}
