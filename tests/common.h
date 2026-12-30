#pragma once

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include <unistd.h>

#include "core/evaluator.h"
#include "core/inspect.h"
#include "nodes/nodes.h"
#include "project/history.h"
#include "project/project.h"
#include "project/repeat.h"

// Những gì các file test dùng chung.

namespace fs = std::filesystem;

inline int failures = 0;

#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            std::printf("%s:%d: FAILED %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                   \
        }                                                                 \
    } while (false)

// Mỗi file chạy các test của nó trong một hàm.
void coreTests();
void cryptoTests();
void bytesTests();
void logicTests();
void analysisTests();
void groupTests();
void repeatTests();
void projectTests();
void historyTests();
void canvasTests();
void functionTests();
void designTests();
void protocolTests();

template <class T>
NodeId add(Graph& graph)
{
    return graph.add(std::make_unique<T>());
}

inline fs::path tempDir()
{
    static const fs::path dir = [] {
        // Kèm pid để hai bản build chạy test cùng lúc không xóa file của nhau.
        const fs::path d = fs::temp_directory_path() / ("xorbench_tests_" + std::to_string(getpid()));
        fs::remove_all(d);
        fs::create_directories(d);
        return d;
    }();
    return dir;
}

inline void writeFile(const fs::path& path, const std::string& content)
{
    std::ofstream(path, std::ios::binary) << content;
}

inline std::string readFile(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

inline int typeNamed(const std::string& name)
{
    const auto& types = builtinNodes();
    return static_cast<int>(std::find_if(types.begin(), types.end(), [&](const NodeType& t) { return t.name == name; })
                            - types.begin());
}

inline std::string hex(const Bytes& bytes)
{
    std::string text;
    char buffer[4];
    for (const auto b : bytes) {
        std::snprintf(buffer, sizeof buffer, "%02x", static_cast<unsigned>(b));
        text += buffer;
    }
    return text;
}

inline void choose(Node& node, const std::string& option)
{
    const auto& options = node.choices()[0].options;
    for (int i = 0; i < static_cast<int>(options.size()); ++i) {
        if (options[i] == option) {
            node.setChoice(0, i);
            return;
        }
    }
    CHECK(!"unknown option");
}

inline Bytes unhex(const std::string& text)
{
    Bytes bytes;
    for (std::size_t i = 0; i < text.size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(std::stoi(text.substr(i, 2), nullptr, 16)));
    return bytes;
}

struct AesResult {
    std::string error;
    Bytes data;
    Bytes tag;
};

inline AesResult aes(bool encrypt, const std::string& mode, const Bytes& data, const Bytes& key, const Bytes& iv,
              const Bytes& aad = {}, const Bytes& tag = {}, bool padding = true)
{
    Graph graph;
    Node& node = *graph.find(encrypt ? add<AesEncryptNode>(graph) : add<AesDecryptNode>(graph));
    choose(node, mode);
    node.setToggle(0, padding);
    node.setLocal(0, data);
    node.setLocal(1, key);
    node.setLocal(2, iv);
    node.setLocal(3, aad);
    if (!encrypt)
        node.setLocal(4, tag);
    evaluate(graph);
    return {node.error(), node.outputValue(0), encrypt ? node.outputValue(1) : Bytes{}};
}

// Tính một node đứng riêng với các input cho trước.
struct Run {
    std::string error;
    std::vector<Bytes> out;
};

inline Run run(std::unique_ptr<Node> made, const std::vector<Bytes>& inputs, const std::vector<int>& selected = {},
        const Bytes& stored = {})
{
    Graph graph;
    const std::size_t outputs = made->outputs().size();
    Node& node = *graph.find(graph.add(std::move(made)));
    for (int i = 0; i < static_cast<int>(selected.size()); ++i)
        node.setChoice(i, selected[i]);
    for (int i = 0; i < static_cast<int>(inputs.size()); ++i)
        node.setLocal(i, inputs[i]);
    node.setStored(stored);
    evaluate(graph);
    Run result{node.error(), {}};
    for (int i = 0; i < static_cast<int>(outputs); ++i)
        result.out.push_back(node.outputValue(i));
    return result;
}

// Bấm Generate, chờ xong, trả về {private, public}.
inline std::vector<Bytes> generate(std::unique_ptr<Node> made, int choice = -1)
{
    Graph graph;
    Node& node = *graph.find(graph.add(std::move(made)));
    if (choice >= 0)
        node.setChoice(0, choice);
    evaluate(graph);
    CHECK(node.outputValue(0).empty());
    node.runAction();
    while (node.busy()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        evaluate(graph);
    }
    evaluate(graph);
    CHECK(node.error().empty());
    CHECK(node.status().empty());
    CHECK(!node.outputValue(0).empty() && !node.outputValue(1).empty());
    return {node.outputValue(0), node.outputValue(1)};
}

inline const Bytes yes = boolBytes(true);

inline const Bytes no = boolBytes(false);

using Number64 = std::optional<std::int64_t>;

// Một graph có lịch sử, thao tác giống như editor.
struct Bench {
    Graph graph;
    std::vector<ProjectNode> placed;
    History history;

    NodeId add(const std::string& name, float x = 0)
    {
        const auto& types = builtinNodes();
        const auto it = std::find_if(types.begin(), types.end(), [&](const NodeType& t) { return t.name == name; });
        const NodeId id = graph.add(it->make());
        placed.push_back({id, static_cast<int>(it - types.begin()), x, 0});
        return id;
    }
    void remove(NodeId id)
    {
        graph.remove(id);
        std::erase_if(placed, [id](const ProjectNode& p) { return p.id == id; });
    }
    void record()
    {
        evaluate(graph);
        history.record(graph, placed);
    }
    void undo()
    {
        history.undo(graph, placed, builtinNodes());
        evaluate(graph);
    }
    void redo()
    {
        history.redo(graph, placed, builtinNodes());
        evaluate(graph);
    }
};

// Chờ mọi việc chạy nền trong graph xong.
inline void finishJobs(Graph& graph)
{
    const auto busy = [&] {
        evaluate(graph);
        return std::any_of(graph.nodes().begin(), graph.nodes().end(), [](const auto& n) { return n.second->busy(); });
    };
    while (busy())
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

// Chạy tới khi mọi nhóm lặp xong.
inline void finishRepeats(Graph& graph, const std::vector<ProjectNode>& placed)
{
    const auto busy = [&] {
        evaluateGroups(graph, placed, builtinNodes());
        return std::any_of(graph.nodes().begin(), graph.nodes().end(), [](const auto& n) { return n.second->busy(); });
    };
    while (busy())
        std::this_thread::sleep_for(std::chrono::microseconds(200));
}

// Thêm một node vào bên trong nhóm.
inline NodeId addInside(Bench& bench, NodeId group, const std::string& name)
{
    const NodeId id = bench.add(name);
    bench.placed.back().group = group;
    return id;
}
