#include "common.h"

#include "core/code_trust.h"
#include "core/function_examples.h"
#include "core/matrix.h"
#include "core/sbox.h"
#include "core/state.h"
#include "core/table_node.h"
#include "core/test_vectors.h"
#include "project/group.h"
#include "project/test_runner.h"

// Công cụ của nhánh thiết kế: bảng test của nhóm, S-box, hoán vị, ma trận.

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

// MixColumnsSerial của LED, trên GF(2^4) với x^4 + x + 1.
const char* const ledMatrix = "4 1 2 2\n8 6 5 6\nB E A 9\n2 2 F B";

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
    testSboxTables();
    testSboxNode();
    testPermutation();
    testMatrix();
}
