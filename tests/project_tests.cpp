#include "common.h"

#include <map>
#include <numeric>
#include <set>
#include <csignal>

#include <sys/wait.h>
#include <nlohmann/json.hpp>

#include "project/drafts.h"
#include "project/report.h"
#include "project/samples.h"
#include "project/settings.h"

namespace {

void testLooksLikeProject()
{
    const fs::path file = tempDir() / "maybe_project";
    writeFile(file, exportProject(Project{}, builtinNodes()));
    CHECK(looksLikeProject(file));
    writeFile(file, "{\"format\": \"other\"}");
    CHECK(!looksLikeProject(file));
    writeFile(file, "about \"format\" and \"xorbench\"");
    CHECK(!looksLikeProject(file));
    writeFile(file, "");
    CHECK(!looksLikeProject(file) && !looksLikeProject(tempDir()) && !looksLikeProject(tempDir() / "missing"));
}

void testProject()
{
    const auto& types = builtinNodes();
    const fs::path out = tempDir() / "project_out.bin";
    Project project;
    const auto place = [&](const std::string& name, float x, float y) {
        const int type = typeNamed(name);
        const NodeId id = project.graph.add(types[type].make());
        project.nodes.push_back({id, type, x, y});
        return id;
    };
    const NodeId gone = place("Hex", 0, 0);
    const NodeId writer = place("Write File", 300, -20.5f);
    const NodeId xorId = place("XOR", 100, 50);
    const NodeId text = place("Text", -10, 5);
    project.graph.remove(gone);  // id không liên tục
    project.nodes.erase(project.nodes.begin());
    project.panX = 12.5f;
    project.zoom = 1.5f;
    project.graph.find(text)->setLocal(0, toBytes("chữ \"A\"\n"));
    project.graph.find(xorId)->setLocal(1, {0x00, 0xff, 0x10});
    project.graph.find(xorId)->setToggle(0, true);
    const Bytes oddPath = {'/', 0xff, 'x'};  // tên file không phải UTF-8
    project.graph.find(writer)->setLocal(1, oddPath);
    project.graph.find(writer)->setToggle(0, true);
    CHECK(project.graph.connect(text, 0, xorId, 0));
    CHECK(project.graph.connect(xorId, 0, writer, 0));

    const std::string saved = exportProject(project, types);
    Project loaded = importProject(saved, types);
    CHECK(loaded.nodes.size() == 3);
    CHECK(loaded.panX == 12.5f);
    CHECK(loaded.zoom == 1.5f);
    const auto zoomOf = [&](const std::string& field) {
        std::string content = saved;
        const std::string current = "\"zoom\": 1.5";
        content.replace(content.find(current), current.size(), field);
        return importProject(content, types).zoom;
    };
    CHECK(zoomOf("\"other\": 0") == 1.0f);  // file cũ chưa có zoom
    CHECK(zoomOf("\"zoom\": 1e300") == maxZoom);
    CHECK(zoomOf("\"zoom\": 0") == minZoom);
    CHECK(loaded.nodes[0].type == 1 && loaded.nodes[0].x == 300 && loaded.nodes[0].y == -20.5f);
    Node& writer2 = *loaded.graph.find(loaded.nodes[0].id);
    Node& xor2 = *loaded.graph.find(loaded.nodes[1].id);
    CHECK(writer2.inputs()[1].local == oddPath);
    CHECK(!writer2.toggles()[0].on);  // Auto write bị tắt
    CHECK(xor2.toggles()[0].on);
    CHECK((xor2.inputs()[1].local == Bytes{0x00, 0xff, 0x10}));
    CHECK(loaded.graph.links().size() == 2);
    evaluate(project.graph);
    evaluate(loaded.graph);
    CHECK(xor2.outputValue(0).size() == 3);
    CHECK(xor2.outputValue(0) == project.graph.find(xorId)->outputValue(0));

    // Import không được tự ghi file, kể cả khi project lưu lúc Auto write đang bật.
    project.graph.find(writer)->setLocal(1, toBytes(out.string()));
    Project again = importProject(exportProject(project, types), types);
    evaluate(again.graph);
    CHECK(!fs::exists(out));

    const auto rejects = [&](std::string content, const std::string& from, const std::string& to) {
        if (!from.empty()) {
            const auto at = content.find(from);
            CHECK(at != std::string::npos);
            content.replace(at, from.size(), to);
        }
        try {
            importProject(content, types);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    CHECK(!rejects(saved, "", ""));

    // Cách hiện dây đi theo project; file cũ không có, giá trị lạ thì bỏ qua.
    CHECK(!loaded.wires);
    project.wires = WireSettings{WireStyle::Stepped, FlowMode::Always};
    const std::string withWires = exportProject(project, types);
    CHECK(importProject(withWires, types).wires == project.wires);
    std::string unknown = withWires;
    unknown.replace(unknown.find("\"wire\": 3"), 9, "\"wire\": 9");
    CHECK(!importProject(unknown, types).wires);
    CHECK(rejects(withWires, "\"wire\": 3", "\"wire\": \"x\""));
    CHECK(rejects("", "", ""));
    CHECK(rejects("[]", "", ""));
    CHECK(rejects("{}", "", ""));
    CHECK(rejects(saved.substr(0, saved.size() / 2), "", ""));
    CHECK(rejects(saved, "\"version\": 1", "\"version\": 2"));
    CHECK(rejects(saved, "\"XOR\"", "\"Nope\""));
    CHECK(rejects(saved, "00ff10", "00fg10"));
    CHECK(rejects(saved, "00ff10", "00ff1"));
    CHECK(rejects(saved, "300.0", "1e300"));
    CHECK(rejects(saved, "\"output\": \"text\"", "\"output\": \"nope\""));
    CHECK(rejects(saved, "\"from\": " + std::to_string(text), "\"from\": 99"));
    CHECK(rejects(saved, "\"from\": " + std::to_string(text), "\"from\": \"x\""));
}

// Project lưu khi còn node Logic, và khi Math còn AND, OR, XOR, dịch bit.
// Lưu rồi nạp lại luồng rẽ nhánh, kể cả dây ở nhánh false và port ẩn hiện theo lựa chọn.
void testProjectBranch()
{
    const auto& types = builtinNodes();
    Project project;
    const auto place = [&](const char* name) {
        for (int i = 0; i < static_cast<int>(types.size()); ++i)
            if (types[i].name == name) {
                const NodeId id = project.graph.add(types[i].make());
                project.nodes.push_back({id, i, 0, 0});
                return id;
            }
        return 0;
    };
    const NodeId check = place("Test Data");
    const NodeId logic = place("NOT");
    const NodeId branch = place("Branch");
    const NodeId view = place("Hex");
    project.graph.find(check)->setChoice(1, 1);
    project.graph.find(check)->setChoice(0, 4);
    project.graph.find(check)->setLocal(0, toBytes("hello"));
    project.graph.find(check)->setLocal(2, toBytes("3"));
    project.graph.find(branch)->setLocal(1, {9});
    CHECK(project.graph.connect(check, 0, logic, 0));
    CHECK(project.graph.connect(logic, 0, branch, 0));
    CHECK(project.graph.connect(branch, 1, view, 0));

    Project loaded = importProject(exportProject(project, types), types);
    evaluate(loaded.graph);
    CHECK(loaded.graph.links().size() == 3);
    CHECK((loaded.graph.find(loaded.nodes[3].id)->outputValue(0) == Bytes{9}));
}

void testReport()
{
    Bench bench;
    const auto title = [&](NodeId id) {
        const Node& node = *bench.graph.nodes().at(id);
        return node.name().empty() ? node.label() : node.name();
    };
    std::vector<ProjectNode> placed;
    const auto make = [&](const char* type) {
        const NodeId id = bench.add(type);
        placed.push_back({id, 0, 0, 0});
        return id;
    };
    const NodeId hash = make("Hash");
    const NodeId text = make("Text");
    const NodeId note = make("Note");
    const NodeId key = make("Hex");
    const NodeId slice = make("Slice");
    bench.graph.find(text)->setName("Message");
    bench.graph.find(text)->setLocal(0, toBytes("a`b\nc"));
    bench.graph.find(note)->setName("first\nsecond");
    bench.graph.find(key)->setLocal(0, Bytes(100, 0xAB));
    CHECK(bench.graph.connect(text, 0, hash, 0) && bench.graph.connect(key, 0, slice, 0));
    finishJobs(bench.graph);
    const std::string all = projectReport(bench.graph, placed, {hash, text, note, key, slice}, "My project", title);
    CHECK(all.starts_with("# My project\n\n> first\n> second\n\n## 1. Message\n\n- Node: Text\n"));
    CHECK(all.find("- Input text: `` a`b\\nc ``\n") != std::string::npos);
    CHECK(all.find("## 2. SHA-256\n\n- Algorithm: SHA-256\n") != std::string::npos);
    CHECK(all.find("- Input data: text of 1. Message\n") != std::string::npos);
    CHECK(all.find("(32 bytes)\n") != std::string::npos);
    std::string start;
    for (int i = 0; i < 64; ++i)
        start += "ab";
    CHECK(all.find("- Input data: `" + start + "...` (100 bytes)\n") != std::string::npos);
    // Chỉ một phần: node phía trước không được ghi thì vẫn có tên.
    const std::string part = projectReport(bench.graph, placed, {hash}, "P", title);
    CHECK(part.starts_with("# P\n\n## 1. SHA-256\n") && part.find("- Input data: text of Message\n") != std::string::npos);
    CHECK(part.find("## 2.") == std::string::npos);
    // Mọi project mẫu, có nhóm lồng và nhóm lặp, đều ghi được và nhóm có đủ tên.
    for (const Sample& sample : samples()) {
        const Project project = openSample(sample, builtinNodes());
        std::set<NodeId> ids;
        for (const ProjectNode& p : project.nodes)
            ids.insert(p.id);
        const std::string report = projectReport(project.graph, project.nodes, ids, sample.name, [&](NodeId id) {
            const Node& node = *project.graph.nodes().at(id);
            return node.name().empty() ? node.label() : node.name();
        });
        CHECK(isUtf8(toBytes(report)) && report.starts_with("# " + sample.name + "\n\n> "));
        const bool grouped = std::any_of(project.nodes.begin(), project.nodes.end(), [](const ProjectNode& p) { return p.group != 0; });
        CHECK(grouped == (report.find(" / ") != std::string::npos));
        CHECK(grouped == (report.find("the group's input ") != std::string::npos));
        // Dữ liệu luôn lấy từ một mục đứng trước, trừ khi lấy từ vòng lặp trước.
        if (sample.name == "Find a PIN") {
            CHECK(report.find("## 3. Find the PIN\n\n- Repeat: N times\n") != std::string::npos
                  && report.find("\n- rounds: 10000\n- Input hash: hash of 2. ") != std::string::npos);
            CHECK(report.find("pin of 3. Find the PIN\n") > report.find("## 8. "));
        }
    }
}

// Mọi project mẫu mở được, chạy không lỗi và cho đúng kết quả mà ghi chú trong đó nói.
// File app đã lưu thì phải mở lại được, kể cả khi node bị đẩy đi rất xa.
void testManyPaths()
{
    // Mỗi node nhận cả hai input từ node trước: số đường đi gấp đôi sau mỗi node, nên không được đi hết từng đường.
    for (const char* name : {"XOR", "Concat"}) {
        Bench bench;
        Graph& graph = bench.graph;
        const NodeId text = bench.add("Text");
        graph.find(text)->setLocal(0, toBytes("a"));
        std::vector<NodeId> chain;
        for (int i = 0; i < 60; ++i) {
            chain.push_back(bench.add(name));
            // Concat nhân đôi dữ liệu sau mỗi node, nên chỉ xét việc nối dây.
            for (int port = 0; i > 0 && port < 2; ++port)
                CHECK(graph.connect(chain[static_cast<std::size_t>(i) - 1], 0, chain.back(), port));
        }
        CHECK(!graph.canConnect(chain.back(), 0, chain.front(), 0) && graph.connect(text, 0, chain.front(), 0));
        CHECK(graph.links().size() == 119);
    }
}

// Byte không phải UTF-8 trong layout hay tên không được làm hỏng việc lưu project.
void testBrokenTextSaved()
{
    const auto& types = builtinNodes();
    Project project;
    for (const char* name : {"Unpack", "Pack"}) {
        const NodeId id = project.graph.add(types[typeNamed(name)].make());
        project.nodes.push_back({id, typeNamed(name), 0, 0});
        Node& node = *project.graph.find(id);
        const int layout = name[0] == 'U' ? 1 : 0;
        CHECK(node.inputs()[layout].name == "layout");
        node.setLocal(layout, toBytes("ab\xff: 1\nrest: *"));
        evaluate(project.graph);
        CHECK(node.error() == "Layout is not valid UTF-8 text");
    }
    project.graph.find(project.nodes[0].id)->setName("x\xff");
    CHECK(isUtf8(toBytes(exportProject(project, types))));
}

void testFarNodesSaved()
{
    const auto& types = builtinNodes();
    Project project;
    const NodeId id = project.graph.add(types[typeNamed("Text")].make());
    project.nodes = {{id, typeNamed("Text"), -5e6f, 1e6f}};
    project.panX = 3e7f;
    const Project loaded = importProject(exportProject(project, types), types);
    CHECK(loaded.nodes[0].x == -999'999 && loaded.nodes[0].y == 999'999 && loaded.panX == 999'999);
}

void testWatchedSaved()
{
    const auto& types = builtinNodes();
    Project project;
    const NodeId first = project.graph.add(types[typeNamed("Text")].make());
    const NodeId hash = project.graph.add(types[typeNamed("Hash")].make());
    project.graph.remove(first);  // id trong file khác id sau khi nạp
    project.nodes = {{hash, typeNamed("Hash"), 0, 0}};
    CHECK(importProject(exportProject(project, types), types).watched.empty());
    project.watched = {{hash, 0}};
    nlohmann::json root = nlohmann::json::parse(exportProject(project, types));
    const Project loaded = importProject(root.dump(), types);
    CHECK(loaded.watched.size() == 1 && loaded.watched[0].node == loaded.nodes[0].id && loaded.watched[0].port == 0);
    const auto rejected = [&](int node, int port) {
        root["watched"][0] = {{"node", node}, {"port", port}};
        try {
            importProject(root.dump(), types);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    CHECK(rejected(hash, -1) && rejected(99, 0) && !rejected(hash, 0));
}

void testMarks()
{
    const std::vector<Mark> marks = {{4, 8, "iv"}, {0, 2, "magic"}, {5, 2, "inner"}};
    CHECK(markAt(marks, 0) == 1 && markAt(marks, 2) == -1 && markAt(marks, 4) == 0 && markAt(marks, 5) == 2 && markAt(marks, 12) == -1);
    CHECK(markAt({}, 0) == -1);

    const auto fails = [](const std::vector<Mark>& bad, std::size_t total) {
        const MarkLayout result = layoutOf(bad, total);
        return !result.error.empty() && result.text.empty();
    };
    const std::vector<Mark> longer = {{0, 21, "all"}};
    const std::vector<Mark> far = {{30, 1, "far"}};
    CHECK(fails({}, 10) && fails(marks, 20) && fails(longer, 20) && fails(far, 20));
    const MarkLayout layout = layoutOf({{4, 8, "iv"}, {0, 2, " magic "}, {14, 1, "iv"}, {15, 2, ""}}, 20);
    CHECK(layout.error.empty() && layout.text == "magic: 2\ngap: 2\niv: 8\ngap 2: 2\niv 2: 1\nmark: 2\nrest: *\n");
    CHECK(layoutOf({{0, 20, "all"}}, 20).text == "all: 20\n");
    std::vector<Mark> many;
    for (std::size_t i = 0; i < 16; ++i)
        many.push_back({i, 1, "m"});
    CHECK(!fails(many, 16) && fails(many, 17));

    // Unpack hiểu được layout này, và ghép lại đủ dữ liệu.
    Graph graph;
    const NodeId id = graph.add(builtinNodes()[typeNamed("Unpack")].make());
    Node& unpack = *graph.find(id);
    Bytes data(20);
    std::iota(data.begin(), data.end(), std::uint8_t{0});
    unpack.setLocal(0, data);
    unpack.setLocal(1, toBytes(layout.text));
    evaluate(graph);
    Bytes joined;
    for (int i = 0; i < 7; ++i)
        joined.insert(joined.end(), unpack.outputValue(i).begin(), unpack.outputValue(i).end());
    CHECK(unpack.error().empty() && joined == data && unpack.outputValue(2) == Bytes(data.begin() + 4, data.begin() + 12));

    const auto& types = builtinNodes();
    Project project;
    const NodeId first = project.graph.add(types[typeNamed("Text")].make());
    const NodeId hash = project.graph.add(types[typeNamed("Hash")].make());
    project.graph.remove(first);
    project.nodes = {{hash, typeNamed("Hash"), 0, 0}};
    project.marked = {{hash, false, 0, {{4, 8, "a \"name\"", 3}, {0, 1, "", 0}}}, {hash, true, 0, {{1, 1, "x", 5}}}};
    nlohmann::json root = nlohmann::json::parse(exportProject(project, types));
    const Project loaded = importProject(root.dump(), types);
    CHECK(loaded.marked.size() == 2 && loaded.marked[0].node == loaded.nodes[0].id && loaded.marked[0].marks == project.marked[0].marks
          && loaded.marked[1].input && loaded.marked[1].marks == project.marked[1].marks);
    const auto rejected = [&](const char* key, int value) {
        nlohmann::json bad = root;
        bad["marked"][0]["marks"][0][key] = value;
        try {
            importProject(bad.dump(), types);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    CHECK(rejected("begin", -1) && rejected("size", 0) && rejected("size", -3) && rejected("color", 6) && rejected("color", -1));
    CHECK(!rejected("begin", 1000));
}

void testSamples()
{
    std::map<std::string, std::vector<std::string>> texts;
    for (const Sample& sample : samples()) {
        Project project = openSample(sample, builtinNodes());
        CHECK(!project.wires);  // không đổi setting của người dùng
        finishRepeats(project.graph, project.nodes);
        for (int i = 0; i < 1000 && std::any_of(project.graph.nodes().begin(), project.graph.nodes().end(),
                                                [](const auto& n) { return n.second->busy(); }); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            finishRepeats(project.graph, project.nodes);
        }
        for (const auto& [id, node] : project.graph.nodes()) {
            CHECK(node->error().empty());
            if (node->title() == "Text" || node->title() == "Byte Statistics")
                texts[sample.name].push_back(toString(node->outputValue(node->title() == "Text" ? 0 : 1)));
            if (node->title() == "Differential Test" || node->title() == "Linear Test")
                texts[sample.name + ", " + node->title()].push_back(toString(node->outputValue(0)));
        }
    }
    CHECK(samples().size() == 10);
    const auto count = [&](const char* sample, const std::string& text) {
        return std::count(texts[sample].begin(), texts[sample].end(), text);
    };
    CHECK(count("Find a PIN", texts["Find a PIN"][0]) == 2);
    CHECK(count("Try a password list", "xorbench") == 2);
    CHECK(count("See patterns in ECB", "23") == 1 && count("See patterns in ECB", "0") == 1);
    CHECK(count("Crack repeating XOR", "tiger") == 1);
    CHECK(count("Reuse a nonce", "The password is open sesame, John.") == 2);
    CHECK(count("Change a CBC message", "Pay 900 coins to Bob.") == 1);
    CHECK(count("Guess words in two messages", "o the north g") == 1);
    // Số của bài hướng dẫn của Heys: xác suất gần 27/1024, độ lệch gần 1/32.
    const auto& p = texts["Attack a toy cipher, Differential Test"];
    const auto& bias = texts["Attack a toy cipher, Linear Test"];
    CHECK(p.size() == 1 && bias.size() == 1);
    if (p.size() == 1 && bias.size() == 1)
        CHECK(std::abs(std::stod(p[0]) - 27.0 / 1024) < 0.005 && std::abs(std::abs(std::stod(bias[0])) - 1.0 / 32) < 0.01);
}

void testDrafts()
{
    const fs::path folder = tempDir() / "drafts";
    CHECK(leftDrafts(folder).empty());
    const fs::path own = newDraftFile(folder);
    CHECK(writeDraft(own, {"/some/where/My project.json", "{\n1}"}));
    CHECK(newDraftFile(folder) != own);
    const auto draft = readDraft(own);
    CHECK(draft && draft->original == "/some/where/My project.json" && draft->project == "{\n1}");
    CHECK(writeDraft(own, {"", "x"}) && readDraft(own)->original.empty() && readDraft(own)->project == "x");
    CHECK(!readDraft(folder / "missing.json"));

    // Lúc khởi động, file mang pid của chính mình là do app cũ để lại; pid không tồn tại cũng vậy.
    const fs::path dead = folder / "draft-999999999.json";
    CHECK(writeDraft(dead, {"/a/b.json", "y"}));
    fs::last_write_time(own, fs::last_write_time(dead) - std::chrono::hours(1));
    writeFile(folder / "draft-1.txt", "");
    writeFile(folder / "draft-x.json", "");
    const std::vector<LeftDraft> left = leftDrafts(folder);
    CHECK(left.size() == 2 && left[0].file == dead && left[0].name == "b" && left[1].file == own && left[1].name.empty());
    CHECK(left[0].time.size() == std::string("14:05, 26/12/2026").size());

    // Một app khác đang chạy thì bản nháp của nó không phải là của ai bỏ lại.
    const pid_t child = fork();
    if (child == 0) {
        pause();
        _exit(0);
    }
    CHECK(writeDraft(folder / ("draft-" + std::to_string(child) + ".json"), {"", "z"}));
    CHECK(leftDrafts(folder).size() == 2);
    kill(child, SIGKILL);
    waitpid(child, nullptr, 0);
    CHECK(leftDrafts(folder).size() == 3);

    // Khôi phục xong thì vẫn là chưa lưu, cho tới khi lưu.
    Bench bench;
    CHECK(bench.history.isSaved(bench.graph, bench.placed));
    const unsigned before = bench.history.version();
    bench.add("Hex");
    bench.record();
    CHECK(bench.history.version() != before);
    bench.history.reset(bench.graph, bench.placed);
    bench.history.markUnsaved();
    CHECK(!bench.history.isSaved(bench.graph, bench.placed));
    bench.history.markSaved(bench.graph, bench.placed);
    CHECK(bench.history.isSaved(bench.graph, bench.placed));
}

void testReplaceFile()
{
    const fs::path dir = tempDir() / "projects";
    fs::create_directories(dir);
    const fs::path path = dir / "a.json";
    const auto files = [&] { return std::distance(fs::directory_iterator(dir), fs::directory_iterator()); };
    CHECK(replaceFile(path, "one") && readFile(path) == "one");
    fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read);
    CHECK(replaceFile(path, "two") && readFile(path) == "two");
    CHECK(fs::status(path).permissions() == (fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read));

    const fs::path link = dir / "link.json";
    fs::create_symlink(path, link);
    CHECK(replaceFile(link, "three") && readFile(path) == "three" && fs::is_symlink(link));
    CHECK(files() == 2);  // không để lại file tạm

    // Không ghi được thì báo lỗi, file cũ còn nguyên.
    CHECK(!replaceFile(dir / "missing" / "b.json", "x"));
    CHECK(!replaceFile(dir, "x"));
    const fs::path blocked = dir / "a.json.xorbench-tmp";
    fs::create_directories(blocked / "in");
    CHECK(!replaceFile(path, "four") && readFile(path) == "three");
}

void testProjectChoices()
{
    const auto& types = builtinNodes();
    Project project;
    const NodeId random = project.graph.add(types[typeNamed("Random Bytes")].make());
    const NodeId hash = project.graph.add(types[typeNamed("Hash")].make());
    project.nodes = {{random, typeNamed("Random Bytes"), 0, 0}, {hash, typeNamed("Hash"), 0, 0}};
    choose(*project.graph.find(random), "24 bytes");
    project.graph.find(random)->runAction();
    choose(*project.graph.find(hash), "SHA3-512");
    CHECK(project.graph.connect(random, 0, hash, 0));
    evaluate(project.graph);

    std::string saved = exportProject(project, types);
    Project loaded = importProject(saved, types);
    evaluate(loaded.graph);
    CHECK(loaded.graph.find(loaded.nodes[0].id)->outputValue(0).size() == 24);
    CHECK(loaded.graph.find(loaded.nodes[1].id)->choices()[0].value() == "SHA3-512");
    CHECK(loaded.graph.find(loaded.nodes[1].id)->outputValue(0) == project.graph.find(hash)->outputValue(0));

    saved.replace(saved.find("SHA3-512"), 8, "SHA3-999");
    bool rejected = false;
    try {
        importProject(saved, types);
    } catch (const std::exception&) {
        rejected = true;
    }
    CHECK(rejected);

    // File của bản cũ không có choices và stored.
    const Project old = importProject(
        R"({"format":"xorbench","version":1,"pan":{"x":0,"y":0},"links":[],
            "nodes":[{"id":1,"type":"Hex","x":0,"y":0,"inputs":{"data":"ff"},"toggles":{}}]})",
        types);
    CHECK(old.nodes.size() == 1);
}

void testSettings()
{
    const fs::path path = tempDir() / "config" / "settings.json";
    CHECK(loadSettings(path).flow == FlowMode::OnChange);  // chưa có file
    CHECK(saveSettings(path, {FlowMode::Always, false}));
    CHECK(loadSettings(path).flow == FlowMode::Always);
    CHECK(!loadSettings(path).showFps && loadSettings(path).wire == WireStyle::Curved);
    for (const WireStyle style : {WireStyle::Straight, WireStyle::Angled, WireStyle::Stepped}) {
        CHECK(saveSettings(path, {FlowMode::Off, true, style}));
        CHECK(loadSettings(path).wire == style && loadSettings(path).flow == FlowMode::Off);
    }
    CHECK(saveSettings(path, {FlowMode::Off, true, WireStyle::Curved, ThemeId::Light}));
    CHECK(loadSettings(path).theme == ThemeId::Light);
    writeFile(path, "{\"flow\": 2, \"showFps\": false, \"theme\": 99}");
    CHECK(loadSettings(path).flow == FlowMode::Always && loadSettings(path).theme == ThemeId::Dark);
    writeFile(path, "{\"flow\": 2, \"showFps\": false}");  // file của bản cũ
    CHECK(loadSettings(path).theme == ThemeId::Dark);
    CHECK(loadSettings(path).flow == FlowMode::Always && loadSettings(path).wire == WireStyle::Curved);
    writeFile(path, "{\"flow\": 2, \"showFps\": false, \"wire\": 7}");
    CHECK(loadSettings(path).flow == FlowMode::Always && loadSettings(path).wire == WireStyle::Curved);
    writeFile(path, "{\"flow\": 9, \"showFps\": true}");
    CHECK(loadSettings(path).flow == FlowMode::OnChange);
    Settings recent;
    for (int i = 0; i < 10; ++i)
        addRecent(recent, "/p/" + std::to_string(i) + ".json");
    addRecent(recent, "/p/5.json");
    addRecent(recent, "/p/\xff.json");  // không phải UTF-8: không lưu được vào JSON
    CHECK(recent.recent.size() == 8 && recent.recent[0] == "/p/5.json" && recent.recent[1] == "/p/9.json");
    CHECK(saveSettings(path, recent) && loadSettings(path).recent == recent.recent);
    CHECK(loadSettings(path).insertOnWire);
    recent.insertOnWire = false;
    CHECK(saveSettings(path, recent) && !loadSettings(path).insertOnWire && loadSettings(path).snapNodes);
    recent.snapNodes = false;
    CHECK(saveSettings(path, recent) && !loadSettings(path).snapNodes && loadSettings(path).size == 100);
    CHECK(loadSettings(path).showMinimap && !loadSettings(path).wireValues);
    recent.wireValues = true;
    CHECK(saveSettings(path, recent) && loadSettings(path).wireValues);
    recent.showMinimap = false;
    CHECK(saveSettings(path, recent) && !loadSettings(path).showMinimap && loadSettings(path).showFps);
    CHECK(loadSettings(path).libraryWidth == Settings{}.libraryWidth && loadSettings(path).propertiesWidth == Settings{}.propertiesWidth);
    recent.libraryWidth = 300;
    recent.propertiesWidth = 1000000;
    CHECK(saveSettings(path, recent) && loadSettings(path).libraryWidth == 300 && loadSettings(path).propertiesWidth == maxPropertiesWidth);
    recent.size = 150;
    CHECK(saveSettings(path, recent) && loadSettings(path).size == 150);
    recent.size = 100000;
    CHECK(saveSettings(path, recent) && loadSettings(path).size == 200);
    CHECK(loadSettings(path).windowWidth == 1280 && !loadSettings(path).maximized && !loadSettings(path).libraryCollapsed);
    CHECK(loadSettings(path).settingsOpen && loadSettings(path).inputsOpen && loadSettings(path).outputsOpen);
    recent.inputsOpen = false;
    recent.windowWidth = 1900;
    recent.windowHeight = 5;
    recent.maximized = recent.libraryCollapsed = true;
    recent.pythonPath = "/opt/env/bin/python";
    recent.editorCommand = "code -n";
    CHECK(saveSettings(path, recent) && loadSettings(path).windowWidth == 1900 && loadSettings(path).windowHeight == 300);
    CHECK(loadSettings(path).maximized && loadSettings(path).libraryCollapsed);
    CHECK(loadSettings(path).settingsOpen && !loadSettings(path).inputsOpen && loadSettings(path).outputsOpen);
    CHECK(loadSettings(path).pythonPath == "/opt/env/bin/python" && loadSettings(path).editorCommand == "code -n");
    writeFile(path, "{\"flow\": 2, \"showFps\": false}");  // file của bản cũ
    CHECK(loadSettings(path).insertOnWire);
    writeFile(path, "broken");
    CHECK(loadSettings(path).showFps);

    // Không ghi được thì cài đặt cũ còn nguyên.
    CHECK(saveSettings(path, recent));
    const Settings before = loadSettings(path);
    fs::path blocked = path;
    blocked += ".xorbench-tmp";
    fs::create_directories(blocked / "in");
    CHECK(!saveSettings(path, {}) && loadSettings(path).libraryWidth == before.libraryWidth && before.libraryWidth == 300);
    fs::remove_all(blocked);
}

}  // namespace

// XOR giữa State và bytes nối ra port state: kiểu của XOR chỉ biết sau khi tính, nạp lại vẫn phải nối được.
void testStateXorSaved()
{
    const auto& types = builtinNodes();
    Project project;
    const auto place = [&](const char* name) {
        const int type = typeNamed(name);
        const NodeId id = project.graph.add(types[type].make());
        project.nodes.push_back({id, type, 0, 0});
        return id;
    };
    const NodeId state = place("State");
    const NodeId key = place("Hex");
    const NodeId gate = place("XOR");
    const NodeId box = place("S-box");
    project.graph.find(key)->setLocal(0, Bytes(16, 0x11));
    CHECK(project.graph.connect(key, 0, gate, 0));
    CHECK(project.graph.connect(state, 0, gate, 1));
    evaluate(project.graph);
    CHECK(project.graph.connect(gate, 0, box, 0));
    // Nối lại dây State: dây ra port state giờ đứng trước dây State trong file.
    project.graph.disconnect(gate, 1);
    CHECK(project.graph.connect(state, 0, gate, 1));

    Project loaded = importProject(exportProject(project, types), types);
    CHECK(loaded.graph.links().size() == 3);
}

void projectTests()
{
    testStateXorSaved();
    testSamples();
    testLooksLikeProject();
    testProject();
    testProjectChoices();
    testWatchedSaved();
    testMarks();
    testBrokenTextSaved();
    testFarNodesSaved();
    testManyPaths();
    testProjectBranch();
    testDrafts();
    testReport();
    testReplaceFile();
    testSettings();
}
