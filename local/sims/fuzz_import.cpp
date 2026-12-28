#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <random>
#include <csignal>
#include <execinfo.h>
#include "nlohmann/json.hpp"
#include "project/samples.h"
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

static void crashed(int sig) { void* f[60]; const int n = backtrace(f, 60); std::fflush(stdout); backtrace_symbols_fd(f, n, 1); std::signal(sig, SIG_DFL); raise(sig); }

int main()
{
    for (int sig : {SIGSEGV, SIGABRT, SIGILL, SIGFPE, SIGTRAP}) std::signal(sig, crashed);
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontDefaultVector();
    ImGui_ImplNullPlatform_Init();
    ImGui_ImplNullRender_Init();
    {
        applyStyle(); Editor editor(builtinNodes(), "cfg/fuzz_import/settings.json");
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
        // File project hỏng có cấu trúc: đổi id, nhóm, port, loại node... rồi mở. Phải báo lỗi hoặc mở được, không được crash.
        std::mt19937 rng(std::getenv("SEED") ? std::strtoul(std::getenv("SEED"), nullptr, 10) : 1); const double seconds = std::getenv("SECONDS_") ? std::atof(std::getenv("SECONDS_")) : 10;
        const auto r = [&](int n) { return n <= 0 ? 0 : int(rng() % unsigned(n)); }; using nlohmann::json;
        const auto t0 = std::chrono::steady_clock::now(); long long step = 0, opened = 0; std::map<std::string, int> why;
        std::vector<json> bases; for (const Sample& s : samples()) bases.push_back(json::parse(s.project));
        const auto value = [&]() -> json { switch (r(12)) { case 0: return nullptr; case 1: return -1; case 2: return 0; case 3: return r(14); case 4: return r(14); case 5: return 1e300; case 6: return "x"; case 7: return json::array(); case 8: return json::object(); case 9: return true; case 10: return 99999999999LL; default: return r(14); } };
        for (; std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < seconds; ++step) {
            json root = bases[r((int)bases.size())];
            for (int i = r(3); i >= 0; --i) {
                auto& nodes = root["nodes"]; auto& links = root["links"]; if (!nodes.is_array() || nodes.empty() || !links.is_array() || links.empty()) break;
                json& n = nodes[r((int)nodes.size())]; json& l = links[r((int)links.size())]; json& m = nodes[r((int)nodes.size())];
                switch (r(12)) {
                case 0: n["group"] = m["id"]; break; case 1: n.erase("group"); break; case 2: n["type"] = builtinNodes()[r((int)builtinNodes().size())].name; break;
                case 3: { l["from"] = m["id"]; break; } case 4: { l["to"] = m["id"]; break; } case 5: { json c = l; c["to"] = n["id"]; c["input"] = "port 1"; links.push_back(c); break; }
                case 6: nodes.erase(nodes.begin() + r((int)nodes.size())); break; case 7: { json c = n; c["id"] = 50 + r(20); nodes.push_back(c); break; }
                case 8: { if (n.empty()) break; auto it = n.begin(); std::advance(it, r((int)n.size())); *it = value(); break; } case 9: { if (l.empty()) break; auto it = l.begin(); std::advance(it, r((int)l.size())); *it = value(); break; }
                case 10: { auto it = root.begin(); std::advance(it, r((int)root.size())); *it = value(); break; }
                default: { n["stored"] = r(2) ? "00" : "ff01"; n["group"] = r(20); } }
            }
            if (r(3) == 0) for (int i = r(4); i >= 0; --i) root["watched"].push_back({{"node", 1 + r(14)}, {"port", r(9) == 0 ? value() : json(r(20))}});
            std::string text = root.dump(1);
            if (r(4) == 0) for (int i = r(4); i >= 0; --i) { const int at = r((int)text.size()); if (r(3) == 0) text.erase(at, 1 + r(40)); else text[at] = r(2) ? char(r(256)) : "0123456789-.eE\"{}[],:"[r(22)]; if (text.empty()) break; }
            std::ofstream("last.json") << text;
            std::optional<Project> p; try { p = importProject(text, builtinNodes()); } catch (const std::exception& e) { ++why[std::string(e.what()).substr(0, 48)]; }
            if (p) { ++opened; editor.applyProject(std::move(*p)); frame(2); if (!editor.placed_.empty()) { editor.goTo(editor.placed_[r((int)editor.placed_.size())].id); frame(2); editor.selectAll(); frame(1); if (r(4) == 0) { editor.removeSelected(); frame(1); editor.undo(); frame(1); } (void)editor.projectText(); } }
        }
        std::printf("%lld steps, %lld opened\n", step, opened); for (auto& [w, n] : why) std::printf("  %6d %s\n", n, w.c_str());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
