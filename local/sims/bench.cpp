#include <cstring>
#include <cmath>
#include <set>
#include <fstream>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <set>
#include <filesystem>
#include "core/graph.h"
#include "core/evaluator.h"
#include "core/registry.h"
#include "editor/hex_edit.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <ctime>
#include "editor/theme.h"
#include "project/project.h"
#include "project/group.h"
#include "project/settings.h"
#include <utility>
#include "project/project.h"
#include "project/settings.h"
#include <utility>
#include <chrono>
#include <sys/resource.h>
#define private public
#include "editor/editor.h"
#undef private
#include "imgui_impl_null.h"
#include "nodes/nodes.h"
#include "editor/node_view.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("line %d FAILED: %s\n", __LINE__, #c); ++failures; } } while (false)

static Editor* E;
static void frame(int n = 1)
{
    for (int i = 0; i < n; ++i) {
        ImGui_ImplNullRender_NewFrame();
        ImGui_ImplNullPlatform_NewFrame();
        ImGui::NewFrame();
        E->frame(1.0f);
        ImGui::Render();
        ImGui_ImplNullRender_RenderDrawData(ImGui::GetDrawData());
    }
}
static void move(float x, float y) { ImGui::GetIO().AddMousePosEvent(x, y); frame(2); }
static void down() { ImGui::GetIO().AddMouseButtonEvent(0, true); frame(2); }
static void up() { ImGui::GetIO().AddMouseButtonEvent(0, false); frame(2); }
static void click(float x, float y) { frame(30); move(x, y); down(); up(); }
static void drag(float x0, float y0, float x1, float y1) { frame(30); move(x0, y0); down(); move((x0 + x1) / 2, (y0 + y1) / 2); move(x1, y1); up(); }
static void key(ImGuiKey k) { ImGui::GetIO().AddKeyEvent(k, true); frame(2); ImGui::GetIO().AddKeyEvent(k, false); frame(2); }
static void type(const char* s) { for (; *s; ++s) { ImGui::GetIO().AddInputCharacter(*s); frame(1); } frame(2); }

int main()
{
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontDefaultVector();
    ImGui_ImplNullPlatform_Init();
    ImGui_ImplNullRender_Init();
    {
        applyStyle(); Editor editor(builtinNodes(), "cfg/bench/settings.json");
        E = &editor;
        frame(3);
        const float ox = 230;
        auto& g = editor.graph_;
        auto pos = [&](int id) { for (auto& p : editor.placed_) if (p.id == id) return p.pos; return ImVec2(-1, -1); };
        auto rclick = [&](float x, float y) { frame(30); move(x, y); ImGui::GetIO().AddMouseButtonEvent(1, true); frame(2); ImGui::GetIO().AddMouseButtonEvent(1, false); frame(3); };
        auto popup = [&] { return ImGui::GetCurrentContext()->OpenPopupStack.Size > 0; };
        auto item = [&](int row) {  // 0 Duplicate, 1 Disconnect, 2 Delete
            ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window;
            const float h = ImGui::GetTextLineHeightWithSpacing();
            click(w->Pos.x + 20, row < 2 ? w->Pos.y + 21 + (row + 2) * h : w->Pos.y + w->Size.y - 14); };


        auto make = [&](const char* name, float x, float y) { const auto& t = builtinNodes(); for (int i = 0; i < (int)t.size(); ++i) if (t[i].name == name) { editor.addNode(i, ImVec2(x, y)); return editor.placed_.back().id; } std::printf("no type %s\n", name); ++failures; return NodeId(0); };
        auto ctrl = [&](ImGuiKey k, bool shift = false) { auto& io = ImGui::GetIO(); io.AddKeyEvent(ImGuiMod_Ctrl, true); if (shift) io.AddKeyEvent(ImGuiMod_Shift, true); io.AddKeyEvent(k, true); frame(2); io.AddKeyEvent(k, false); io.AddKeyEvent(ImGuiMod_Shift, false); io.AddKeyEvent(ImGuiMod_Ctrl, false); frame(2); };
        auto at = [&](NodeId id) { const auto& p = editor.placedOf(id); ImGuiWindow* c = ImGui::FindWindowByName("Canvas"); const float z = editor.worldScale(); return ImVec2(c->Pos.x + (editor.pan_.x + p.pos.x) * z, c->Pos.y + (editor.pan_.y + p.pos.y) * z); };

        (void)ox; (void)pos; (void)rclick; (void)popup; (void)item; (void)ctrl; (void)at;
        using Clock = std::chrono::steady_clock;
        const auto ms = [](auto&& work, int times) { const auto t = Clock::now(); for (int i = 0; i < times; ++i) work(); return std::chrono::duration<double, std::milli>(Clock::now() - t).count() / times; };
        const auto memory = [] { std::ifstream f("/proc/self/status"); std::string l; while (std::getline(f, l)) if (l.starts_with("VmRSS")) return std::stol(l.substr(6)) / 1024; return 0L; };
        const auto clear = [&] { editor.selectAll(); editor.removeSelected(); editor.selection_.clear(); frame(3); };
        const auto settle = [&] { for (bool busy = true; busy;) { editor.evaluateAll(); busy = false; for (const auto& [id, node] : g.nodes()) busy = busy || node->busy(); } };
        editor.settings_.flow = FlowMode::OnChange;
        const auto idle = [&](const char* what) {
            frame(60);  // hiệu ứng dây tắt hẳn
            std::printf("%-34s frame %7.2f ms   evaluate %6.2f   history %6.2f\n", what, ms([] { frame(); }, 40), ms([&] { editor.evaluateAll(); }, 40), ms([&] { editor.recordHistory(); }, 40));
        };
        for (const int count : {500, 2000}) {
            if (std::getenv("BIG")) break;
            // Các chuỗi Text -> Hash -> Hex -> Encode -> Text.
            const char* names[] = {"Text", "Hash", "Hex", "Encode", "Text"};
            NodeId last = 0;
            for (int i = 0; i < count; ++i) {
                const NodeId id = make(names[i % 5], static_cast<float>(i % 40) * 260.0f, static_cast<float>(i / 40) * 260.0f);
                if (i % 5 != 0) CHECK(g.connect(last, 0, id, 0)); else g.find(id)->setLocal(0, toBytes("some text " + std::to_string(i)));
                last = id;
            }
            editor.selection_.clear();
            if (std::getenv("FRAMES")) { if (count == 2000) frame(300); clear(); continue; }
            if (std::getenv("PARTS")) {  // từng phần việc của một khung hình
                frame(60);
                const auto part = [&](const char* what, auto&& work) { std::printf("  %-28s %6.3f ms\n", what, ms(work, 20)); };
                part("evaluateAll", [&] { editor.evaluateAll(); });
                part("evaluate", [&] { evaluate(g); });
                part("dropHiddenLinks", [&] { g.dropHiddenLinks(); });
                part("projectNodes", [&] { (void)editor.projectNodes(); });
                part("recordHistory", [&] { editor.recordHistory(); });
                part("isModified", [&] { (void)editor.isModified(); });
                part("failingNodes", [&] { (void)editor.failingNodes(); });
                part("viewOf all", [&] { for (auto& p : editor.placed_) (void)editor.viewOf(p); });
                part("purposeOf all", [&] { for (auto& p : editor.placed_) (void)purposeOf(g, p.id); });
                part("layoutNode all", [&] { for (auto& p : editor.placed_) (void)layoutNode(editor.viewOf(p), editor.theme_, p.pos, 1.0f); });
                part("boxOf links", [&] { for (auto& l : g.links()) { (void)boxOf(g, editor.placed_, l.from, false); (void)boxOf(g, editor.placed_, l.to, true); } });
                part("whole frame", [] { frame(); });
                clear();
                continue;
            }
            const std::string n = std::to_string(count) + " nodes, ";
            editor.setZoom(1.0f, ImVec2(0, 0)); idle((n + "100% zoom").c_str());
            editor.fitView(); idle((n + "all in view").c_str());
            editor.setZoom(1.0f, ImVec2(0, 0)); editor.selection_ = {last}; idle((n + "one selected").c_str());
            { std::set<NodeId> same; const int kind = editor.placedOf(last).type; for (auto& q : editor.placed_) if (q.type == kind) same.insert(q.id); editor.selection_ = same; idle((n + std::to_string(same.size()) + " alike selected").c_str()); for (auto& q : editor.placed_) same.insert(q.id); editor.selection_ = same; idle((n + "all selected").c_str()); editor.selection_ = {last}; }
            const NodeId first = editor.placed_.front().id;
            int k = 0;
            std::printf("%-34s frame %7.2f ms\n", (n + "typing in a node").c_str(), ms([&] { g.find(first)->setLocal(0, toBytes("x" + std::to_string(++k))); frame(); }, 20));
            std::printf("%-34s frame %7.2f ms\n", (n + "dragging a node").c_str(), ms([&] { for (auto& p : editor.placed_) if (p.id == last) p.pos.x += 1; frame(); }, 20));
            clear();
        }
        if (!std::getenv("PARTS") && !std::getenv("FRAMES")) {
            { std::ofstream f("big.bin", std::ios::binary); std::vector<char> block(1 << 20); for (int i = 0; i < 100; ++i) { for (std::size_t k = 0; k < block.size(); ++k) block[k] = static_cast<char>((k * 2654435761u + static_cast<unsigned>(i)) >> 13); f.write(block.data(), static_cast<std::streamsize>(block.size())); } }
            const long base = memory();
            const NodeId file = make("Read File", 0, 0); NodeId last = file;
            NodeId chain[6];
            const char* names[] = {"Hex", "Text", "Hex", "Branch", "Flip Bits", "Hex"};
            g.find(file)->setLocal(0, toBytes(std::filesystem::absolute("big.bin").string()));
            std::printf("100 MB: read file                  %7.1f ms\n", ms(settle, 1));
            const NodeId yes = make("Test Data", 0, 300); g.find(yes)->setLocal(0, toBytes("x")); g.find(yes)->setChoice(0, 1); g.find(yes)->setLocal(1, toBytes("x"));
            for (int i = 0; i < 6; ++i) { chain[i] = make(names[i], 250.0f * static_cast<float>(i + 1), 0); if (i == 3) { g.connect(yes, 0, chain[i], 0); CHECK(g.connect(last, 0, chain[i], 1)); } else CHECK(g.connect(last, 0, chain[i], 0)); last = chain[i]; }
            std::printf("100 MB: Hex>Text>Hex>Branch>Flip>Hex %5.1f ms\n", ms(settle, 1));
            std::printf("100 MB: memory used                %7ld MB\n", memory() - base);
            CHECK(g.find(chain[5])->outputValue(0).size() == std::size_t(100) << 20);
            if (failures) for (const NodeId id : chain) std::printf("%s %zu bytes, %s%s | ", g.find(id)->title().c_str(), g.find(id)->outputs().empty() ? 0 : g.find(id)->outputValue(0).size(), g.find(id)->error().c_str(), g.find(id)->status().c_str()); std::puts("");
            editor.selection_.clear(); idle("100 MB, nothing selected");
            editor.selection_ = {chain[0]}; idle("100 MB, Hex selected");
            editor.selection_ = {chain[1]}; idle("100 MB, Text selected");
            editor.selection_.clear();
            for (const char* name : {"Hash", "Byte Statistics", "Encode", "AES Encrypt", "Length", "Compare", "XOR"}) {
                const NodeId id = make(name, 0, 600);
                for (int i = 0; i < 2 && i < (int)g.find(id)->inputs().size(); ++i) if (std::string(name) != "AES Encrypt" || i == 0) g.connect(file, 0, id, i);
                if (std::string(name) == "AES Encrypt") { g.find(id)->setLocal(1, Bytes(32, 1)); g.find(id)->setLocal(2, Bytes(12, 1)); }
                editor.selection_.clear();
                const double longest = [&] { double most = 0; const auto t0 = Clock::now(); do { most = std::max(most, ms([] { frame(); }, 1)); } while (g.find(id)->busy() || Clock::now() - t0 < std::chrono::milliseconds(100)); std::printf("100 MB: %-12s done in %7.1f ms, ", name, std::chrono::duration<double, std::milli>(Clock::now() - t0).count()); frame(3); return most; }();
                std::printf("longest frame %7.1f ms  %s\n", longest, g.find(id)->error().c_str());
            }
            std::printf("memory now %ld MB\n", memory() - base);
        }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
