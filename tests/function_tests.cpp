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

    // State mọi hình dạng đi qua Python vẫn nguyên, và Python đọc từng phần tử giống như C++.
    for (const int bits : {1, 4, 8, 16, 32, 64})
        for (const bool little : {false, true})
            for (const StateShape& shape : {StateShape{false, 16, 1, bits, little, false}, StateShape{true, 2, 8, bits, little, false},
                                            StateShape{true, 2, 8, bits, little, true}}) {
                Bytes data(shape.bytes());
                for (std::size_t i = 0; i < data.size(); ++i)
                    data[i] = static_cast<std::uint8_t>(i * 73 + 29);
                const Bytes value = makeState(shape, data);
                CHECK(one(same, ValueType::State, value, ValueType::State).values == std::vector<Bytes>{value});
                std::string wanted;
                for (int cell = 0; cell < shape.size(); ++cell)
                    wanted += std::to_string(stateElement(shape, data, shape.elementOf(cell))) + " ";
                const std::string list = shape.matrix ? "[v for row in x for v in row]" : "x";
                CHECK(one("def transform(x):\n    return {'y': ''.join(f'{v} ' for v in " + list + ")}\n", ValueType::State, value,
                          ValueType::Text).values == std::vector<Bytes>{toBytes(wanted)});
            }

    // Sai kiểu, thiếu và thừa.
    const auto wrong = [](const std::string& result) {
        return one("def transform(x):\n    return " + result + "\n", ValueType::Bytes, {}, ValueType::State).error;
    };
    CHECK(wrong("{'y': [1]}") == "Output \"y\" must be State, got list");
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

void testFunctionState()
{
    // Đối tượng State trong Python. Mỗi dòng assert sai thì hiện số dòng.
    const CodeResult result = call(R"(def fails(f, text):
    try:
        f()
    except (TypeError, ValueError) as e:
        assert text in str(e), str(e)
    else:
        assert False, text

def transform():
    s = State(4, 8, [1, 2, 4, 8])
    t = s.copy()
    for i in range(len(s)):
        t[i] = s[i+1] ^ s[i+2]
    assert list(t) == [6, 12, 9, 3] and list(s) == [1, 2, 4, 8]
    for i in range(len(s)):
        s[i] = s[i+1] ^ s[i+2]
    assert list(s) == [6, 12, 14, 10] and s[-1] == 10 and s.size == 4
    w = State(1, 32, [0xFFFFFFFF])
    w[0] += 2
    assert w[0] == 1
    w[0] -= 2
    assert w[0] == 0xFFFFFFFF
    m = State.load(bytes(range(16)), (4, 4), 8, fill="columns")
    assert m[1][0] == 1 and m[0][1] == 4 and m[5][-1] == 13 and list(m[1]) == [1, 5, 9, 13] and len(m) == 4
    assert m.rows == 4 and m.cols == 4 and m.bits == 8 and m.size == 16 and len(m[0]) == 4
    m[1][5] = 0x1FF
    assert m[1][1] == 0xFF and [list(row) for row in m][1] == [1, 0xFF, 9, 13]
    assert State((2, 3), 8, [[1, 2, 3], [4, 5, 6]]).to_bytes() == bytes([1, 2, 3, 4, 5, 6])
    assert State((2, 3), 8, [[1, 2, 3], [4, 5, 6]], fill="columns").to_bytes() == bytes([1, 4, 2, 5, 3, 6])
    assert State((2, 3), 8, [[1, 2, 3], [4, 5, 6]], fill="columns") == State((2, 3), 8, [[1, 2, 3], [4, 5, 6]])
    assert State(2, 8) != State((2, 1), 8) and State(2, 16, [1, 2], order="little").to_bytes() == bytes([1, 0, 2, 0])
    assert repr(State((2, 2), 4, [[1, 2], [10, 11]])) == "State 2x2, 4 bit\n1 2\nA B"
    fails(lambda: m[1, 0], "this state is 4x4, use s[r][c]")
    fails(lambda: m.__setitem__(1, 5), "this state is 4x4, use s[r][c] = x")
    fails(lambda: s[1, 0], "this state is 4, use s[i]")
    fails(lambda: s[0:2], "use s[i]")
    fails(lambda: m[0][0:2], "use s[r][c]")
    fails(lambda: State.load(b"abc", 4, 8), "4, 8 bit needs 4 bytes, got 3")
    fails(lambda: State(4, 7), "bits must be")
    fails(lambda: State(3, 1), "whole bytes")
    fails(lambda: State((2, 2), 8, [1, 2]), "")
    fails(lambda: State((2, 2), 8, [[1, 2], [3]]), "values do not match")
    fails(lambda: State(5000, 8), "4096")
    assert rotl(0x80000001, 1, 32) == 3 and rotr(3, 1, 32) == 0x80000001 and rotl(0x12, 12, 8) == 0x21 and rotl(5, 0, 8) == 5
    assert gf_mul(0x57, 0x83) == 0xC1 and gf_mul(0x157, 1) == 0x57 ^ 0x1B and gf_mul(9, 7, 0x13) == 10
    return {}
)", {}, {});
    CHECK(result.error.empty());
    if (!result.error.empty())
        std::printf("line %d: %s\n", result.line, result.error.c_str());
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
    const NodeId start = bench.add("State"), id = bench.add("Function");
    Node& node = *graph.find(id);
    evaluate(graph);
    CHECK(node.status() == "Connect s" && node.error().empty() && !node.busy());
    CHECK(graph.connect(start, 0, id, 0));
    finishJobs(graph);
    CHECK(node.error().empty() && node.outputValue(0) == graph.find(start)->outputValue(0));
    bench.record();

    // Thêm, bớt port không làm dây khác đổi chỗ; đổi kiểu thì dây không hợp bị ngắt.
    FunctionSetup setup = *readFunction(node.stored());
    CHECK(readFunction(writeFunction(setup)) == setup && !readFunction(toBytes("junk")) && !readFunction({}));
    addPort(setup.inputs, "s");
    addPort(setup.inputs, "s");
    CHECK(setup.inputs.size() == 3 && setup.inputs[1].name == "s2" && setup.inputs[2].name == "s3");
    setup.inputs[2].type = ValueType::Number;
    setup.code = "def transform(s, s2, s3):\n    s[0][0] = s3 + len(s2)\n    return {'out': s}\n";
    node.setStored(writeFunction(setup));
    trustCode(node.codeKey());
    finishJobs(graph);
    CHECK(node.status() == "Enter s3" && graph.linkTo(id, 0) != nullptr);
    node.setLocal(1, toBytes("ab"));
    node.setLocal(2, toBytes("5"));
    finishJobs(graph);
    CHECK(node.error().empty() && stateData(node.outputValue(0))[0] == 7);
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
    CHECK(graph.linkTo(id, 0) != nullptr && node.error().empty() && stateData(node.outputValue(0))[0] == 7);

    // Tên không dùng được.
    const std::vector<FunctionPort> ports = {{0, "s", ValueType::State}, {1, "k", ValueType::Bytes}};
    CHECK(portNameError("key_2", ports, -1).empty() && portNameError("s", ports, 0).empty());
    for (const char* bad : {"", "2k", "a b", "k", "for", "đ"})
        CHECK(!portNameError(bad, ports, 0).empty());

    // Lỗi ghi số dòng. Python lỗi thì chỉ node này lỗi.
    setCode(node, {{"s", ValueType::State}}, {{"out", ValueType::State}}, "def transform(s):\n    print('here')\n    return s[0]['a']\n");
    finishJobs(graph);
    CHECK(node.error() == "Line 3: TypeError: this state is 4x4, use s[r][c]" && node.codeRun()->line == 3 && node.codeRun()->printed == "here\n");

    // Vòng lặp vô hạn: bấm Stop, rồi đổi code.
    setCode(node, {{"s", ValueType::State}}, {{"out", ValueType::State}}, "def transform(s):\n    while True: pass\n");
    evaluate(graph);
    CHECK(node.busy() && std::string(node.actionLabel()) == "Stop" && !node.actsInGroup());
    node.runAction();
    finishJobs(graph);
    CHECK(node.status() == "Stopped" && node.error().empty() && node.outputState(0) == OutputState::Waiting && std::string(node.actionLabel()) == "Run again");
    node.runAction();
    evaluate(graph);
    CHECK(node.busy());
    setCode(node, {{"s", ValueType::State}}, {{"out", ValueType::State}}, "def transform(s):\n    return {'out': s}\n");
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

const FunctionSetup& example(std::string_view name)
{
    const auto& all = functionExamples();
    const auto it = std::find_if(all.begin(), all.end(), [&](const FunctionExample& e) { return e.name == name; });
    CHECK(it != all.end());
    return it->setup;
}

void testFunctionExamples()
{
    // Mỗi mẫu chạy được ngay và ra đúng giá trị trong tài liệu gốc (FIPS 197 phụ lục A và B, RFC 8439).
    const auto apply = [](const std::string& name, const Bytes& value) {
        const FunctionSetup setup = example(name);
        const CodeResult result = one(setup.code + "\nshared = transform\ndef transform(x):\n    return {'y': shared(x)['out']}\n", ValueType::State, value, ValueType::State);
        CHECK(result.error.empty());
        return result.error.empty() ? hex(stateData(result.values[0])) : result.error;
    };
    const StateShape block{true, 4, 4, 8, false, true};
    CHECK(apply("S-box", makeState(block, unhex("193de3bea0f4e22b9ac68d2ae9f84808"))) == "d42711aee0bf98f1b8b45de51e415230");
    CHECK(apply("ShiftRows", makeState(block, unhex("d42711aee0bf98f1b8b45de51e415230"))) == "d4bf5d30e0b452aeb84111f11e2798e5");
    CHECK(apply("MixColumns", makeState(block, unhex("d4bf5d30e0b452aeb84111f11e2798e5"))) == "046681e5e0cb199a48f8d37a2806264c");
    // Bit 1 tính từ bên phải đi tới bit 16.
    CHECK(apply("Bit permutation", makeState({false, 64, 1, 1, false, false}, unhex("8000000000000003"))) == "8000000000010001");
    // Mẫu ChaCha20 được kiểm tra bằng cả một khối, xem testBuildChaCha().
    const FunctionSetup& keys = example("AES-128 key schedule");
    for (const auto& [n, wanted] : {std::pair{"0", "2b7e151628aed2a6abf7158809cf4f3c"}, {"1", "a0fafe1788542cb123a339392a6c7605"}, {"10", "d014f9a8c9ee2589e13f0cc8b6630ca6"}}) {
        const CodeResult result = call(keys.code, {{{"key", ValueType::Bytes}, unhex("2b7e151628aed2a6abf7158809cf4f3c")}, {{"n", ValueType::Number}, toBytes(n)}}, {{"k", ValueType::State}});
        CHECK(result.error.empty() && hex(stateData(result.values[0])) == wanted);
    }
    // Đặt vào node: port và code khớp nhau.
    for (const FunctionExample& e : functionExamples())
        CHECK(readFunction(writeFunction(e.setup)) == e.setup);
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

constexpr const char* sboxCode = R"(def make_box():
    box = []
    for x in range(256):
        y = next((y for y in range(256) if gf_mul(x, y) == 1), 0)
        box.append(y ^ rotl(y, 1, 8) ^ rotl(y, 2, 8) ^ rotl(y, 3, 8) ^ rotl(y, 4, 8) ^ 0x63)
    return box

BOX = make_box()
)";

void testBuildAes()
{
    // SubBytes, ShiftRows, MixColumns là ba node, cộng khóa là node XOR. Chín vòng trong nhóm, vòng cuối ở ngoài.
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const auto S = ValueType::State;
    const NodeId plain = bench.add("Hex"), key = bench.add("Hex"), start = bench.add("State");
    graph.find(start)->setChoice(3, 1);
    const std::string layers[] = {
        sboxCode + std::string("def transform(s):\n    out = s.copy()\n    for r in range(4):\n        for c in range(4):\n            out[r][c] = BOX[s[r][c]]\n    return {'out': out}\n"),
        "def transform(s):\n    out = s.copy()\n    for r in range(4):\n        for c in range(4):\n            out[r][c] = s[r][c + r]\n    return {'out': out}\n",
        "def transform(s):\n    out = s.copy()\n    for r in range(4):\n        for c in range(4):\n"
        "            out[r][c] = gf_mul(2, s[r][c]) ^ gf_mul(3, s[r+1][c]) ^ s[r+2][c] ^ s[r+3][c]\n    return {'out': out}\n"};
    const NodeId schedule = addCode(bench, {{"key", ValueType::Bytes}}, {{"keys", ValueType::Bytes}}, sboxCode + std::string(R"(
def transform(key):
    w = [list(key[i:i+4]) for i in range(0, 16, 4)]
    rcon = 1
    for i in range(4, 44):
        t = w[i-1]
        if i % 4 == 0:
            t = [BOX[b] for b in t[1:] + t[:1]]
            t[0] ^= rcon
            rcon = gf_mul(rcon, 2)
        w.append([a ^ b for a, b in zip(w[i-4], t)])
    return {"keys": bytes(b for word in w for b in word)}
)"));
    const std::string pick = "def transform(keys, n):\n    return {'k': State.load(keys[16*n:16*n+16], (4, 4), 8, fill='columns')}\n";
    const Ports pickIn = {{"keys", ValueType::Bytes}, {"n", ValueType::Number}};
    const NodeId first = addCode(bench, pickIn, {{"k", S}}, pick), last = addCode(bench, pickIn, {{"k", S}}, pick);
    graph.find(first)->setLocal(1, toBytes("0"));
    graph.find(last)->setLocal(1, toBytes("10"));
    const NodeId whiten = bench.add("XOR"), finish = bench.add("XOR"), cipher = bench.add("Hex");
    const auto layer = [&](int i) { return addCode(bench, {{"s", S}}, {{"out", S}}, layers[i]); };
    const NodeId sub = layer(0), shift = layer(1), mix = layer(2), subLast = layer(0), shiftLast = layer(1);
    const NodeId roundKey = addCode(bench, pickIn, {{"k", S}}, "def transform(keys, n):\n    n += 1\n    return {'k': State.load(keys[16*n:16*n+16], (4, 4), 8, fill='columns')}\n");
    const NodeId add = bench.add("XOR");
    CHECK(graph.connect(plain, 0, start, 0) && graph.connect(key, 0, schedule, 0) && graph.connect(schedule, 0, first, 0)
          && graph.connect(schedule, 0, last, 0) && graph.connect(schedule, 0, roundKey, 0));
    CHECK(graph.connect(start, 0, whiten, 0) && graph.connect(first, 0, whiten, 1) && graph.connect(whiten, 0, sub, 0)
          && graph.connect(sub, 0, shift, 0) && graph.connect(shift, 0, mix, 0) && graph.connect(mix, 0, add, 0) && graph.connect(roundKey, 0, add, 1)
          && graph.connect(add, 0, subLast, 0) && graph.connect(subLast, 0, shiftLast, 0) && graph.connect(shiftLast, 0, finish, 0)
          && graph.connect(last, 0, finish, 1) && graph.connect(finish, 0, cipher, 0));
    const NodeId group = makeGroup(graph, bench.placed, {sub, shift, mix, roundKey, add}, types).id;
    const NodeId previous = addInside(bench, group, "Previous Round"), counter = addInside(bench, group, "Round Number");
    choose(*graph.find(previous), "State");
    const Link into = *graph.linkTo(sub, 0);
    graph.disconnect(sub, 0);
    CHECK(graph.connect(into.from, into.fromPort, previous, 0) && graph.connect(previous, 0, sub, 0) && graph.connect(add, 0, previous, 1)
          && graph.connect(counter, 0, roundKey, 1));
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    out.setChoice(0, 1);
    out.setNumber(0, 9);
    for (const char* block : {"3243f6a8885a308d313198a2e0370734", "00000000000000000000000000000000", "ffeeddccbbaa99887766554433221100"}) {
        const Bytes secret = unhex("2b7e151628aed2a6abf7158809cf4f3c");
        graph.find(plain)->setLocal(0, unhex(block));
        graph.find(key)->setLocal(0, secret);
        finishRepeats(graph, bench.placed);
        CHECK(graph.find(cipher)->outputValue(0) == aes(true, "ECB", unhex(block), secret, {}, {}, {}, false).data);
    }
    CHECK(hex(aes(true, "ECB", unhex("3243f6a8885a308d313198a2e0370734"), unhex("2b7e151628aed2a6abf7158809cf4f3c"), {}, {}, {}, false).data)
          == "3925841d02dc09fbdc118597196a0b32");
}

void testBuildPresent()
{
    // Khóa đi theo state trong Previous Round thứ hai, chia lại hình dạng bằng node State.
    Bench bench;
    Graph& graph = bench.graph;
    const auto& types = builtinNodes();
    const auto S = ValueType::State;
    const auto shaped = [&](int length, int bits) {
        const NodeId id = bench.add("State");
        Node& node = *graph.find(id);
        node.setChoice(0, 0);
        node.setChoice(1, bits == 1 ? 0 : 1);
        node.setNumber(0, length);
        return id;
    };
    const std::string box = "BOX = [0xC, 5, 6, 0xB, 9, 0, 0xA, 0xD, 3, 0xE, 0xF, 8, 4, 7, 1, 2]\n";
    const NodeId plain = bench.add("Hex"), key = bench.add("Hex"), start = shaped(64, 1), view = bench.add("Hex");
    graph.find(plain)->setLocal(0, Bytes(8));
    graph.find(key)->setLocal(0, Bytes(10));
    const NodeId roundKey = addCode(bench, {{"key", ValueType::Bytes}}, {{"k", S}}, "def transform(key):\n    return {'k': State.load(key[:8], 64, 1)}\n");
    const NodeId add = bench.add("XOR"), nibbles = shaped(16, 4), bits = shaped(64, 1);
    const NodeId sub = addCode(bench, {{"s", S}}, {{"out", S}}, box + "def transform(s):\n    out = s.copy()\n    for i in range(len(s)):\n        out[i] = BOX[s[i]]\n    return {'out': out}\n");
    const NodeId permute = addCode(bench, {{"s", S}}, {{"out", S}},
                                   "def transform(s):\n    out = s.copy()\n    # the paper counts bits from the right: bit i is s[-1 - i]\n    for i in range(64):\n"
                                   "        out[-1 - (63 if i == 63 else 16 * i % 63)] = s[-1 - i]\n    return {'out': out}\n");
    const NodeId update = addCode(bench, {{"key", ValueType::Bytes}, {"n", ValueType::Number}}, {{"out", ValueType::Bytes}},
                                  box + "def transform(key, n):\n    k = rotl(int.from_bytes(key, 'big'), 61, 80)\n    k = BOX[k >> 76] << 76 | k & (1 << 76) - 1\n"
                                  "    return {'out': (k ^ (n + 1) << 15).to_bytes(10, 'big')}\n");
    const NodeId lastKey = addCode(bench, {{"key", ValueType::Bytes}}, {{"k", S}}, "def transform(key):\n    return {'k': State.load(key[:8], 64, 1)}\n");
    const NodeId finish = bench.add("XOR");
    CHECK(graph.connect(plain, 0, start, 0) && graph.connect(start, 0, add, 0) && graph.connect(key, 0, roundKey, 0) && graph.connect(key, 0, update, 0)
          && graph.connect(roundKey, 0, add, 1) && graph.connect(add, 0, nibbles, 0) && graph.connect(nibbles, 0, sub, 0) && graph.connect(sub, 0, bits, 0)
          && graph.connect(bits, 0, permute, 0) && graph.connect(permute, 0, finish, 0) && graph.connect(update, 0, lastKey, 0)
          && graph.connect(lastKey, 0, finish, 1) && graph.connect(finish, 0, view, 0));
    const NodeId group = makeGroup(graph, bench.placed, {roundKey, add, nibbles, sub, bits, permute, update}, types).id;
    const NodeId keptState = addInside(bench, group, "Previous Round"), keptKey = addInside(bench, group, "Previous Round"), counter = addInside(bench, group, "Round Number");
    choose(*graph.find(keptState), "State");
    const Link stateIn = *graph.linkTo(add, 0), keyIn = *graph.linkTo(update, 0);
    for (const auto& [to, port] : {std::pair{add, 0}, {update, 0}, {roundKey, 0}})
        graph.disconnect(to, port);
    CHECK(graph.connect(stateIn.from, stateIn.fromPort, keptState, 0) && graph.connect(keptState, 0, add, 0) && graph.connect(permute, 0, keptState, 1));
    CHECK(graph.connect(keyIn.from, keyIn.fromPort, keptKey, 0) && graph.connect(keptKey, 0, update, 0) && graph.connect(keptKey, 0, roundKey, 0)
          && graph.connect(update, 0, keptKey, 1) && graph.connect(counter, 0, update, 1));
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    out.setChoice(0, 1);
    out.setNumber(0, 31);
    finishRepeats(graph, bench.placed);
    CHECK(hex(graph.find(view)->outputValue(0)) == "5579c1387b228445");
}

void testBuildChaCha()
{
    // Một khối ChaCha20, mười vòng kép, theo RFC 8439 mục 2.3.2.
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId start = addCode(bench, {{"key", ValueType::Bytes}, {"nonce", ValueType::Bytes}, {"counter", ValueType::Number}}, {{"s", ValueType::State}},
                                 "def transform(key, nonce, counter):\n    data = b'expand 32-byte k' + key + counter.to_bytes(4, 'little') + nonce\n"
                                 "    return {'s': State.load(data, 16, 32, order='little')}\n");
    const NodeId rounds = bench.add("Function");
    graph.find(rounds)->setStored(writeFunction(example("ChaCha20 double round")));
    trustCode(graph.find(rounds)->codeKey());
    const NodeId sum = addCode(bench, {{"a", ValueType::State}, {"b", ValueType::State}}, {{"out", ValueType::Bytes}},
                               "def transform(a, b):\n    for i in range(16):\n        a[i] += b[i]\n    return {'out': a.to_bytes()}\n");
    Bytes key(32);
    for (std::size_t i = 0; i < key.size(); ++i)
        key[i] = static_cast<std::uint8_t>(i);
    graph.find(start)->setLocal(0, key);
    graph.find(start)->setLocal(1, unhex("000000090000004a00000000"));
    graph.find(start)->setLocal(2, toBytes("1"));
    CHECK(graph.connect(start, 0, rounds, 0) && graph.connect(rounds, 0, sum, 0) && graph.connect(start, 0, sum, 1));
    const NodeId group = makeGroup(graph, bench.placed, {rounds}, builtinNodes()).id;
    const NodeId previous = addInside(bench, group, "Previous Round");
    choose(*graph.find(previous), "State");
    const Link into = *graph.linkTo(rounds, 0);
    graph.disconnect(rounds, 0);
    CHECK(graph.connect(into.from, into.fromPort, previous, 0) && graph.connect(previous, 0, rounds, 0) && graph.connect(rounds, 0, previous, 1));
    Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
    out.setChoice(0, 1);
    out.setNumber(0, 10);
    finishRepeats(graph, bench.placed);
    CHECK(hex(graph.find(sum)->outputValue(0))
          == "10f1e7e4d13b5915500fdd1fa32071c4c7d1f4c733c068030422aa9ac3d46c4ed2826446079faa0914c2d705d98b02a2b5129cd1de164eb9cbd083e8a2503c4e");
}

}  // namespace

void functionTests()
{
    testFunctionValues();
    testFunctionState();
    testFunctionErrors();
    testFunctionNode();
    testFunctionExamples();
    testFunctionRounds();
    testCodeTrust();
    testBuildAes();
    testBuildPresent();
    testBuildChaCha();
}
