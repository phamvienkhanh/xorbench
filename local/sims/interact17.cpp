#include <cstring>
#include <cmath>
#include <set>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact17/settings.json");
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
        ImGuiWindow* pw = nullptr;
        // number: gõ trong panel, nối dây, node sau nhận số
        const NodeId n1 = make("Number to Bytes", 50, 50), n2 = make("Bytes to Number", 400, 50), n3 = make("Number to Bytes", 750, 50);
        CHECK(g.connect(n1, 0, n2, 0) && g.connect(n2, 0, n3, 0)); editor.selection_ = {n1}; frame(4); pw = ImGui::FindWindowByName("Properties");
        bool found = false; for (float y = 100; y < 1040 && !found; y += 8) { move(1700, y); if (ImGui::GetMouseCursor() != ImGuiMouseCursor_TextInput) continue; click(1700, y); if (ImGui::GetIO().WantTextInput) { type("513"); found = toString(g.find(n1)->inputs()[0].local) == "513"; } }
        frame(3); CHECK(found && toString(g.find(n2)->outputValue(0)) == "513" && (g.find(n3)->outputValue(0) == Bytes{1, 2, 0, 0}));
        for (NodeId n : {n2, n3}) { editor.selection_ = {n}; frame(4); CHECK(pw->ScrollMax.y <= 1); }
        editor.selection_ = {n1}; g.find(n1)->setChoice(1, 0); frame(4); CHECK(!g.find(n1)->error().empty() && g.find(n3)->waiting()); g.find(n1)->setChoice(1, 2); frame(4);
        // unpack: gõ layout trong panel từng phím, dây đi theo tên
        const NodeId u = make("Unpack", 50, 350), h = make("Hex", 500, 350); g.find(u)->setLocal(0, {1,2,3,4,5,6,7,8}); g.find(u)->setLocal(1, toBytes("a: 2\nb: *"));
        editor.selection_ = {u}; frame(4); CHECK(g.connect(u, 1, h, 0)); frame(3); CHECK(g.find(h)->outputValue(0).size() == 6);
        found = false; for (float y = 100; y < 1040 && !found; y += 8) { move(1700, y); if (ImGui::GetMouseCursor() != ImGuiMouseCursor_TextInput) continue; click(1700, y); if (ImGui::GetIO().WantTextInput) { key(ImGuiKey_PageDown); key(ImGuiKey_End); key(ImGuiKey_Enter); type("n: u16be"); found = toString(g.find(u)->inputs()[1].local) == "a: 2\nb: *\nn: u16be"; } }
        frame(3); CHECK(found && g.links().size() == 3 && g.find(h)->outputValue(0).size() == 4 && toString(g.find(u)->outputValue(2)) == "1800");
        for (int k = 0; k < 9; ++k) key(ImGuiKey_Backspace); frame(3); CHECK(g.find(h)->outputValue(0).size() == 6); click(ox + 1000, 1000); frame(3);
        std::string big; for (int k = 0; k < 16; ++k) big += "field with a long name " + std::to_string(k) + (k % 3 ? ": 0\n" : k == 15 ? ": *\n" : ": u8\n"); g.find(u)->setLocal(1, toBytes(big)); editor.selection_ = {u}; frame(6); CHECK(g.find(u)->error().empty() && g.find(u)->outputs()[15].visible);
        move(1750, 500); for (int i = 0; i < 80; ++i) { ImGui::GetIO().AddMouseWheelEvent(0, -3); frame(1); } CHECK(pw->Scroll.y >= pw->ScrollMax.y - 1);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
