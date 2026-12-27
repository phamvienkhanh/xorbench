#include "common.h"

#include <map>
#include <random>

#include "project/group.h"

namespace {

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
    const NodeId check = blocks.add("Test Data");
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
    const NodeId list = bench.add("Text"), decode = bench.add("Decode"), check = bench.add("Test Data"), view = bench.add("Text");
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
    const NodeId random = bench.add("Random Bytes");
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

}  // namespace

void repeatTests()
{
    testRoundSeries();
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
}
