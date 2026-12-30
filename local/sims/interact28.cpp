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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact28/settings.json");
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

        frame(5); auto panel = [&] { return ImGui::FindWindowByName("Properties"); };
        const NodeId h = make("Hex", 0, 0), s = make("Hash", 300, 0), v = make("Hex", 700, 0); g.find(h)->setLocal(0, {1, 2}); CHECK(g.connect(h, 0, s, 0) && g.connect(s, 0, v, 0)); frame(3);
        editor.selection_ = {s}; ctrl(ImGuiKey_G); frame(3); const NodeId group = *editor.selection_.begin(); Node& in = *g.find(endOf(g, editor.placed_, group, GroupRole::Inputs)); Node& out = *g.find(endOf(g, editor.placed_, group, GroupRole::Outputs));
        frame(40);
        // mở nhóm, thêm Previous Round từ code, nối bốn dây bằng chuột: dây cuối nối ngược về next
        const NodeId inId = endOf(g, editor.placed_, group, GroupRole::Inputs); editor.openGroup_ = group; editor.selection_.clear(); frame(5); const NodeId prev = make("Previous Round", 300, 260); CHECK(editor.placedOf(prev).group == group); editor.selection_.clear(); editor.fitView(); frame(40);
        auto port = [&](NodeId id, bool input, int row) { const ImVec2 p = at(id); const Theme& t = editor.theme_; const float z = editor.worldScale(); return ImVec2(p.x + (input ? 2 : t.nodeWidth - 2) * z, p.y + (t.headerHeight + t.padding + t.rowHeight * (row + 0.5f)) * z); };
        auto wire = [&](NodeId from, NodeId to, int i) { const ImVec2 a = port(from, false, 0), b = port(to, true, i); drag(a.x, a.y, b.x, b.y); frame(2); const Link* l = g.linkTo(to, i); CHECK(l && l->from == from); };
        wire(inId, prev, 0); wire(prev, s, 0); wire(s, prev, 1); CHECK(!g.connect(s, 0, s, 0)); editor.undo(); frame(2); CHECK(!g.linkTo(prev, 1)); editor.redo(); frame(2); CHECK(g.linkTo(prev, 1));
        for (int k = 0; k < 4; ++k) { editor.settings_.wire = static_cast<decltype(editor.settings_.wire)>(k); frame(2); }  // mọi dạng dây vẽ được dây ngược
        editor.selection_ = {prev}; frame(20); CHECK(g.find(prev)->status() == "Turn on Repeat in its group"); editor.openGroup_ = 0; frame(3); editor.fitView(); editor.selection_ = {group}; frame(40);
        // chọn Repeat trong panel bằng chuột: mở combo rồi chọn dòng thứ hai
        bool on = false; float found = 0; for (float y = 60; y < 300 && !on; y += 8) { click(panel()->Pos.x + 100, y); if (popup()) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; if (w) click(w->Pos.x + 30, w->Pos.y + 10 + ImGui::GetTextLineHeightWithSpacing() * 1.4f); frame(3); on = out.choices()[0].selected == 1; found = y; } } CHECK(on);
        // số vòng gõ trong panel
        bool typed = false; for (float y = found + 24; y < 400 && !typed; y += 8) { click(panel()->Pos.x + 100, y); if (ImGui::GetIO().WantTextInput) { ctrl(ImGuiKey_A); type("60000"); typed = out.numbers()[0].value == 60000; } } CHECK(typed);
        // Máy bận thì lượt tính của số đang gõ dở ("600") dừng chậm hơn vài frame.
        for (int i = 0; i < 1000 && editor.viewOf(editor.placedOf(group)).message.find(" of 60000") == std::string::npos; ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
        frame(3); CHECK(out.busy()); { const NodeView w = editor.viewOf(editor.placedOf(group)); CHECK(w.action == "Stop" && w.canAct && w.message.find(" of 60000") != std::string::npos); std::printf("%s\n", w.message.c_str()); }
        // mọi frame vẫn nhanh khi đang lặp
        { double worst = 0; for (int i = 0; i < 100; ++i) { const auto t = std::chrono::steady_clock::now(); frame(1); worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count()); } std::printf("worst frame %.1f ms\n", worst); }
        // nút Stop trên khung, rồi Run again
        auto button = [&](NodeId id) { const Theme& t = editor.theme_; const float z = editor.worldScale(); const ImVec2 p = at(id); return ImVec2(p.x + t.nodeWidth * z / 2, p.y + (t.headerHeight + t.padding * 2 + t.rowHeight + t.buttonHeight * 1.5f) * z); };
        out.setNumber(0, 100000); frame(3); { const ImVec2 b = button(group); click(b.x, b.y); } for (int i = 0; i < 500 && out.busy(); ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } frame(3);
        CHECK(!out.busy() && editor.viewOf(editor.placedOf(group)).action == "Run again" && g.find(v)->waiting());
        out.setNumber(0, 50); frame(2); for (int i = 0; i < 2000 && out.busy(); ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } frame(3); CHECK(g.find(v)->outputValue(0).size() == 32 && editor.viewOf(editor.placedOf(group)).action.empty() && editor.viewOf(editor.placedOf(group)).message == "Ran 50 rounds");
        CHECK(panel()->ScrollMax.y == 0);
        // undo về 100000 vòng rồi redo
        const Bytes done = g.find(v)->outputValue(0); editor.undo(); frame(3); CHECK(out.numbers()[0].value != 50); editor.redo(); frame(2); for (int i = 0; i < 3000 && g.find(v)->outputValue(0) != done; ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } CHECK(g.find(v)->outputValue(0) == done);
        // chép, lưu, xóa khi đang lặp
        out.setNumber(0, 100000); frame(3); editor.selection_ = {group}; ctrl(ImGuiKey_C); ctrl(ImGuiKey_V); frame(3); CHECK(editor.saveTo("cfg/interact28/r.json")); editor.selection_ = {group}; key(ImGuiKey_Delete); frame(5); CHECK(!g.find(group)); editor.undo(); frame(3); CHECK(g.find(group) && !editor.isModified());
        editor.openFrom("cfg/interact28/r.json"); frame(5); int repeating = 0; for (auto& [id, n] : g.nodes()) repeating += n->busy(); CHECK(repeating >= 1);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
