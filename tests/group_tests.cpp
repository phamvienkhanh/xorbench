#include "common.h"

#include <map>
#include <random>
#include <set>

#include <nlohmann/json.hpp>

#include "project/group.h"
#include "project/library.h"
#include "project/samples.h"

namespace {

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
    const NodeId flag = bench.add("Test Data");
    bench.placed.back().group = inner;
    CHECK(graph.connect(flag, 0, out, 0) && graph.connect(out, 0, wait, 0));
    evaluate(graph);
    const NodeId random = bench.add("Random Bytes");
    CHECK(graph.connect(random, 0, out, 0));
    evaluate(graph);
    CHECK(graph.find(out)->outputs()[0].type == ValueType::Bytes && graph.linkTo(wait, 0) == nullptr);
    for (int i = 0; i < 15; ++i)
        CHECK(addPort(*graph.find(out)));
    CHECK(!addPort(*graph.find(out)));
}

// Gom nhóm ngẫu nhiên không được làm đổi kết quả của node nào; tách ra thì dây trở lại như cũ.
void testGroupRandom()
{
    const auto& types = builtinNodes();
    const char* names[] = {"Text", "Hex", "Hash", "Concat", "Branch", "Compare", "Select", "Slice", "AND", "Test Data",
                           "Number to Bytes", "Bytes to Number", "XOR", "Unpack", "NOT", "OR", "Shift / Rotate", "AND", "Find Pattern", "Strings", "Detect Format", "Randomness Test"};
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

// Chạy các node cần bấm nút từ khung nhóm, theo đúng thứ tự và chờ việc chạy nền.
void testGroupActions()
{
    Bench bench;
    Graph& graph = bench.graph;
    const std::filesystem::path file = tempDir() / "group-key.pem";
    // Thêm Write File trước để id không tình cờ trùng với thứ tự cần chạy.
    const NodeId write = bench.add("Write File");
    const NodeId keygen = bench.add("RSA Keygen");
    const NodeId random = bench.add("Random Bytes");
    const NodeId hash = bench.add("Hash");
    const NodeId alone = bench.add("Random Bytes");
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

}  // namespace

void groupTests()
{
    testLinkAcrossGroups();
    testGroup();
    testGroupTypes();
    testGroupRandom();
    testGroupFiles();
    testCopyAutoWrite();
    testLibrary();
    testGroupActions();
}
