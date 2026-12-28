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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact96/settings.json");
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
        (void)rclick; (void)item; (void)at; (void)pos; (void)ctrl; (void)popup;
        // Panel bên phải: thứ tự chung, phần đóng mở được, input đã nối thu gọn.
        std::vector<NodeId> all;
        for (const NodeType& t : builtinNodes()) if (!t.group.empty()) all.push_back(make(t.name.c_str(), 0, 0));
        editor.selection_ = {all[0]}; frame(5);
        ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        // Đổi node hay đổi lựa chọn: không frame nào hiện thanh cuộn thừa.
        for (std::size_t k = 0; k < all.size(); ++k) for (const NodeId n : {all[k], all[(k * 7 + 3) % all.size()]}) {
            editor.selection_ = {n}; bool flash = false; for (int f = 0; f < 6; ++f) { frame(1); flash = flash || pw->ScrollbarY; }
            CHECK(!flash); if (flash) std::printf("scrollbar on %s\n", g.find(n)->title().c_str()); }
        const auto fold = [&](std::initializer_list<int> ids, const char* name) { ImGuiID v = pw->ID; for (int i : ids) v = ImHashData(&i, sizeof i, v); v = ImHashStr("fold", 0, v); return ImHashStr(name, 0, v); };
        const auto find = [&](ImGuiID id) { for (float y = pw->Pos.y + 40; y < pw->Pos.y + pw->Size.y; y += 5) { move(pw->Pos.x + 120, y); if (ImGui::GetCurrentContext()->HoveredId == id) return y; } return -1.0f; };
        const NodeId hex = make("Hex", 0, 0), x = make("XOR", 300, 0); g.find(hex)->setLocal(0, {1, 2, 3}); g.find(x)->setLocal(1, {1, 1, 1}); CHECK(g.connect(hex, 0, x, 0));
        editor.selection_ = {x}; frame(5);
        const auto grids = [&] { int n = 0; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) n += c->WasActive && c->ParentWindow == pw && std::strstr(c->Name, "/hex_") != nullptr; return n; };
        CHECK(grids() == 2);  // b và output; a đã nối nên thu gọn
        const float a = find(fold({x, 0}, "a")); CHECK(a > 0); if (a > 0) { click(pw->Pos.x + 120, a); frame(3); CHECK(grids() == 3 && pw->ScrollMax.y < 1); click(pw->Pos.x + 120, a); frame(3); CHECK(grids() == 2); }
        // Đóng một phần: lần chạy sau vẫn nhớ.
        const float in = find(fold({x}, "INPUTS")), out = find(fold({x}, "OUTPUTS")); CHECK(in > 0 && out > in && find(fold({x}, "SETTINGS")) < in);
        click(pw->Pos.x + 120, in); frame(3); CHECK(grids() == 1 && !loadSettings("cfg/interact96/settings.json").inputsOpen); click(pw->Pos.x + 120, in); frame(3); CHECK(grids() == 2 && loadSettings("cfg/interact96/settings.json").inputsOpen);
        // Lỗi thay chỗ dòng trạng thái: phần dưới đứng yên.
        const float before = find(fold({x}, "SETTINGS")); g.find(x)->setLocal(1, {1}); g.disconnect(x, 0); g.find(x)->setLocal(0, {1, 2}); frame(3); CHECK(!g.find(x)->error().empty()); const float moved = find(fold({x}, "SETTINGS")); CHECK(before > 0 && moved == before); if (moved != before) std::printf("SETTINGS moved from %.0f to %.0f\n", before, moved);
        // Nút chính ngay dưới tên.
        const NodeId r = make("Random Bytes", 0, 300); editor.selection_ = {r}; frame(3); float hit = 0; for (float y = 50; y < 110 && hit == 0; y += 6) { click(pw->Pos.x + pw->Size.x - 60, pw->Pos.y + y); if (!g.find(r)->stored().empty()) hit = y; } CHECK(hit > 0); std::printf("button at %.0f, panel top %.0f\n", hit, pw->Pos.y);
        // Kéo hẹp nhất panel vẫn vẽ được mọi node.
        editor.settings_.propertiesWidth = 280; for (const NodeId n : all) { editor.selection_ = {n}; frame(2); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
