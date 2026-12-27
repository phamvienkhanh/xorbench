#include "common.h"

#include <bit>
#include <random>

#include "core/round.h"
#include "project/group.h"

namespace {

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

}  // namespace

void logicTests()
{
    testXor();
    testCompare();
    testBool();
    testBranch();
    testSelect();
    testBranchWriteFile();
    testCheck();
    testGates();
    testGateTypes();
    testMath();
    testShift();
}
