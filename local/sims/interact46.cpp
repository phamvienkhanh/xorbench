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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact46/settings.json");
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
        const NodeId hex = make("Hex", 100, 100); editor.selection_ = {hex}; frame(30);
        const auto data = [&] { return g.find(hex)->inputs()[0].local; };
        const auto shiftKey = [&](ImGuiKey k) { ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true); key(k); ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false); frame(2); };
        ImGuiWindow* grid = nullptr; for (auto* w : ImGui::GetCurrentContext()->Windows) if (w->Active && strstr(w->Name, "/hex")) grid = w; CHECK(grid);
        const auto cell = [&](int i) { const float x0 = grid->Pos.x + 8 + 44, w = (grid->Size.x - 16 - 44 - grid->ScrollbarSizes.x) / 8; return ImVec2(x0 + (i % 8 + 0.5f) * w, grid->Pos.y + 8 - grid->Scroll.y + (i / 8 + 0.5f) * editor.theme_.hexCellHeight); };
        const auto clickCell = [&](int i) { const ImVec2 p = cell(i); click(p.x, p.y); };
        clickCell(0); CHECK(editor.hex_.node == hex);
        ImGui::SetClipboardText("0x00, 01 02\n03 04 05 06 07 08 09 0a 0b"); ctrl(ImGuiKey_V); CHECK(data().size() == 12 && data()[11] == 11 && editor.hex_.cursor.index == 12);
        // Clipboard không phải hex: báo, không đổi.
        ImGui::SetClipboardText("hello"); ctrl(ImGuiKey_V); CHECK(data().size() == 12 && editor.noticeFailed_);
        // Kéo chuột từ ô 2 tới ô 9.
        { const ImVec2 a = cell(2), b = cell(9); drag(a.x, a.y, b.x, b.y); frame(2); }
        CHECK(!editor.hex_.selecting && (hexRange(12, editor.hex_.cursor) == std::pair<std::size_t, std::size_t>(2, 10)));
        ctrl(ImGuiKey_C); CHECK(std::string(ImGui::GetClipboardText()) == "02 03 04 05 06 07 08 09"); CHECK(data().size() == 12 && g.nodes().size() == 1);
        ctrl(ImGuiKey_X); CHECK((data() == Bytes{0, 1, 10, 11}) && editor.hex_.cursor.index == 2);
        ctrl(ImGuiKey_V); CHECK(data().size() == 12 && data()[2] == 2);
        frame(5); ctrl(ImGuiKey_Z); frame(3); CHECK(data().size() == 4); ctrl(ImGuiKey_Y); frame(3); CHECK(data().size() == 12);
        // Bàn phím.
        clickCell(3); shiftKey(ImGuiKey_RightArrow); shiftKey(ImGuiKey_RightArrow); key(ImGuiKey_Delete); CHECK(data().size() == 9 && data()[3] == 6 && g.nodes().size() == 1);
        ctrl(ImGuiKey_A); CHECK((hexRange(9, editor.hex_.cursor) == std::pair<std::size_t, std::size_t>(0, 9)));
        type("ff"); CHECK(data().size() == 9 && data()[0] == 255 && editor.hex_.cursor.index == 1);
        key(ImGuiKey_DownArrow); CHECK(editor.hex_.cursor.index == 9); key(ImGuiKey_DownArrow); CHECK(editor.hex_.cursor.index == 9); key(ImGuiKey_UpArrow); CHECK(editor.hex_.cursor.index == 1); key(ImGuiKey_Home); key(ImGuiKey_LeftArrow); CHECK(editor.hex_.cursor.index == 0);
        ctrl(ImGuiKey_A); key(ImGuiKey_Backspace); CHECK(data().empty()); key(ImGuiKey_Delete); key(ImGuiKey_Backspace); ctrl(ImGuiKey_C); ctrl(ImGuiKey_X); ctrl(ImGuiKey_A); CHECK(data().empty() && g.nodes().size() == 1);
        // Shift+click; dữ liệu dài thì kéo xuống dưới sẽ cuộn.
        g.find(hex)->setLocal(0, Bytes(4096, 7)); frame(3); clickCell(1);
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true); frame(2); clickCell(12);  { auto r = hexRange(4096, editor.hex_.cursor); std::printf("r %zu %zu anchor %d shift %d\n", r.first, r.second, editor.hex_.cursor.anchor ? (int)*editor.hex_.cursor.anchor : -1, ImGui::GetIO().KeyShift); } ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false); frame(2); CHECK((hexRange(4096, editor.hex_.cursor) == std::pair<std::size_t, std::size_t>(1, 13)));
        { const ImVec2 a = cell(0); move(a.x, a.y); down(); move(a.x, grid->Pos.y + grid->Size.y + 30); frame(20); up(); } frame(3); CHECK(grid->Scroll.y > 50 && editor.hex_.cursor.index > 200);
        { const float before = grid->Scroll.y; move(grid->Pos.x + 80, grid->Pos.y + 20); frame(20); CHECK(grid->Scroll.y == before); }
        // Có dây vào thì phím không sửa được gì.
        const NodeId text = make("Text", 100, 500); g.find(text)->setLocal(0, toBytes("ab")); CHECK(g.connect(text, 0, hex, 0)); editor.selection_ = {}; frame(5);
        ImGui::SetClipboardText("aa"); ctrl(ImGuiKey_V); CHECK(data().size() == 4096);
        // Esc thoát ô, sau đó Ctrl+C lại là của node.
        g.disconnect(hex, 0); editor.selection_ = {hex}; frame(30); clickCell(0); key(ImGuiKey_Escape); CHECK(editor.hex_.node == 0); ctrl(ImGuiKey_C); CHECK(importProject(ImGui::GetClipboardText(), builtinNodes()).nodes.size() == 1);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
