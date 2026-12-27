#include "common.h"

#include "core/round.h"
#include "core/state.h"
#include "editor/state_edit.h"
#include "project/group.h"
#include "project/report.h"

namespace {

constexpr int sizes[] = {1, 4, 8, 16, 32, 64};

Bytes counting(std::size_t size)
{
    Bytes data(size);
    for (std::size_t i = 0; i < size; ++i)
        data[i] = static_cast<std::uint8_t>(i * 37 + 1);
    return data;
}

// Các lựa chọn của node State theo thứ tự: Shape, Element size, Byte order, Fill.
void setShape(Node& node, const StateShape& shape)
{
    node.setChoice(0, shape.matrix ? 1 : 0);
    node.setChoice(1, static_cast<int>(std::find(std::begin(sizes), std::end(sizes), shape.bits) - std::begin(sizes)));
    node.setChoice(2, shape.little ? 1 : 0);
    node.setChoice(3, shape.byColumns ? 1 : 0);
    if (shape.matrix) {
        node.setNumber(1, shape.rows);
        node.setNumber(2, shape.cols);
    } else {
        node.setNumber(0, shape.rows);
    }
}

void testStateValues()
{
    // Mọi cỡ, thứ tự byte và cách xếp: đọc từng phần tử rồi ghi lại thì ra đúng dữ liệu cũ.
    for (const int bits : sizes) {
        for (const bool little : {false, true}) {
            for (const StateShape& shape : {StateShape{false, 16, 1, bits, little, false}, StateShape{true, 4, 6, bits, little, false},
                                            StateShape{true, 4, 6, bits, little, true}}) {
                CHECK(shapeError(shape).empty());
                const Bytes data = counting(shape.bytes());
                const Bytes value = makeState(shape, data);
                CHECK(shapeOf(value) == shape && stateData(value) == data);
                Bytes copy(data.size());
                std::vector<bool> seen(static_cast<std::size_t>(shape.size()));
                for (int cell = 0; cell < shape.size(); ++cell) {
                    const int element = shape.elementOf(cell);
                    CHECK(!seen[static_cast<std::size_t>(element)]);
                    seen[static_cast<std::size_t>(element)] = true;
                    setStateElement(shape, copy, element, stateElement(shape, data, element));
                }
                CHECK(copy == data);
            }
        }
    }
    const Bytes data = unhex("0123456789abcdef");
    const auto text = [&](StateShape shape, int element) { return elementText(shape, data, element); };
    CHECK(text({false, 2, 1, 32, false, false}, 1) == "89ABCDEF" && text({false, 2, 1, 32, true, false}, 1) == "EFCDAB89");
    CHECK(text({false, 16, 1, 4, false, false}, 2) == "2" && text({false, 16, 1, 4, true, false}, 2) == "3");
    CHECK(text({false, 64, 1, 1, false, false}, 7) == "1" && text({false, 64, 1, 1, true, false}, 0) == "1");
    CHECK(text({false, 1, 1, 64, true, false}, 0) == "EFCDAB8967452301");
    // Xếp theo cột: phần tử thứ hai của dữ liệu là s[1][0].
    CHECK((StateShape{true, 4, 4, 8, false, true}.elementOf(4) == 1) && (StateShape{true, 4, 4, 8, false, false}.elementOf(4) == 4));

    CHECK(!shapeOf({}) && !shapeOf(toBytes("plain text here")) && stateData(toBytes("plain")).empty());
    Bytes cut = makeState({}, counting(16));
    cut.pop_back();
    CHECK(!shapeOf(cut));
    CHECK(!shapeError({true, 257, 1, 8, false, false}).empty() && !shapeError({true, 256, 17, 8, false, false}).empty());
    CHECK(!shapeError({false, 0, 1, 8, false, false}).empty() && !shapeError({false, 4097, 1, 8, false, false}).empty());
    CHECK(shapeError({false, 12, 1, 1, false, false}) == "12 elements of 1 bit do not fill whole bytes");
}

void testStateNode()
{
    Graph graph;
    const NodeId id = add<StateNode>(graph);
    Node& node = *graph.find(id);
    const auto shape = [&] { return shapeOf(node.outputValue(0)); };
    evaluate(graph);
    CHECK(shape() == StateShape{} && stateData(node.outputValue(0)) == Bytes(16) && node.label() == "State 4x4, 8 bit");

    // Gõ tay thì thiếu thêm 0, thừa bỏ.
    node.setLocal(0, {1, 2, 3});
    setShape(node, {false, 2, 1, 32, true, false});
    evaluate(graph);
    CHECK(stateData(node.outputValue(0)) == unhex("0102030000000000") && node.label() == "State 2, 32 bit" && !node.choices()[3].visible);
    node.setNumber(0, 0);
    evaluate(graph);
    CHECK(node.error() == "Length must be 1 to 4096" && node.outputValue(0).empty() && node.label() == "State");

    // Nối vào thì phải vừa đúng.
    const NodeId source = add<HexNode>(graph);
    graph.find(source)->setLocal(0, counting(16));
    CHECK(graph.connect(source, 0, id, 0));
    setShape(node, {true, 4, 4, 8, false, true});
    evaluate(graph);
    CHECK(node.error().empty() && stateData(node.outputValue(0)) == counting(16));
    node.setNumber(1, 5);
    evaluate(graph);
    CHECK(node.error() == "5x4, 8 bit needs 20 bytes, got 16 bytes" && node.outputValue(0).empty());
    node.setNumber(1, 4);

    // Chia lại hình dạng: các byte không đổi.
    const NodeId again = add<StateNode>(graph);
    setShape(*graph.find(again), {false, 128, 1, 1, false, false});
    CHECK(graph.connect(id, 0, again, 0));
    evaluate(graph);
    CHECK(shapeOf(graph.find(again)->outputValue(0))->size() == 128 && stateData(graph.find(again)->outputValue(0)) == counting(16));
}

void testStateWires()
{
    Graph graph;
    const NodeId a = add<StateNode>(graph), b = add<StateNode>(graph);
    const NodeId hexView = add<HexNode>(graph), hash = add<HashNode>(graph), gate = graph.add(std::make_unique<GateNode>(Gate::Xor));
    graph.find(a)->setLocal(0, counting(16));
    graph.find(b)->setLocal(0, Bytes(16, 0xFF));
    CHECK(graph.connect(a, 0, hexView, 0) && graph.connect(a, 0, hash, 0) && graph.connect(a, 0, gate, 0) && graph.connect(b, 0, gate, 1));
    evaluate(graph);
    CHECK(graph.find(hexView)->outputValue(0) == counting(16));
    CHECK(graph.find(hash)->outputValue(0) == run(std::make_unique<HashNode>(), {counting(16)}).out[0]);
    Node& mixed = *graph.find(gate);
    Bytes flipped = counting(16);
    for (std::uint8_t& byte : flipped)
        byte ^= 0xFF;
    CHECK(mixed.outputs()[0].type == ValueType::State && mixed.outputValue(0) == makeState({}, flipped));

    // Khác hình dạng, khác cách xếp, khác độ dài.
    setShape(*graph.find(b), {false, 16, 1, 8, false, false});
    evaluate(graph);
    CHECK(mixed.error() == "Shapes differ: a = 4x4, 8 bit, b = 16, 8 bit");
    setShape(*graph.find(b), {true, 4, 4, 8, false, true});
    evaluate(graph);
    CHECK(mixed.error() == "Shapes differ: a = 4x4, 8 bit, b = 4x4, 8 bit in another order");
    // State với bytes dài bằng nhau.
    const NodeId key = add<HexNode>(graph);
    graph.find(key)->setLocal(0, Bytes(16, 0xFF));
    graph.disconnect(gate, 1);
    CHECK(graph.connect(key, 0, gate, 1));
    evaluate(graph);
    CHECK(mixed.error().empty() && mixed.outputValue(0) == makeState({}, flipped));
    graph.find(key)->setLocal(0, Bytes(15, 0xFF));
    evaluate(graph);
    CHECK(mixed.error() == "Lengths differ: a = 16 bytes, b = 15 bytes");
    // Bỏ state ra thì cổng trở lại nhận bytes.
    graph.disconnect(gate, 0);
    evaluate(graph);
    CHECK(mixed.outputs()[0].type != ValueType::State);

    // Bytes không vào port State, State không vào port số.
    const NodeId math = add<MathNode>(graph);
    CHECK(!graph.canConnect(a, 0, math, 0));
}

void testStateRounds()
{
    // Mỗi vòng XOR state với một khóa: ba vòng bằng một vòng, hai vòng thì về như cũ.
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const NodeId start = bench.add("State"), gate = bench.add("XOR"), view = bench.add("Hex"), key = bench.add("Hex");
    graph.find(start)->setLocal(0, counting(16));
    graph.find(key)->setLocal(0, Bytes(16, 0x5A));
    CHECK(graph.connect(start, 0, gate, 0) && graph.connect(key, 0, gate, 1) && graph.connect(gate, 0, view, 0));
    const NodeId group = makeGroup(graph, bench.placed, {gate, key}, types).id;
    const NodeId inId = endOf(graph, bench.placed, group, GroupRole::Inputs), outId = endOf(graph, bench.placed, group, GroupRole::Outputs);
    finishRepeats(graph, bench.placed);
    CHECK(graph.find(outId)->outputs()[0].type == ValueType::State);
    Bytes once = counting(16);
    for (std::uint8_t& byte : once)
        byte ^= 0x5A;
    CHECK(graph.find(view)->outputValue(0) == once);

    const NodeId previous = addInside(bench, group, "Previous Round");
    choose(*graph.find(previous), "State");
    evaluateGroups(graph, bench.placed, types);
    CHECK(!graph.find(previous)->status().empty() && graph.find(previous)->error().empty());  // cần nối start
    graph.disconnect(gate, 0);
    CHECK(graph.connect(inId, 0, previous, 0) && graph.connect(previous, 0, gate, 0) && graph.connect(gate, 0, previous, 1));
    Node& out = *graph.find(outId);
    out.setChoice(0, 1);
    for (const int rounds : {2, 3}) {
        out.setNumber(0, rounds);
        finishRepeats(graph, bench.placed);
        CHECK(graph.find(view)->outputValue(0) == (rounds == 2 ? counting(16) : once));
    }

    // Lưu, nạp giữ nguyên cả hình dạng.
    Project project;
    copyNodes(graph, bench.placed, {start, group, view}, true, project.graph, project.nodes, 0, 0, types);
    Project loaded = importProject(exportProject(project, types), types);
    finishRepeats(loaded.graph, loaded.nodes);
    bool found = false;
    for (const auto& [id, node] : loaded.graph.nodes())
        found = found || (node->title() == "Hex" && node->outputValue(0) == once);
    CHECK(found);
}

void testStateHistory()
{
    Bench bench;
    const NodeId id = bench.add("State");
    const auto node = [&]() -> Node& { return *bench.graph.find(id); };
    node().setLocal(0, counting(16));
    bench.record();
    setShape(node(), {false, 4, 1, 32, true, false});
    bench.record();
    const Bytes after = node().outputValue(0);
    bench.undo();
    CHECK(node().outputValue(0) == makeState({}, counting(16)));
    bench.redo();
    CHECK(node().outputValue(0) == after && shapeOf(after) == (StateShape{false, 4, 1, 32, true, false}));

    // Báo cáo chỉ ghi kích thước của dạng đang chọn.
    const auto report = [&] { return projectReport(bench.graph, bench.placed, {id}, "P", [](NodeId) { return std::string("State"); }); };
    CHECK(report().find("Length: 4") != std::string::npos && report().find("Rows") == std::string::npos);
    bench.undo();
    CHECK(report().find("Length") == std::string::npos && report().find("Columns: 4") != std::string::npos);
}

void testStateTyping()
{
    const StateShape words{true, 2, 2, 16, true, true};
    Bytes data(words.bytes());
    HexCursor cursor{0, -1};
    for (const char c : std::string("1234AB"))
        CHECK(typeState(words, data, cursor, static_cast<unsigned char>(c)));
    CHECK(stateText(words, data, 2) == "1234 AB00\n0000 0000" && cursor.index == 1 && cursor.nibble == 2);
    CHECK(stateElement(words, data, 2) == 0xAB00);  // ô thứ hai trong hàng là phần tử thứ ba khi xếp theo cột
    CHECK(backspaceState(words, data, cursor) && stateText(words, data, 2) == "1234 A000\n0000 0000");
    CHECK(!typeState(words, data, cursor, 'g'));

    // Chép rồi dán lại ra đúng như cũ; số ngắn được thêm 0; ký tự lạ thì không đổi gì.
    const std::string copied = stateText(words, data, 2);
    Bytes other(words.bytes(), 0xFF);
    cursor = {0, -1};
    CHECK(pasteState(words, other, cursor, copied) && other == data && cursor.index == 4);
    CHECK(!typeState(words, other, cursor, '1'));
    cursor = {0, -1};
    CHECK(pasteState(words, other, cursor, "[0x1, 2, 0x3, 4]") && stateText(words, other, 2) == "0001 0002\n0003 0004");
    cursor = {0, -1};
    CHECK(!pasteState(words, other, cursor, "1 zz") && stateText(words, other, 2) == "0001 0002\n0003 0004" && cursor.index == 0);

    const StateShape flags{false, 8, 1, 1, false, false};
    Bytes byte(1);
    cursor = {0, -1};
    CHECK(pasteState(flags, byte, cursor, "10110001") && byte[0] == 0xB1);
    cursor = {0, -1};
    CHECK(!typeState(flags, byte, cursor, '2') && !pasteState(flags, byte, cursor, "12"));
}

}  // namespace

void stateTests()
{
    testStateValues();
    testStateNode();
    testStateWires();
    testStateRounds();
    testStateHistory();
    testStateTyping();
}
