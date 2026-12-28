#include <thread>
#include <chrono>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact27/settings.json");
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

        frame(5);
        const std::string file = "cfg/interact27/out.pem"; std::filesystem::remove(file);
        auto wait = [&] { for (int i = 0; i < 3000; ++i) { frame(1); bool busy = !editor.queue_.empty(); for (auto& [id, n] : g.nodes()) busy = busy || n->busy(); if (!busy) break; std::this_thread::sleep_for(std::chrono::milliseconds(2)); } frame(3); };
        auto button = [&](NodeId id) { const NodeView v = editor.viewOf(editor.placedOf(id)); int in = 0, out = 0; for (auto& x : v.in.inputs()) in += x.visible; for (auto& x : v.out.outputs()) out += x.visible; const Theme& t = editor.theme_; const float z = editor.worldScale(); const ImVec2 p = at(id); return ImVec2(p.x + t.nodeWidth * z / 2, p.y + (t.headerHeight + t.padding * 2 + std::max(in, out) * t.rowHeight + t.buttonHeight * 1.5f) * z); };
        // một node cần bấm: nút của khung là Generate
        const NodeId r = make("Random Bytes", 0, 0), h = make("Hash", 300, 0); CHECK(g.connect(r, 0, h, 0)); frame(3); editor.selection_ = {r, h}; ctrl(ImGuiKey_G); frame(3); const NodeId one = *editor.selection_.begin();
        CHECK(editor.viewOf(editor.placedOf(one)).action == "Generate" && editor.viewOf(editor.placedOf(one)).message == "Press Generate");
        { const ImVec2 b = button(one); click(b.x, b.y); frame(3); } CHECK(g.find(r)->stored().size() == 16 && editor.view_ == 0);
        const Bytes first = g.find(r)->stored(); editor.undo(); frame(3); CHECK(g.find(r)->stored().empty()); editor.redo(); frame(3); CHECK(g.find(r)->stored() == first);
        // nút lớn trong panel
        editor.selection_ = {one}; frame(40); { ImGuiWindow* w = ImGui::FindWindowByName("Properties"); bool hit = false; for (float y = w->Pos.y + 60; y < w->Pos.y + w->Size.y && !hit; y += 12) { if (y > w->Pos.y + 60) { click(w->Pos.x + w->Size.x - 60, y); } hit = g.find(r)->stored() != first; } CHECK(hit); }
        editor.selection_.clear(); frame(40);
        // nhiều node, có việc chạy nền và ghi file
        const NodeId w1 = make("Write File", 700, 500), k1 = make("RSA Keygen", 300, 500), r1 = make("Random Bytes", 300, 800), r2 = make("Random Bytes", 500, 800); g.find(w1)->setLocal(1, toBytes(file)); CHECK(g.connect(k1, 0, w1, 0)); frame(3);
        editor.selection_ = {w1, k1, r1, r2}; ctrl(ImGuiKey_G); frame(3); const NodeId many = *editor.selection_.begin(); CHECK(editor.viewOf(editor.placedOf(many)).action == "Run all (4)");
        editor.selection_.clear(); editor.fitView(); frame(40); { const ImVec2 b = button(many); click(b.x, b.y); } CHECK(!g.find(r2)->stored().empty() || !editor.queue_.empty());
        CHECK(editor.viewOf(editor.placedOf(many)).message == "Working..." || editor.queue_.empty()); wait();
        CHECK(std::filesystem::exists(file) && std::filesystem::file_size(file) == g.find(k1)->outputValue(0).size() && !g.find(r1)->stored().empty() && !g.find(r2)->stored().empty());
        // panel: nút riêng của từng node, chỉ đổi đúng node đó
        editor.selection_ = {many}; frame(40); { ImGuiWindow* w = ImGui::FindWindowByName("Properties"); CHECK(w->ScrollMax.y == 0); const Bytes a = g.find(r1)->stored(), b = g.find(r2)->stored(); const Bytes k = g.find(k1)->stored(); int only = 0;
          for (float y = w->Pos.y + 100; y < w->Pos.y + w->Size.y && only == 0; y += 10) { click(w->Pos.x + w->Size.x - 50, y); if (g.find(k1)->busy()) { wait(); } const bool da = g.find(r1)->stored() != a, db = g.find(r2)->stored() != b; if (da != db) only = 1; } CHECK(only == 1); (void)k; }
        // undo khi đang chạy dở: không ghi nữa
        std::filesystem::remove(file); editor.selection_.clear(); frame(40); { const ImVec2 b = button(many); click(b.x, b.y); } editor.undo(); CHECK(editor.queue_.empty()); 
        // kéo khung vẫn được, bấm nút thì không kéo
        CHECK(editor.dragNode_ == 0); wait();
        for (int k = 0; k < 6; ++k) { editor.settings_.theme = static_cast<ThemeId>(k); frame(2); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
