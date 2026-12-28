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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact43/settings.json");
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
        const NodeId a = make("Text", 0, 0), b = make("Hash", 3000, 2000), c = make("Random Bytes", 300, 0);
        editor.selection_ = {b}; editor.groupSelected(); frame(3); NodeId shell = 0; for (const auto& p : editor.placed_) if (g.find(p.id)->groupRole() == GroupRole::Shell) shell = p.id;
        g.find(shell)->setName("Digest box"); editor.selection_.clear(); frame(30);
        auto run = [&](const char* text) { ctrl(ImGuiKey_P); frame(3); CHECK(popup()); type(text); key(ImGuiKey_Enter); frame(4); };
        // Tới node trong nhóm.
        ctrl(ImGuiKey_F); frame(3); CHECK(popup() && editor.palette_.items.size() > 60 && editor.palette_.shown.size() == editor.palette_.items.size());
        type("sha digest"); frame(2); CHECK(editor.palette_.shown.size() == 1); key(ImGuiKey_Enter); frame(4);
        CHECK(!popup() && editor.view_ == shell && editor.selection_ == std::set<NodeId>{b});
        { const ImVec2 p = at(b); ImGuiWindow* cw = ImGui::FindWindowByName("Canvas"); CHECK(p.x > cw->Pos.x && p.x < cw->Pos.x + cw->Size.x && p.y > cw->Pos.y && p.y < cw->Pos.y + cw->Size.y); }
        run("digest box"); CHECK(editor.view_ == 0 && editor.selection_ == std::set<NodeId>{shell});
        // Lệnh, theme và thêm node.
        run("theme nord"); CHECK(editor.settings_.theme == ThemeId::Nord);
        const std::size_t before = g.nodes().size(); run("add compare"); CHECK(g.nodes().size() == before + 1 && g.find(editor.placed_.back().id)->title() == "Compare");
        run("undo"); CHECK(g.nodes().size() == before);
        const bool lib = editor.settings_.libraryCollapsed; run("library"); CHECK(editor.settings_.libraryCollapsed != lib); run("library");
        run("settings"); frame(3); CHECK(popup()); key(ImGuiKey_Escape); frame(3); CHECK(!popup());
        // Mũi tên, không có kết quả, Esc, click.
        ctrl(ImGuiKey_P); frame(3); key(ImGuiKey_DownArrow); key(ImGuiKey_DownArrow); CHECK(editor.palette_.chosen == 2); key(ImGuiKey_UpArrow); key(ImGuiKey_UpArrow); key(ImGuiKey_UpArrow); CHECK(editor.palette_.chosen == static_cast<int>(editor.palette_.shown.size()) - 1);
        type("zzzz"); frame(2); CHECK(editor.palette_.shown.empty()); key(ImGuiKey_Enter); CHECK(popup()); key(ImGuiKey_Escape); frame(3); if (popup()) { key(ImGuiKey_Escape); frame(3); } CHECK(!popup());
        ctrl(ImGuiKey_P); frame(3); type("random"); frame(2); { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 100, w->Pos.y + 10 + ImGui::GetFrameHeightWithSpacing() + 8); } frame(4); CHECK(!popup() && editor.selection_ == std::set<NodeId>{c});
        // Khi con trỏ đang ở ô chữ trên canvas.
        editor.selection_ = {a}; editor.textEdit_ = a; editor.textFocus_ = true; frame(5); run("select all"); CHECK(editor.selection_.size() == 3);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
