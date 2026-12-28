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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact69/settings.json");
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
        std::string text; for (int i = 0; i < 40; ++i) text += "a fairly long line of text number " + std::to_string(i) + " that has to wrap in the panel\n";
        for (int way = 0; way < 4; ++way) for (ImGuiKey k : {ImGuiKey_DownArrow, ImGuiKey_UpArrow, ImGuiKey_End, ImGuiKey_LeftArrow, ImGuiKey_PageDown}) {
            const NodeId a = make("Text", 100, 100), b = make("Text", 500, 100); g.find(a)->setLocal(0, toBytes(text)); if (way < 3) g.connect(a, 0, b, 0); else g.find(b)->setLocal(0, toBytes(text)); editor.selection_ = {b}; frame(30);
            ImGuiWindow* w = nullptr; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (std::strstr(c->Name, "##text") && c->WasActive) { w = c; break; } CHECK(w != nullptr); if (!w) break;
            click(w->Pos.x + 100, w->Pos.y + 50); CHECK(ImGui::GetCurrentContext()->ActiveId != 0);
            ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true); key(ImGuiKey_End); ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false); frame(2);
            click(1200, 900); editor.selection_ = {b}; frame(5);  // rời ô text, rồi dữ liệu đổi và panel đổi bề rộng
            std::printf("way %d key %d\n", way, int(k)); std::fflush(stdout);
            if (way == 0) g.find(a)->setLocal(0, toBytes("hi")); else if (way == 1) g.find(a)->setLocal(0, {}); else if (way == 2) { g.disconnect(b, 0); } else { g.find(a)->setLocal(0, toBytes("x\ny")); g.connect(a, 0, b, 0); }
            frame(3); editor.settings_.propertiesWidth = editor.settings_.propertiesWidth == 330 ? 400 : 330; frame(3); ImGui::GetIO().AddKeyEvent(k, true); frame(3); ImGui::GetIO().AddKeyEvent(k, false); frame(3); click(1200, 900); }
        // Gõ tiếp sau khi rời ô vẫn được.
        const NodeId t = make("Text", 100, 100); editor.selection_ = {t}; frame(30); ImGuiWindow* w = nullptr; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (std::strstr(c->Name, "##text") && c->WasActive) { w = c; break; }
        click(w->Pos.x + 100, w->Pos.y + 50); type("abc"); click(1200, 900); editor.selection_ = {t}; frame(5); click(w->Pos.x + 100, w->Pos.y + 50); type("d"); frame(2); CHECK(g.find(t)->inputs()[0].local == toBytes("abcd"));
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
