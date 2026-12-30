#include "common.h"

#include "core/code_trust.h"
#include "core/function_examples.h"
#include "core/python.h"
#include "project/group.h"

namespace {

using Ports = std::vector<std::pair<std::string, ValueType>>;

void setCode(Node& node, const Ports& inputs, const Ports& outputs, const std::string& code)
{
    FunctionSetup setup;
    setup.code = code;
    for (const auto& [name, type] : inputs)
        setup.inputs.push_back({static_cast<int>(setup.inputs.size()), name, type});
    for (const auto& [name, type] : outputs)
        setup.outputs.push_back({static_cast<int>(setup.outputs.size()), name, type});
    node.setStored(writeFunction(setup));
    trustCode(node.codeKey());
}

NodeId addCode(Bench& bench, const Ports& inputs, const Ports& outputs, const std::string& code, NodeId group = 0)
{
    const NodeId id = bench.add("Function");
    bench.placed.back().group = group;
    setCode(*bench.graph.find(id), inputs, outputs, code);
    return id;
}

CodeResult call(const std::string& code, const std::vector<std::pair<CodePort, Bytes>>& inputs, const std::vector<CodePort>& outputs,
                int milliseconds = 10000, const std::function<bool()>& stop = [] { return false; })
{
    std::vector<CodePort> ports;
    std::vector<SharedBytes> values;
    for (const auto& [port, value] : inputs) {
        ports.push_back(port);
        values.push_back(share(value));
    }
    return runCode(code, ports, values, outputs, std::chrono::milliseconds(milliseconds), stop);
}

// Gọi với một input x và một output y.
CodeResult one(const std::string& code, ValueType in, const Bytes& value, ValueType out)
{
    return call(code, {{{"x", in}, value}}, {{"y", out}});
}

const std::string same = "def transform(x):\n    return {'y': x}\n";

void testFunctionValues()
{
    for (const Bytes& value : {Bytes{}, Bytes{0, 1, 255}, Bytes(3 << 20, 0xA5)})
        CHECK(one(same, ValueType::Bytes, value, ValueType::Bytes).values == std::vector<Bytes>{value});
    CHECK(one(same, ValueType::Text, toBytes("mật mã"), ValueType::Text).values == std::vector<Bytes>{toBytes("mật mã")});
    CHECK(one(same, ValueType::Text, {0xFF}, ValueType::Text).error == "Input \"x\" is not UTF-8 text");
    for (const char* number : {"0", "-9223372036854775808", "18446744073709551615"})
        CHECK(one(same, ValueType::Number, toBytes(number), ValueType::Number).values == std::vector<Bytes>{toBytes(number)});
    CHECK(one(same, ValueType::Number, toBytes("abc"), ValueType::Number).error == "Input \"x\" is not a whole number");
    CHECK(one("def transform(x):\n    return {'y': x * 2}\n", ValueType::Number, toBytes("18446744073709551615"), ValueType::Number).error
          == "Output \"y\" does not fit in 64 bits");
    for (const bool value : {false, true})
        CHECK(one(same, ValueType::Bool, boolBytes(value), ValueType::Bool).values == std::vector<Bytes>{boolBytes(value)});

    // Sai kiểu, thiếu và thừa.
    const auto wrong = [](const std::string& result) {
        return one("def transform(x):\n    return " + result + "\n", ValueType::Bytes, {}, ValueType::Bytes).error;
    };
    CHECK(wrong("{'y': [1]}") == "Output \"y\" must be bytes, got list");
    CHECK(wrong("{}") == "Output \"y\" is missing from the returned dict");
    CHECK(wrong("{'z': 1}") == "transform() returned \"z\", which is not an output");
    CHECK(wrong("5") == "transform() must return a dict such as {\"out\": out}, got int");
    CHECK(one("def transform(x):\n    return {'y': 1}\n", ValueType::Bytes, {}, ValueType::Bool).error == "Output \"y\" must be bool, got int");
    CHECK(one("def transform(x):\n    return {'y': True}\n", ValueType::Bytes, {}, ValueType::Number).error == "Output \"y\" must be int, got bool");
    CHECK(one("def transform(k):\n    return {}\n", ValueType::Bytes, {}, ValueType::Bytes).error == "transform() has no parameter \"x\"");
    CHECK(one("def transform(x, k):\n    return {}\n", ValueType::Bytes, {}, ValueType::Bytes).error
          == "transform() needs \"k\": add an input with this name");
    CHECK(one("def transform(x, k=b'1'):\n    return {'y': k}\n", ValueType::Bytes, {}, ValueType::Bytes).values == std::vector<Bytes>{toBytes("1")});
    CHECK(one("x = 1\n", ValueType::Bytes, {}, ValueType::Bytes).error == "Write a function named transform");
}

void testFunctionHelpers()
{
    // Các hàm có sẵn trong code.
    const CodeResult result = call(R"(def transform():
    assert rotl(0x80000001, 1, 32) == 3 and rotr(3, 1, 32) == 0x80000001 and rotl(0x12, 12, 8) == 0x21 and rotl(5, 0, 8) == 5
    assert gf_mul(0x57, 0x83) == 0xC1 and gf_mul(0x157, 1) == 0x57 ^ 0x1B and gf_mul(9, 7, 0x13) == 10
    return {}
)", {}, {});
    CHECK(result.error.empty());
}

void testFunctionErrors()
{
    // Đúng dòng, kể cả lỗi nằm trong hàm khác hoặc trong thư viện mà code gọi.
    CodeResult result = one("def help(x):\n    return x[5]\n\ndef transform(x):\n    return {'y': help(x)}\n", ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.line == 2 && result.error == "IndexError: index out of range");
    result = one("import json\ndef transform(x):\n\n    json.loads('{')\n", ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.line == 4 && result.error.rfind("JSONDecodeError", 0) == 0);
    result = one("def transform(x):\n    return {'y': x\n", ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.line == 2 && result.error.rfind("SyntaxError", 0) == 0);
    result = one("import sys\ndef transform(x):\n    sys.exit(3)\n", ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.line == 3 && result.error == "SystemExit: 3");
    result = one("def transform(x):\n    return transform(x)\n", ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.line == 2 && result.error.rfind("RecursionError", 0) == 0);

    // print: riêng từng lần gọi, và chỉ giữ 64 KB.
    result = one("def transform(x):\n    print('a', 1)\n    print('b')\n    return {'y': x}\n", ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.error.empty() && result.printed == "a 1\nb\n");
    result = one("def transform(x):\n    for i in range(300000): print('0123456789')\n    return {'y': x}\n", ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.error.empty() && result.printed.size() > 65536 && result.printed.size() < 65600
          && result.printed.find("the rest is not kept") != std::string::npos);
    CHECK(one(same, ValueType::Bytes, {1}, ValueType::Bytes).printed.empty());
    // Ghi thẳng ra stdout hay đọc stdin cũng không làm hỏng việc trao đổi với app.
    result = one("import os, sys\ndef transform(x):\n    os.system('echo hi')\n    os.write(1, b'junk')\n    return {'y': sys.stdin.read().encode()}\n",
                 ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.error.empty() && result.values == std::vector<Bytes>{Bytes{}});

    // Vòng lặp vô hạn, bị yêu cầu dừng, tắt giữa chừng: lần gọi sau vẫn chạy.
    const std::string forever = "def transform(x):\n    while True: pass\n";
    const auto start = std::chrono::steady_clock::now();
    result = call(forever, {{{"x", ValueType::Bytes}, {}}}, {}, 1000);
    CHECK(result.error == "Stopped after 1 second" && !result.stopped);
    result = call(forever, {{{"x", ValueType::Bytes}, {}}}, {}, 60000, [&] { return std::chrono::steady_clock::now() - start > std::chrono::milliseconds(1200); });
    CHECK(result.stopped && std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
    result = one("import os\ndef transform(x):\n    os._exit(7)\n", ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.error == "Python stopped unexpectedly, exit code 7");
    result = one("import os\ndef transform(x):\n    os.kill(os.getpid(), 11)\n", ValueType::Bytes, {}, ValueType::Bytes);
    CHECK(result.error.rfind("Python stopped unexpectedly: ", 0) == 0);
    CHECK(one(same, ValueType::Bytes, {1}, ValueType::Bytes).error.empty());

    // Không có Python, hoặc chương trình không phải Python.
    setPythonPath("/nonexistent/python3");
    CHECK(one(same, ValueType::Bytes, {}, ValueType::Bytes).error == "Cannot start /nonexistent/python3: No such file or directory. Choose Python in Settings");
    setPythonPath("/bin/true");
    CHECK(one(same, ValueType::Bytes, {}, ValueType::Bytes).error == "/bin/true did not start: is it Python 3.9 or newer?");
    std::string error;
    CHECK(pythonVersion("/bin/true", error).empty() && !error.empty());
    error.clear();
    CHECK(pythonVersion("", error).rfind("3.", 0) == 0 && error.empty());
    setPythonPath("");
    CHECK(one(same, ValueType::Bytes, {}, ValueType::Bytes).error.empty());
}

void testFunctionNode()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId start = bench.add("Hex"), id = bench.add("Function");
    Node& node = *graph.find(id);
    graph.find(start)->setLocal(0, Bytes(16, 5));
    CHECK(graph.connect(start, 0, id, 0));
    finishJobs(graph);
    CHECK(node.error().empty() && node.outputValue(0) == graph.find(start)->outputValue(0));
    bench.record();

    // Thêm, bớt port không làm dây khác đổi chỗ; đổi kiểu thì dây không hợp bị ngắt.
    FunctionSetup setup = *readFunction(node.stored());
    CHECK(readFunction(writeFunction(setup)) == setup && !readFunction(toBytes("junk")) && !readFunction({}));
    addPort(setup.inputs, "data");
    addPort(setup.inputs, "data");
    CHECK(setup.inputs.size() == 3 && setup.inputs[1].name == "data2" && setup.inputs[2].name == "data3");
    setup.inputs[2].type = ValueType::Number;
    setup.code = "def transform(data, data2, data3):\n    return {'out': bytes([data3 + len(data2)]) + data[1:]}\n";
    node.setStored(writeFunction(setup));
    trustCode(node.codeKey());
    finishJobs(graph);
    CHECK(node.status() == "Enter data3" && graph.linkTo(id, 0) != nullptr);
    node.setLocal(1, toBytes("ab"));
    node.setLocal(2, toBytes("5"));
    finishJobs(graph);
    CHECK(node.error().empty() && node.outputValue(0)[0] == 7);
    bench.record();
    setup.inputs.erase(setup.inputs.begin() + 1);
    addPort(setup.inputs, "again");
    CHECK(setup.inputs[1].slot == 1 && setup.inputs[2].slot == 2 && setup.inputs[1].name == "again");
    setup.inputs[0].type = ValueType::Number;
    node.setStored(writeFunction(setup));
    evaluate(graph);
    CHECK(graph.linkTo(id, 0) == nullptr);
    finishJobs(graph);
    bench.record();
    bench.undo();
    finishJobs(graph);
    CHECK(graph.linkTo(id, 0) != nullptr && node.error().empty() && node.outputValue(0)[0] == 7);

    // Tên không dùng được.
    const std::vector<FunctionPort> ports = {{0, "s", ValueType::Bytes}, {1, "k", ValueType::Bytes}};
    CHECK(portNameError("key_2", ports, -1).empty() && portNameError("s", ports, 0).empty());
    for (const char* bad : {"", "2k", "a b", "k", "for", "đ"})
        CHECK(!portNameError(bad, ports, 0).empty());

    // Bool không có ô nhập nên phải nối dây.
    node.setLocal(1, {});
    setCode(node, {{"s", ValueType::Bytes}, {"flag", ValueType::Bool}}, {{"out", ValueType::Bytes}}, "def transform(s, flag):\n    return {'out': s}\n");
    evaluate(graph);
    CHECK(node.status() == "Connect flag" && node.error().empty() && !node.busy());

    // Lỗi ghi số dòng. Python lỗi thì chỉ node này lỗi.
    setCode(node, {{"s", ValueType::Bytes}}, {{"out", ValueType::Bytes}}, "def transform(s):\n    print('here')\n    return s['a']\n");
    finishJobs(graph);
    CHECK(node.error() == "Line 3: TypeError: byte indices must be integers or slices, not str" && node.codeRun()->line == 3 && node.codeRun()->printed == "here\n");

    // Vòng lặp vô hạn: bấm Stop, rồi đổi code.
    setCode(node, {{"s", ValueType::Bytes}}, {{"out", ValueType::Bytes}}, "def transform(s):\n    while True: pass\n");
    evaluate(graph);
    CHECK(node.busy() && std::string(node.actionLabel()) == "Stop" && !node.actsInGroup());
    node.runAction();
    finishJobs(graph);
    CHECK(node.status() == "Stopped" && node.error().empty() && node.outputState(0) == OutputState::Waiting && std::string(node.actionLabel()) == "Run again");
    node.runAction();
    evaluate(graph);
    CHECK(node.busy());
    setCode(node, {{"s", ValueType::Bytes}}, {{"out", ValueType::Bytes}}, "def transform(s):\n    return {'out': s}\n");
    finishJobs(graph);
    CHECK(node.error().empty() && node.outputValue(0) == graph.find(start)->outputValue(0) && node.actionLabel() == nullptr);

    // Node phía trước tính lại mà dữ liệu không đổi thì không chạy lại.
    graph.find(start)->setLocal(0, graph.find(start)->inputs()[0].local);
    evaluate(graph);
    CHECK(!node.busy() && node.outputState(0) == OutputState::Ready);
    node.setNumber(0, 0);
    finishJobs(graph);
    CHECK(node.error() == "Time limit must be 1 to 600 seconds");

    // Bản sao và file project giữ nguyên code, port và dây.
    node.setNumber(0, 5);
    finishJobs(graph);
    Project project;
    copyNodes(graph, bench.placed, {start, id}, true, project.graph, project.nodes, 0, 0, builtinNodes());
    Project loaded = importProject(exportProject(project, builtinNodes()), builtinNodes());
    finishJobs(loaded.graph);
    CHECK(loaded.graph.links().size() == 1);
    for (const auto& [i, n] : loaded.graph.nodes())
        CHECK(n->error().empty() && n->outputValue(0) == node.outputValue(0));
}

void testFunctionExamples()
{
    // Mỗi mẫu chạy được ngay trong node và ra đúng giá trị.
    const auto run = [](std::string_view name, const Bytes& first, const Bytes& second) {
        const auto& all = functionExamples();
        const auto it = std::find_if(all.begin(), all.end(), [&](const FunctionExample& e) { return e.name == name; });
        CHECK(it != all.end());
        Graph graph;
        const NodeId id = graph.add(std::make_unique<FunctionNode>());
        Node& node = *graph.find(id);
        node.setStored(writeFunction(it->setup));
        CHECK(readFunction(node.stored()) == it->setup);
        trustCode(node.codeKey());
        node.setLocal(0, first);
        if (!second.empty())
            node.setLocal(1, second);
        finishJobs(graph);
        return node.error().empty() ? hex(node.outputValue(0)) : node.error();
    };
    CHECK(functionExamples().size() == 3);
    CHECK(run("Length prefix", toBytes("abc"), {}) == "00000003616263" && run("Length prefix", {}, {}) == "00000000");
    CHECK(run("CRC-32", toBytes("123456789"), {}) == "cbf43926");  // giá trị kiểm tra chuẩn của CRC-32
    // RFC 8446 mục 5.3: số thứ tự thêm số 0 ở đầu cho dài bằng iv, rồi XOR.
    CHECK(run("Nonce from a counter", unhex("000102030405060708090a0b"), toBytes("0")) == "000102030405060708090a0b");
    CHECK(run("Nonce from a counter", unhex("000102030405060708090a0b"), toBytes("258")) == "000102030405060708090b09");
}

void testFunctionRounds()
{
    // Hai node cùng tên hàm và cùng tên biến toàn cục. Chạy song song ra đúng như chạy lần lượt.
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const NodeId data = bench.add("Hex"), view = bench.add("Hex");
    const NodeId a = addCode(bench, {{"d", ValueType::Bytes}}, {{"out", ValueType::Bytes}}, "K = 3\ndef transform(d):\n    return {'out': bytes(x * K & 255 for x in d)}\n");
    const NodeId b = addCode(bench, {{"d", ValueType::Bytes}}, {{"out", ValueType::Bytes}}, "K = 5\ndef transform(d):\n    return {'out': bytes(x + K & 255 for x in d)}\n");
    CHECK(graph.connect(data, 0, a, 0) && graph.connect(a, 0, b, 0) && graph.connect(b, 0, view, 0));
    Bytes plain(4000 * 4), wanted;
    for (std::size_t i = 0; i < plain.size(); ++i)
        plain[i] = static_cast<std::uint8_t>(i * i >> 3);
    for (const std::uint8_t x : plain)
        wanted.push_back(static_cast<std::uint8_t>(x * 3 + 5));
    graph.find(data)->setLocal(0, plain);
    const NodeId group = makeGroup(graph, bench.placed, {a, b}, types).id;
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    out.setChoice(0, 2);
    out.setNumber(BlockSize, 4);
    out.setToggle(0, true);  // ghép mọi vòng
    finishRepeats(graph, bench.placed);
    CHECK(out.error().empty() && out.status() == "Ran 4000 rounds" && graph.find(view)->outputValue(0) == wanted);

    // Dừng nhóm khi một vòng đang kẹt.
    setCode(*graph.find(a), {{"d", ValueType::Bytes}}, {{"out", ValueType::Bytes}},
            "def transform(d):\n    while d[0] == " + std::to_string(plain[40]) + " and d[1] == " + std::to_string(plain[41]) + ": pass\n    return {'out': d}\n");
    finishJobs(graph);
    evaluateGroups(graph, bench.placed, types);
    const auto start = std::chrono::steady_clock::now();
    while (out.busy() && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(300))
        evaluateGroups(graph, bench.placed, types);
    CHECK(out.busy());
    out.runAction();
    finishRepeats(graph, bench.placed);
    CHECK(out.status() == "Stopped" && std::chrono::steady_clock::now() - start < std::chrono::seconds(3));
}

void testCodeTrust()
{
    // Code chưa được phép thì không chạy, kể cả trong nhóm lặp. Đổi một ký tự là đoạn code khác.
    const fs::path mark = tempDir() / "ran";
    const std::string code = "def transform(x):\n    open(" + ("'" + mark.string() + "'") + ", 'a').write('x')\n    return {'y': x}\n";
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId id = bench.add("Function"), view = bench.add("Hex");
    Node& node = *graph.find(id);
    CHECK(node.codeAllowed());  // code có sẵn của node mới
    const auto set = [&](const std::string& text) {
        node.setStored(writeFunction({{{0, "x", ValueType::Bytes}}, {{0, "y", ValueType::Bytes}}, text}));
        finishJobs(graph);
    };
    set(code);
    CHECK(graph.connect(id, 0, view, 0));
    finishJobs(graph);
    CHECK(!node.codeAllowed() && !node.error().empty() && !fs::exists(mark) && std::string(node.actionLabel()) == "Allow");
    const NodeId group = makeGroup(graph, bench.placed, {id}, builtinNodes()).id;
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    out.setChoice(0, 1);
    out.setNumber(0, 3);
    finishRepeats(graph, bench.placed);
    CHECK(!fs::exists(mark) && actionsIn(graph, bench.placed, group).empty());
    out.setChoice(0, 0);

    // Lưu rồi nạp cũng không thành được phép. Cho phép rồi thì mọi bản sao đều chạy.
    node.runAction();
    finishJobs(graph);
    CHECK(node.codeAllowed() && node.error().empty() && readFile(mark) == "x");
    Project project;
    copyNodes(graph, bench.placed, {group}, true, project.graph, project.nodes, 0, 0, builtinNodes());
    const std::string text = exportProject(project, builtinNodes());
    const auto allowed = [](const Project& p) {
        return std::all_of(p.graph.nodes().begin(), p.graph.nodes().end(), [](const auto& n) { return n.second->codeAllowed(); });
    };
    CHECK(allowed(importProject(text, builtinNodes())));
    set(code + "\n");
    CHECK(!node.codeAllowed() && readFile(mark) == "x");
    set(code);
    CHECK(node.codeAllowed());

    // Danh sách được giữ lại cho lần mở app sau.
    const fs::path list = tempDir() / "config" / "known_code";
    keepTrusted(list);
    trustCode("abc");
    trustCode("abc");
    trustCode("def");
    CHECK(readFile(list) == "abc\ndef\n");
    writeFile(list, "123\n");
    keepTrusted(list);
    CHECK(codeTrusted("123") && !codeTrusted("12"));
    keepTrusted({});
}

}  // namespace

void functionTests()
{
    testFunctionValues();
    testFunctionHelpers();
    testFunctionErrors();
    testFunctionNode();
    testFunctionExamples();
    testFunctionRounds();
    testCodeTrust();
}
