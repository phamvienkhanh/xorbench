#include "common.h"

#include "core/state.h"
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

}  // namespace

void designTests()
{
    testVectorCells();
    testVectorCsv();
    testStateIntoGate();
    testInParallel();
    testGroupVectors();
}
