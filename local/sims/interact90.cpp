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

int main()
{
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontDefaultVector();
    ImGui_ImplNullPlatform_Init();
    ImGui_ImplNullRender_Init();
    {
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact90/settings.json");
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
        const NodeId k = make("Hex", 40, 200), t = make("Text", 40, 40), x = make("XOR", 300, 60), h1 = make("Hash", 560, 300), h2 = make("Hash", 560, 40), lone = make("Text", 300, 500);
        g.find(t)->setLocal(0, toBytes("ab")); g.find(k)->setLocal(0, {1, 2});
        CHECK(g.connect(t, 0, x, 0) && g.connect(k, 0, x, 1) && g.connect(x, 0, h1, 0) && g.connect(x, 0, h2, 0)); frame(5);
        const auto only = [&](NodeId id) { return editor.selection_ == std::set<NodeId>{id}; };
        const auto step = [&](ImGuiKey k) { ctrl(k); frame(3); };
        editor.selection_ = {x}; frame(40); const ImVec2 was = pos(x);
        step(ImGuiKey_LeftArrow); CHECK(only(t));                       // input trên cùng
        step(ImGuiKey_DownArrow); CHECK(only(k)); step(ImGuiKey_UpArrow); CHECK(only(t));
        step(ImGuiKey_LeftArrow); CHECK(only(t)); step(ImGuiKey_UpArrow); CHECK(only(t));  // hết đường thì đứng yên
        step(ImGuiKey_RightArrow); CHECK(only(x)); step(ImGuiKey_RightArrow); CHECK(only(h2));  // node nằm trên
        step(ImGuiKey_DownArrow); CHECK(only(h1)); step(ImGuiKey_RightArrow); CHECK(only(h1)); step(ImGuiKey_LeftArrow); CHECK(only(x));
        CHECK(pos(x).x == was.x && pos(x).y == was.y);                   // không dịch node
        editor.selection_ = {lone}; step(ImGuiKey_LeftArrow); CHECK(only(lone)); step(ImGuiKey_RightArrow); CHECK(only(lone));
        editor.selection_ = {x, t}; step(ImGuiKey_RightArrow); CHECK(editor.selection_.size() == 2);
        editor.selection_.clear(); step(ImGuiKey_RightArrow); CHECK(editor.selection_.empty());
        key(ImGuiKey_RightArrow); editor.selection_ = {x}; frame(2); key(ImGuiKey_RightArrow); CHECK(only(x) && pos(x).x == was.x + 10);  // không Ctrl thì vẫn dịch node
        // Đang gõ chữ: Ctrl+mũi tên là của ô nhập.
        editor.textEdit_ = t; editor.textFocus_ = true; editor.selection_ = {t}; frame(5); CHECK(ImGui::GetIO().WantTextInput); step(ImGuiKey_RightArrow); CHECK(only(t)); key(ImGuiKey_Escape); editor.textEdit_ = 0; frame(5);
        // Node ở xa: canvas dời vừa đủ; node đang thấy thì không dời.
        for (auto& p : editor.placed_) if (p.id == h2) p.pos = ImVec2(5000, -3000);
        editor.selection_ = {x}; frame(5); const ImVec2 pan = editor.pan_; step(ImGuiKey_LeftArrow); CHECK(only(t) && editor.pan_.x == pan.x && editor.pan_.y == pan.y);
        const auto seen = [&](NodeId id) { ImGuiWindow* c = ImGui::FindWindowByName("Canvas"); const ImVec2 a = at(id); return a.x >= c->Pos.x && a.y >= c->Pos.y && a.x + editor.theme_.nodeWidth * editor.worldScale() <= c->Pos.x + c->Size.x && a.y + 60 <= c->Pos.y + c->Size.y; };
        step(ImGuiKey_RightArrow); step(ImGuiKey_RightArrow); CHECK(only(h2) && seen(h2)); step(ImGuiKey_LeftArrow); CHECK(only(x) && seen(x));
        // Qua một nhóm, và bên trong nhóm.
        editor.selection_ = {x}; editor.groupSelected(); frame(5); const NodeId box = *editor.selection_.begin(); CHECK(box != x);
        step(ImGuiKey_LeftArrow); CHECK(only(t)); step(ImGuiKey_RightArrow); CHECK(only(box)); step(ImGuiKey_RightArrow); CHECK(only(h2)); step(ImGuiKey_LeftArrow); CHECK(only(box));
        editor.showGroup(box); editor.selection_ = {x}; frame(5); step(ImGuiKey_LeftArrow); CHECK(editor.selection_.size() == 1 && !only(x) && editor.view_ == box); step(ImGuiKey_RightArrow); CHECK(only(x)); step(ImGuiKey_RightArrow); CHECK(!only(x)); step(ImGuiKey_LeftArrow); CHECK(only(x));
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
