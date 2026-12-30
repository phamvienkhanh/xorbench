#include "common.h"

#include <map>

#include "project/group.h"
#include "project/protocol.h"
#include "project/report.h"
#include "project/sequence.h"

namespace {

// Sơ đồ có vị trí: node là ô 200 x 100, khung Party theo kích thước của nó.
struct Scene : Bench {
    NodeId at(const std::string& name, float x, float y, NodeId group = 0)
    {
        const NodeId id = add(name, x);
        placed.back().y = y;
        placed.back().group = group;
        return id;
    }
    NodeId party(const std::string& name, float x, float y, int width = 600, int height = 600)
    {
        const NodeId id = at("Party", x, y);
        graph.find(id)->setName(name);
        graph.find(id)->setNumber(0, width);
        graph.find(id)->setNumber(1, height);
        return id;
    }
    void moveTo(NodeId id, float x, float y)
    {
        for (ProjectNode& p : placed)
            if (p.id == id) {
                p.x = x;
                p.y = y;
            }
    }
    Protocol check()
    {
        evaluate(graph);
        std::map<NodeId, NodeBox> boxes;
        for (const ProjectNode& p : placed) {
            const Node& node = *graph.find(p.id);
            const bool frame = node.body() == BodyKind::Note;
            boxes[p.id] = {p.x, p.y, frame ? static_cast<float>(*node.numbers()[0].value) : 200.0f,
                           frame ? static_cast<float>(*node.numbers()[1].value) : 100.0f};
        }
        return checkProtocol(graph, placed, boxes);
    }
};

using Names = std::set<std::string>;

void testFrames()
{
    Scene scene;
    const NodeId text = scene.at("Text", 10, 10);
    CHECK(scene.check() == Protocol{});  // không có node giao thức nào thì không có gì để xét
    const NodeId alice = scene.party("Alice", 0, 0);
    CHECK(scene.check().parties.at(text) == "Alice" && scene.check().frames.at(text) == alice);
    // Tâm của node quyết định, không phải góc.
    scene.moveTo(text, 499, 10);
    CHECK(scene.check().parties.contains(text));
    scene.moveTo(text, 501, 10);
    CHECK(!scene.check().parties.contains(text));
    scene.moveTo(text, -99, 10);
    CHECK(scene.check().parties.contains(text));
    // Hai khung chồng nhau: khung nhỏ hơn được tính, dù thêm trước hay sau.
    scene.moveTo(text, 10, 10);
    const NodeId inner = scene.party("Bob", 0, 0, 300, 300);
    CHECK(scene.check().parties.at(text) == "Bob" && scene.check().frames.at(text) == inner);
    scene.graph.find(inner)->setNumber(0, 700);
    scene.graph.find(inner)->setNumber(1, 700);
    CHECK(scene.check().parties.at(text) == "Alice");
    // Khung và ghi chú không thuộc bên nào. Khung không tên vẫn là một bên.
    CHECK(scene.check().parties.size() == 1);
    scene.graph.find(alice)->setName("");
    CHECK(scene.check().parties.at(text) == "Party");
}

void testWarnings()
{
    Scene scene;
    scene.party("Alice", 0, 0);
    scene.party("Bob", 1000, 0);
    const NodeId text = scene.at("Text", 10, 10);
    const NodeId hash = scene.at("Hash", 1010, 10);
    CHECK(scene.graph.connect(text, 0, hash, 0));
    Protocol found = scene.check();
    CHECK(found.warnings.size() == 1 && found.warnings[0].text == "Alice's data reaches Bob without Send");
    CHECK(found.warnings[0].node == hash && found.warningOf(*scene.graph.linkTo(hash, 0)) != nullptr && found.warningOf(hash) == nullptr);
    CHECK(!scene.graph.find(hash)->outputValue(0).empty());  // chỉ cảnh báo, vẫn tính

    // Đi vòng qua hai node ngoài khung thì vẫn bị báo, ở dây vào Bob.
    const NodeId hop = scene.at("Hex", 750, 10);
    const NodeId flip = scene.at("Flip Bits", 750, 200);
    CHECK(scene.graph.connect(text, 0, hop, 0) && scene.graph.connect(hop, 0, flip, 0) && scene.graph.connect(flip, 0, hash, 0));
    found = scene.check();
    CHECK(found.warnings.size() == 1 && found.warnings[0].link == *scene.graph.linkTo(hash, 0));

    // Gửi nhưng không nhận.
    const NodeId send = scene.at("Send", 300, 10);
    CHECK(scene.graph.connect(text, 0, send, 0) && scene.graph.connect(send, 0, hop, 0));
    found = scene.check();
    CHECK(found.warnings.size() == 1 && found.warnings[0].text == "Bob uses a message without Receive");
    CHECK(!found.peers.contains(send));

    // Gửi rồi nhận, có Flip Bits trên đường truyền.
    const NodeId receive = scene.at("Receive", 1010, 200);
    CHECK(scene.graph.connect(flip, 0, receive, 0) && scene.graph.connect(receive, 0, hash, 0));
    found = scene.check();
    CHECK(found.warnings.empty() && found.peers.at(send) == Names{"Bob"} && found.peers.at(receive) == Names{"Alice"});

    // Receive nhận dữ liệu chưa được gửi.
    CHECK(scene.graph.connect(text, 0, receive, 0));
    found = scene.check();
    CHECK(found.warnings.size() == 1 && found.warnings[0].node == receive && found.peers.empty());

    // Send, Receive ngoài khung.
    CHECK(scene.graph.connect(send, 0, receive, 0));
    scene.moveTo(send, 700, 10);
    found = scene.check();
    CHECK(found.warnings.size() == 1 && found.warningOf(send) != nullptr && found.warningOf(send)->text == "Put this node inside a Party");
    scene.moveTo(send, 300, 10);
    scene.moveTo(receive, 700, 10);
    found = scene.check();
    CHECK(found.warnings.size() == 1 && found.warningOf(receive) != nullptr);
}

void testAllowed()
{
    Scene scene;
    scene.party("Alice", 0, 0);
    scene.party("Bob", 1000, 0);
    const NodeId known = scene.at("Hex", 700, 0);  // khóa chia sẻ sẵn
    const NodeId a = scene.at("Hash", 10, 10);
    const NodeId b = scene.at("Hash", 1010, 10);
    const NodeId compare = scene.at("Compare", 700, 300);
    CHECK(scene.graph.connect(known, 0, a, 0) && scene.graph.connect(known, 0, b, 0));
    CHECK(scene.graph.connect(a, 0, compare, 0) && scene.graph.connect(b, 0, compare, 1));
    CHECK(scene.check().warnings.empty());

    // Khung thứ hai của Alice là cùng một bên.
    scene.party("Alice", 0, 1000);
    const NodeId later = scene.at("Hash", 10, 1010);
    CHECK(scene.graph.connect(a, 0, later, 0) && scene.check().warnings.empty());

    // Một Send tới nhiều Receive, dữ liệu của hai bên vào cùng một dây.
    scene.party("Carol", 2000, 0);
    const NodeId send = scene.at("Send", 300, 10);
    const NodeId first = scene.at("Receive", 1010, 200);
    const NodeId second = scene.at("Receive", 2010, 10);
    CHECK(scene.graph.connect(a, 0, send, 0) && scene.graph.connect(send, 0, first, 0) && scene.graph.connect(send, 0, second, 0));
    CHECK(scene.check().warnings.empty() && scene.check().peers.at(send) == (Names{"Bob", "Carol"}));
    const NodeId mixed = scene.at("Concat", 1700, 0);
    const NodeId hash = scene.at("Hash", 2010, 300);
    CHECK(scene.graph.connect(a, 0, mixed, 0) && scene.graph.connect(b, 0, mixed, 1) && scene.graph.connect(mixed, 0, hash, 0));
    CHECK(scene.check().warnings.size() == 1 && scene.check().warnings[0].text == "Alice, Bob's data reaches Carol without Send");
}

void testGroups()
{
    Scene scene;
    scene.party("Alice", 0, 0);
    scene.party("Bob", 1000, 0);
    const NodeId text = scene.at("Text", 10, 10);
    const NodeId hash = scene.at("Hash", 1010, 10);
    const NodeId other = scene.at("Hash", 1010, 200);
    CHECK(scene.graph.connect(text, 0, hash, 0) && scene.graph.connect(hash, 0, other, 0));
    // Nhóm nằm trong khung của Bob: dây vào nhóm bị báo như dây vào node.
    const NodeId shell = makeGroup(scene.graph, scene.placed, {hash, other}, builtinNodes()).id;
    scene.moveTo(shell, 1010, 10);
    Protocol found = scene.check();
    CHECK(found.parties.at(shell) == "Bob" && !found.parties.contains(hash));
    CHECK(found.warnings.size() == 1 && found.warnings[0].node == shell);
    const NodeId send = scene.at("Send", 300, 10);
    const NodeId receive = scene.at("Receive", 1010, 200);
    const Link into = *found.warnings[0].link;
    CHECK(scene.graph.connect(text, 0, send, 0) && scene.graph.connect(send, 0, receive, 0) && scene.graph.connect(receive, 0, into.to, into.toPort));
    CHECK(scene.check().warnings.empty());
    // Send bên trong một nhóm không có khung nào ở cùng cấp.
    const NodeId inside = scene.at("Send", 0, 0, shell);
    found = scene.check();
    CHECK(found.warnings.size() == 1 && found.warnings[0].node == inside);
}

void testData()
{
    Bench bench;
    const NodeId text = bench.add("Text");
    const NodeId hex = bench.add("Hex");
    const NodeId length = bench.add("Length");
    const NodeId compare = bench.add("Compare");
    const NodeId send = bench.add("Send");
    const NodeId receive = bench.add("Receive");
    Graph& graph = bench.graph;
    graph.find(text)->setLocal(0, toBytes("xin chào"));
    graph.find(hex)->setLocal(0, Bytes{0, 0xFF, 0x80});
    CHECK(graph.connect(send, 0, receive, 0));
    evaluate(graph);
    CHECK(graph.connect(text, 0, send, 0));
    evaluate(graph);
    const Node& got = *graph.find(receive);
    CHECK(got.outputValue(0) == toBytes("xin chào") && got.outputs()[0].type == ValueType::Text);
    CHECK(graph.connect(hex, 0, send, 0));
    evaluate(graph);
    CHECK(got.outputValue(0) == (Bytes{0, 0xFF, 0x80}) && got.outputs()[0].type == ValueType::Bytes);

    // Number và bool không nối được, kể cả qua một cổng logic chưa có kiểu.
    CHECK(length != 0 && !graph.canConnect(length, 0, send, 0) && !graph.canConnect(compare, 0, send, 0));
    CHECK(!graph.canConnect(length, 0, receive, 0) && !graph.canConnect(compare, 0, receive, 0));
    const NodeId gate = bench.add("XOR");
    CHECK(graph.connect(gate, 0, send, 0));
    evaluate(graph);
    CHECK(!graph.canConnect(length, 0, gate, 0) && graph.canConnect(text, 0, gate, 0));

    // Chưa nối thì node phía sau chờ. Send gõ dữ liệu ngay trên node được, và chọn được kiểu.
    graph.disconnect(receive, 0);
    graph.disconnect(send, 0);
    graph.find(send)->setLocal(0, toBytes("hi"));
    evaluate(graph);
    CHECK(got.outputState(0) == OutputState::Waiting);
    choose(*graph.find(send), "Text");
    CHECK(graph.connect(send, 0, receive, 0));
    evaluate(graph);
    CHECK(got.outputValue(0) == toBytes("hi") && got.outputs()[0].type == ValueType::Text);
}

void testSaving()
{
    Scene scene;
    const NodeId alice = scene.party("Alice", 0, 0);
    scene.party("Bob", 1000, 0);
    const NodeId text = scene.at("Text", 10, 10);
    const NodeId send = scene.at("Send", 300, 10);
    const NodeId receive = scene.at("Receive", 1010, 10);
    scene.graph.find(text)->setLocal(0, toBytes("hi"));
    CHECK(scene.graph.connect(text, 0, send, 0) && scene.graph.connect(send, 0, receive, 0));
    scene.record();
    const Protocol before = scene.check();
    CHECK(before.warnings.empty() && before.peers.size() == 2);

    scene.graph.find(alice)->setNumber(0, 200);
    scene.record();
    CHECK(scene.history.describe(2, builtinNodes()) == "Resize Alice");
    CHECK(scene.check().warnings.size() == 1);
    scene.undo();
    CHECK(scene.check() == before);
    for (ProjectNode& p : scene.placed)
        p.shape.flipped = p.id == receive;
    scene.record();
    CHECK(scene.history.describe(2, builtinNodes()) == "Flip the ports of Receive");
    CHECK(scene.check() == before);

    Project project;
    copyNodes(scene.graph, scene.placed, {alice, text, send, receive}, true, project.graph, project.nodes, 0, 0.0f, builtinNodes());
    const Project loaded = importProject(exportProject(project, builtinNodes()), builtinNodes());
    CHECK(loaded.graph.links().size() == 2);
    CHECK(std::any_of(loaded.graph.nodes().begin(), loaded.graph.nodes().end(), [](const auto& n) {
        return n.second->protocolRole() == ProtocolRole::Party && n.second->name() == "Alice" && n.second->numbers()[0].value == 600;
    }));

    // Report ghi bên của node và cảnh báo.
    CHECK(scene.graph.connect(text, 0, receive, 0));
    const std::string report = projectReport(scene.graph, scene.placed, {alice, text, send, receive}, "P",
                                             [&](NodeId id) { return scene.graph.find(id)->label(); }, scene.check());
    CHECK(report.find("- Party: Alice\n") != std::string::npos && report.find("- Party: Bob\n") != std::string::npos);
    CHECK(report.find("- Warning: Alice's data reaches Bob without Send\n") != std::string::npos);

    Graph graph;
    std::vector<std::string> names;
    for (int i = 0; i < 5; ++i) {
        Node& party = *graph.find(add<PartyNode>(graph));
        introduceParty(graph, party);
        names.push_back(party.name());
    }
    CHECK(names == (std::vector<std::string>{"Alice", "Bob", "Carol", "Dave", "Party 5"}));
}

void testSequence()
{
    Scene scene;
    scene.party("Bob", 1000, 0);
    scene.party("Alice", 0, 0);
    scene.party("Alice", 0, 2000);
    const NodeId a = scene.at("Text", 10, 10);
    const NodeId b = scene.at("Hex", 1010, 10);
    const NodeId sa = scene.at("Send", 300, 100);
    const NodeId sb = scene.at("Send", 1010, 200);
    const NodeId ra = scene.at("Receive", 10, 300);
    const NodeId rb = scene.at("Receive", 1300, 300);
    scene.graph.find(a)->setLocal(0, toBytes("hello"));
    CHECK(scene.graph.connect(a, 0, sa, 0) && scene.graph.connect(b, 0, sb, 0));
    CHECK(scene.graph.connect(sa, 0, rb, 0) && scene.graph.connect(sb, 0, ra, 0));
    const auto draw = [&](NodeId level = 0) { return makeSequence(scene.graph, scene.placed, scene.check(), level); };
    Sequence found = draw();
    CHECK(found.columns == (std::vector<std::string>{"Alice", "Bob"}));
    CHECK(found.arrows.size() == 2);
    const std::string output = scene.graph.find(a)->outputs()[0].shownName();
    CHECK(found.arrows[0] == (SequenceArrow{1, "Alice", "Bob", output, "", "", sa, 0, sa}));
    CHECK(found.arrows[1].number == 2 && found.arrows[1].from == "Bob" && found.arrows[1].to == "Alice" && found.arrows[1].node == sb);
    // Hai tin nhắn độc lập: dời Send lên cao hơn thì nó đi trước, cao bằng nhau thì lấy bên trái.
    scene.moveTo(sb, 1010, 50);
    CHECK(draw().arrows[0].node == sb && draw().arrows[0].number == 1);
    scene.moveTo(sb, 1010, 100);
    CHECK(draw().arrows[0].node == sa);

    // Send cần dữ liệu vừa nhận thì đi sau, dù nằm cao nhất.
    const NodeId hash = scene.at("Hash", 10, 450);
    const NodeId reply = scene.at("Send", 300, 0);
    CHECK(scene.graph.connect(ra, 0, hash, 0) && scene.graph.connect(hash, 0, reply, 0));
    scene.graph.find(reply)->setName("Answer");
    found = draw();
    CHECK(found.arrows.size() == 3 && found.arrows[2].node == reply && found.arrows[2].number == 3);
    CHECK(found.arrows[2].name == "Answer" && found.arrows[2].to.empty() && found.arrows[2].fault.empty());

    // Một Send tới hai Receive, một đường qua hai node ngoài khung.
    const NodeId flip = scene.at("Flip Bits", 750, 0);
    const NodeId patch = scene.at("Patch", 750, 200);
    const NodeId second = scene.at("Receive", 1300, 450);
    CHECK(scene.graph.connect(reply, 0, second, 0));
    CHECK(scene.graph.connect(sa, 0, flip, 0) && scene.graph.connect(flip, 0, patch, 0) && scene.graph.connect(patch, 0, rb, 0));
    scene.graph.find(patch)->setName("Mallory");
    const NodeId third = scene.at("Receive", 1010, 450);
    CHECK(scene.graph.connect(sa, 0, third, 0));
    found = draw();
    CHECK(found.arrows.size() == 4 && found.arrows[0].number == 1 && found.arrows[1].number == 1 && found.arrows[2].number == 2);
    const SequenceArrow& changed = found.arrows[0].via.empty() ? found.arrows[1] : found.arrows[0];
    CHECK(changed.via == scene.graph.find(flip)->label() + ", Mallory" && changed.source == patch && changed.node == sa);

    // Không gửi, và gửi mà không nhận: có mũi tên nhưng không có số.
    const NodeId wrong = scene.at("Hash", 1010, 520);
    CHECK(scene.graph.connect(a, 0, wrong, 0));
    found = draw();
    CHECK(found.arrows.size() == 5 && found.arrows[0].number == 0 && found.arrows[0].fault == "without Send");
    CHECK(found.arrows[0].name == scene.graph.find(wrong)->inputs()[0].shownName() && found.arrows[0].node == wrong && found.arrows[1].number == 1);
    CHECK(scene.graph.connect(reply, 0, wrong, 0));
    scene.graph.disconnect(second, 0);
    found = draw();
    CHECK(found.arrows.size() == 4 && found.arrows[3].fault == "without Receive" && found.arrows[3].name == "Answer" && found.arrows[3].number == 0);

    // Cấp khác không có gì.
    CHECK(draw(wrong) == Sequence{});
}

// Việc của Bob nằm trong một nhóm: khóa công khai ra khỏi nhóm không phụ thuộc khóa nhận vào nhóm đó.
void testSequenceGroup()
{
    Scene scene;
    scene.party("Alice", 0, 0);
    scene.party("Bob", 1000, 0);
    const NodeId alice = scene.at("Hex", 10, 10);
    const NodeId sa = scene.at("Send", 300, 200);
    const NodeId key = scene.at("Hex", 1010, 10);
    const NodeId hash = scene.at("Hash", 1010, 150);
    const NodeId mix = scene.at("Hash", 1010, 300);
    const NodeId sb = scene.at("Send", 1300, 100);
    const NodeId rb = scene.at("Receive", 1300, 250);
    const NodeId answer = scene.at("Send", 1300, 0);
    CHECK(scene.graph.connect(alice, 0, sa, 0) && scene.graph.connect(sa, 0, rb, 0) && scene.graph.connect(rb, 0, mix, 0));
    CHECK(scene.graph.connect(key, 0, hash, 0) && scene.graph.connect(hash, 0, sb, 0) && scene.graph.connect(mix, 0, answer, 0));
    const NodeId shell = makeGroup(scene.graph, scene.placed, {key, hash, mix}, builtinNodes()).id;
    scene.moveTo(shell, 1010, 100);
    const Sequence found = makeSequence(scene.graph, scene.placed, scene.check(), 0);
    CHECK(found.arrows.size() == 3);
    CHECK(found.arrows[0].node == sb && found.arrows[1].node == sa && found.arrows[2].node == answer);
}

}  // namespace

void protocolTests()
{
    testFrames();
    testWarnings();
    testAllowed();
    testGroups();
    testData();
    testSaving();
    testSequence();
    testSequenceGroup();
}
