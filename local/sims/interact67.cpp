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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact67/settings.json");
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
        editor.settings_ = Settings{}; frame(2);
        const NodeId a = make("Hex", 200, 100); frame(30); CHECK(editor.propertiesShown_);
        const auto win = [&](const char* n) { return ImGui::FindWindowByName(n); };
        const auto panel = [&] { return win("Properties"); };
        const float edge = panel()->Pos.x; CHECK(edge == 1920 - 330);
        // Click một cái ở mép không đổi gì, và không lọt xuống canvas.
        click(edge - 2, 500); CHECK(editor.settings_.propertiesWidth == 330 && editor.selection_.contains(a));
        drag(edge - 2, 500, edge - 202, 500); std::printf("properties %d\n", editor.settings_.propertiesWidth); CHECK(std::abs(editor.settings_.propertiesWidth - 530) <= 1 && std::abs(panel()->Pos.x - (1920 - 530)) <= 1);
        CHECK(loadSettings(editor.settingsFile_).propertiesWidth == editor.settings_.propertiesWidth);
        drag(panel()->Pos.x - 2, 500, 100, 500); CHECK(editor.settings_.propertiesWidth <= 1200 && panel()->Size.x <= 1920 * 0.6f + 1);
        drag(panel()->Pos.x - 2, 500, 1900, 500); CHECK(editor.settings_.propertiesWidth == 280);
        const float x = panel()->Pos.x - 2; frame(30); move(x, 500); down(); up(); down(); up(); CHECK(editor.settings_.propertiesWidth == 330);
        // Panel trái: node đứng yên trên màn hình.
        editor.setZoom(1.5f, ImVec2(0, 0)); frame(2); const ImVec2 before = at(a);
        drag(232, 600, 332, 600); std::printf("library %d, node x %.1f -> %.1f\n", editor.settings_.libraryWidth, before.x, at(a).x); CHECK(std::abs(editor.settings_.libraryWidth - 330) <= 1 && std::abs(at(a).x - before.x) < 1.5f);
        editor.toggleLibrary(); frame(3); CHECK(std::abs(at(a).x - before.x) < 1.5f); editor.toggleLibrary(); frame(3); CHECK(std::abs(at(a).x - before.x) < 1.5f);
        CHECK(editor.graph_.links().empty() && editor.placed_.size() == 1);
        // Lưới hex rộng: 16 rồi 32 cột, click trúng ô và phím xuống đi đúng một hàng.
        editor.zoom_ = 1; Bytes data(2000); for (int i = 0; i < 2000; ++i) data[i] = std::uint8_t(i); g.find(a)->setLocal(0, data); editor.selection_ = {a};
        for (int width = 280; width <= 1100; width += 10) { editor.settings_.propertiesWidth = width; frame(3); ImGuiWindow* w = nullptr; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (std::strstr(c->Name, "/hex_") && c->WasActive) w = c; CHECK(w != nullptr); if (!w) break;
            click(w->Pos.x + w->Size.x - 12 - w->ScrollbarSizes.x, w->Pos.y + 8 + 9); const std::size_t last = editor.hex_.cursor.index; const int columns = editor.hex_.columns; CHECK(int(last) == columns - 1);
            key(ImGuiKey_DownArrow); CHECK(editor.hex_.cursor.index == last + columns); key(ImGuiKey_UpArrow); CHECK(editor.hex_.cursor.index == last);
            static int was = 0; if (columns != was) std::printf("%d columns from %d\n", columns, width); was = columns; CHECK(columns == (width < 440 ? 8 : columns)); }
        // Menu mở trên canvas nằm trên dải ở mép.
        editor.settings_ = Settings{}; saveSettings(editor.settingsFile_, editor.settings_); frame(3);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
