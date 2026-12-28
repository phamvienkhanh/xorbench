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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact36/settings.json");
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

        (void)rclick; (void)item; (void)at; (void)pos; (void)ctrl;
        const NodeId hex = make("Hex", 0, 0);
        Bytes data(100000); for (std::size_t i = 0; i < data.size(); ++i) data[i] = static_cast<std::uint8_t>(i % 251);
        for (const std::size_t at0 : {std::size_t(500), std::size_t(70000), std::size_t(99990)}) std::copy_n("needle", 6, data.begin() + static_cast<long>(at0));
        g.find(hex)->setLocal(0, data); editor.selection_ = {hex}; frame(10);
        // Mở bằng chữ Inspect trong panel.
        ImGuiWindow* panel = ImGui::FindWindowByName("Properties"); CHECK(panel != nullptr);
        for (float y = 40; y < 240 && !popup(); y += 8) { move(panel->Pos.x + panel->Size.x - 30, panel->Pos.y + y); if (ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand) click(panel->Pos.x + panel->Size.x - 30, panel->Pos.y + y); }
        CHECK(popup() && editor.viewer_ && editor.viewer_->input && editor.viewer_->node == hex);
        auto& b = editor.bytes_;
        ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window;
        click(w->Pos.x + 200, w->Pos.y + 76); type("needle"); frame(3);
        CHECK(b.matches.size() == 3 && b.anchor == 500 && b.caret == 505 && b.top <= 31);
        key(ImGuiKey_Enter); frame(3); CHECK(b.match == 1 && b.anchor == 70000 && b.top <= 4375 && b.top > 4300);
        key(ImGuiKey_Enter); frame(2); key(ImGuiKey_Enter); frame(3); CHECK(b.match == 0 && b.anchor == 500);
        // Tới một vị trí.
        click(w->Pos.x + w->Size.x - 80, w->Pos.y + 76); type("0x186"); frame(2); CHECK(b.anchor == 0x186); type("9f"); frame(3); CHECK(b.anchor == 0x186 || b.anchor == 99999);
        CHECK(b.anchor == 99999);
        // Kéo chuột để chọn, Shift+mũi tên để chọn thêm.
        ImGuiWindow* grid = nullptr; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (c->Active && std::strstr(c->Name, "bytes_")) grid = c;
        CHECK(grid != nullptr);
        if (grid) {
            b.top = 0; const float x0 = grid->Pos.x + 100, y0 = grid->Pos.y + 40;
            drag(x0, y0, x0 + 150, y0 + 60); frame(2);
            CHECK(b.anchor < 64 && b.caret > b.anchor + 30 && b.caret < 160);
            const std::size_t caret = b.caret; auto& io = ImGui::GetIO();
            io.AddKeyEvent(ImGuiMod_Shift, true); key(ImGuiKey_RightArrow); io.AddKeyEvent(ImGuiMod_Shift, false); frame(2);
            CHECK(b.caret == caret + 1 && b.anchor < 64);
            key(ImGuiKey_RightArrow); CHECK(b.anchor == b.caret && b.caret == caret + 2);
            for (int i = 0; i < 5; ++i) { io.AddMouseWheelEvent(0, -1); frame(1); } CHECK(b.top > 5);
        }
        key(ImGuiKey_Escape); frame(3); CHECK(!popup());
        // Dữ liệu ngắn, rỗng và rất dài đều không sao.
        for (const std::size_t n : {std::size_t(1), std::size_t(0), std::size_t(60'000'000)}) { g.find(hex)->setLocal(0, Bytes(n, 'x')); frame(2); editor.openViewer({Editor::ViewerKind::Bytes, hex, false, 0}); frame(5); CHECK(popup()); if (n > 1) { b.top = 1LL << 40; frame(2); CHECK(b.top < 3750000 && b.top > 3749900); } key(ImGuiKey_Escape); frame(3); CHECK(!popup()); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
