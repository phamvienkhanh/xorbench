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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact54/settings.json");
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
        const auto down = [&](ImGuiKey k, bool on) { ImGui::GetIO().AddKeyEvent(k, on); };
        const NodeId a = make("Text", 100, 100), b = make("Hash", 500, 100); frame(3);
        const auto x = [&](NodeId id) { return editor.placedOf(id).pos; };
        editor.selection_ = {a}; frame(2);
        down(ImGuiKey_RightArrow, true); frame(1); down(ImGuiKey_RightArrow, false); frame(2);
        CHECK(x(a).x == 110 && x(b).x == 500);
        // Giữ phím: nhiều lần dịch, một bước hoàn tác.
        down(ImGuiKey_DownArrow, true); frame(60); CHECK(x(a).y > 150); down(ImGuiKey_DownArrow, false); frame(2);
        editor.undo(); frame(1); CHECK(x(a).y == 100 && x(a).x == 110);
        editor.undo(); frame(1); CHECK(x(a).x == 100);
        editor.selection_ = {a}; frame(1);
        down(ImGuiMod_Shift, true); down(ImGuiKey_LeftArrow, true); frame(1); down(ImGuiKey_LeftArrow, false); down(ImGuiMod_Shift, false); frame(2);
        CHECK(x(a).x == 99);
        // Ghi chú mang theo node nằm trong nó.
        const NodeId note = make("Note", 50, 50); g.find(note)->setNumber(0, 800); g.find(note)->setNumber(1, 800); frame(2);
        editor.selection_ = {note}; frame(1);
        down(ImGuiKey_RightArrow, true); frame(1); down(ImGuiKey_RightArrow, false); frame(2);
        CHECK(x(note).x == 60 && x(a).x == 109 && x(b).x == 510);
        editor.selection_ = {a}; ctrl(ImGuiKey_D); CHECK(editor.placed_.size() == 4 && editor.selection_.size() == 1 && !editor.selection_.contains(a));
        // Mũi tên trong ô hex không dịch node.
        const NodeId hex = make("Hex", 700, 500); editor.selection_ = {hex}; editor.hex_.node = hex; editor.hex_.input = 0; frame(1);
        const ImVec2 was = x(hex); down(ImGuiKey_RightArrow, true); frame(1); down(ImGuiKey_RightArrow, false); frame(2); CHECK(x(hex).x == was.x);
        editor.hex_.node = 0;
        down(ImGuiKey_F1, true); frame(1); down(ImGuiKey_F1, false); frame(3);
        CHECK(popup() && editor.settingsPage_ == 3);
        down(ImGuiKey_DownArrow, true); frame(2); down(ImGuiKey_DownArrow, false); frame(1); CHECK(x(hex).y == was.y);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
