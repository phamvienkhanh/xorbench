#include "common.h"

#include <set>

#include "project/group.h"

namespace {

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
    const NodeId random = bench.add("Random Bytes", 5);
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
    CHECK(bench.graph.nodes().size() == 3 && bench.graph.find(1)->title() == "Random Bytes");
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

}  // namespace

void historyTests()
{
    testHistory();
    testHistoryList();
    testHistoryDelete();
    testHistorySaved();
    testHistoryLimit();
    testHistoryAutoWrite();
}
