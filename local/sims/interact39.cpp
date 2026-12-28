#include <random>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact39/settings.json");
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
        const NodeId node = make("Hex", 0, 0);
        Bytes data(16 * 3000); std::mt19937 random(1); for (std::size_t i = 0; i < data.size(); ++i) data[i] = static_cast<std::uint8_t>(i / 16 % 3 == 0 ? 7 : random());
        g.find(node)->setLocal(0, data); editor.selection_ = {node}; frame(5);
        auto& b = editor.bytes_;
        editor.openViewer({Editor::ViewerKind::Bytes, node, false, 0}, Editor::BytesPage::Blocks);
        for (int i = 0; i < 3000 && !b.blocks; ++i) frame(1);
        CHECK(popup() && b.blocks && b.blocks->groups.size() == 3000 && b.blocks->repeated.size() == 1 && b.blocks->repeated[0].count == 1000);
        ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window;
        ImGuiWindow* map = nullptr; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (c->Active && std::strstr(c->Name, "map_")) map = c;
        CHECK(map != nullptr);
        move(map->Pos.x + map->WindowPadding.x + 3, map->Pos.y + map->WindowPadding.y + 3); CHECK(b.lit == 1);
        move(map->Pos.x + map->WindowPadding.x + 14 + 3, map->Pos.y + map->WindowPadding.y + 3); CHECK(b.lit == 0);
        // Danh sách bên phải cũng làm nổi nhóm.
        move(w->Pos.x + w->Size.x - 200, map->Pos.y + 28); CHECK(b.lit == 1);
        // Hàng rất dài, ô rất nhỏ, khối ngắn và khối dài hơn dữ liệu.
        for (int row : {1, 100, 1024, 0}) { b.blocksPerRow = row; frame(3); }
        const auto wait = [&] { for (int i = 0; i < 3000 && (b.mapping.valid() || !b.blocks); ++i) frame(1); frame(2); };
        b.blockSize = 1; frame(2); wait(); CHECK(b.blocks && b.blocks->groups.size() == data.size() && b.blocks->repeated.size() == 256);
        b.blocksPerRow = 1024; frame(5); b.blocksPerRow = 0;
        g.find(node)->setLocal(0, Bytes(100, 1)); b.blockSize = 4096; frame(2); wait(); CHECK(b.blocks && b.blocks->groups.empty());
        g.find(node)->setLocal(0, data); b.blockSize = 16; frame(2); wait(); CHECK(b.blocks && b.blocks->groups.size() == 3000);
        click(map->Pos.x + map->WindowPadding.x + 14 * 5 + 3, map->Pos.y + map->WindowPadding.y + 14 * 1 + 3); frame(3);
        CHECK(b.anchor > 0 && b.anchor % 16 == 0 && b.caret == b.anchor + 15 && b.top > 0);
        key(ImGuiKey_Escape); frame(3); CHECK(!popup());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
