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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact35/settings.json");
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

        (void)rclick; (void)item; (void)at; (void)pos;
        const NodeId lines = make("Text", 0, 0), decode = make("Decode", 300, 0), view = make("Text", 600, 0);
        CHECK(g.connect(lines, 0, decode, 0) && g.connect(decode, 0, view, 0));
        std::string text; for (int i = 0; i < 200; ++i) text += i % 50 == 7 ? "zz\n" : "6" + std::to_string(i % 10) + "\n";
        g.find(lines)->setLocal(0, toBytes(text)); g.find(decode)->setChoice(0, 2);
        editor.selection_ = {decode}; ctrl(ImGuiKey_G); frame(3);
        const NodeId group = editor.placed_.back().group != 0 ? editor.placed_.back().group : *editor.selection_.begin();
        auto& end = static_cast<GroupEndNode&>(*g.find(endOf(g, editor.placed_, group, GroupRole::Outputs)));
        end.setChoice(0, 3); end.setToggle(3, true); end.setToggle(4, true);
        frame(5); while (end.busy()) frame(1); frame(5);
        CHECK(end.result() && end.result()->table.rows.size() == 200);
        editor.selection_ = {group}; frame(5);
        editor.openViewer({Editor::ViewerKind::Rounds, group}); frame(5);
        CHECK(popup() && editor.viewer_ && editor.rounds_.rows.size() == 200);
        ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; CHECK(w != nullptr && w->Size.x > 900);
        // Lọc: gõ vào ô đầu tiên.
        click(w->Pos.x + 60, w->Pos.y + 50); type("bad"); frame(3); CHECK(editor.rounds_.rows.size() == 4 && editor.rounds_.rows[1] == 57);
        for (int i = 0; i < 3; ++i) key(ImGuiKey_Backspace);
        CHECK(editor.rounds_.rows.size() == 200);
        // Trang biểu đồ: cùng bộ lọc, rê chuột có chú thích, click thì mở vòng đó.
        { float x = 0, y = 0; for (float ty = w->Pos.y + 60; ty < w->Pos.y + 110 && !editor.rounds_.series; ty += 6) { x = w->Pos.x + 80; y = ty; click(x, y); } CHECK(editor.rounds_.series && editor.rounds_.series->points.size() == 196);
          const float mx = w->Pos.x + w->Size.x * 0.5f, my = w->Pos.y + w->Size.y * 0.5f; move(mx, my); frame(3); bool tip = false; for (ImGuiWindow* k : ImGui::GetCurrentContext()->Windows) tip |= k->Active && (k->Flags & ImGuiWindowFlags_Tooltip) && !k->Hidden; CHECK(tip);
          for (const char* f : {"b", "zzzz"}) { click(w->Pos.x + 60, w->Pos.y + 50); type(f); frame(3); std::printf("chart '%s': %zu\n", f, editor.rounds_.series->points.size()); CHECK(editor.rounds_.series->points.size() < 196); for (const char* c = f; *c; ++c) key(ImGuiKey_Backspace); frame(2); CHECK(editor.rounds_.series->points.size() == 196); }
          click(mx, my); frame(10); CHECK(!popup() && editor.view_ == group && end.viewWanted() > 60 && end.viewWanted() < 140); std::printf("round %lld\n", (long long)end.viewWanted());
          editor.showGroup(0); editor.selection_ = {group}; frame(5); editor.openViewer({Editor::ViewerKind::Rounds, group}); frame(5); click(w->Pos.x + 30, y); frame(3); CHECK(popup() && editor.rounds_.rows.size() == 200); }
        // Click một hàng: đóng cửa sổ, vào trong nhóm và xem vòng đó.
        ImGuiWindow* t = nullptr; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (c->Active && std::strstr(c->Name, "rounds")) t = c;
        CHECK(t != nullptr);
        if (t) { const float h = ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2; click(t->Pos.x + 15, t->Pos.y + h * 3.5f); frame(10); }
        CHECK(!popup() && !editor.viewer_ && editor.view_ == group && end.viewWanted() == 2);
        frame(20); CHECK(toString(g.find(decode)->outputValue(0)) == "b");
        // Esc và click ra ngoài cũng đóng, xóa node khi đang mở thì không sao.
        editor.openViewer({Editor::ViewerKind::Rounds, group}); frame(5); CHECK(popup()); key(ImGuiKey_Escape); frame(3); CHECK(!popup());
        editor.openViewer({Editor::ViewerKind::Rounds, group}); frame(5); CHECK(popup()); click(5, 300); frame(3); CHECK(!popup());
        editor.showGroup(0); editor.openViewer({Editor::ViewerKind::Rounds, group}); frame(5); editor.selection_ = {group}; editor.removeSelected(); frame(5); CHECK(!popup());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
