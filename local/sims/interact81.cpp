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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact81/settings.json");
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
        const auto welcome = [&]() -> ImGuiWindow* { for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) if (w->WasActive && std::strstr(w->Name, "/welcome_")) return w; return nullptr; };
        frame(3); ImGuiWindow* w = welcome(); CHECK(w && editor.settings_.recent.empty()); const float one = w->Size.x;
        const float row = ImGui::GetTextLineHeight() * 2 + 12 + ImGui::GetStyle().ItemSpacing.y, top = 16 + ImGui::GetTextLineHeightWithSpacing();
        click(w->Pos.x + 60, w->Pos.y + top + row * 1.5f); frame(5); CHECK(g.nodes().size() > 3 && !welcome());  // mẫu thứ hai
        // Lưu rồi mở lại từ danh sách gần đây.
        const std::size_t count = g.nodes().size(); const auto file = std::filesystem::temp_directory_path() / ("welcome_" + std::to_string(getpid()) + ".json");
        editor.saveTo(file); frame(3); CHECK(editor.settings_.recent.size() == 1);
        ctrl(ImGuiKey_N); frame(5); CHECK(g.nodes().empty()); w = welcome(); CHECK(w && w->Size.x > one * 1.8f);
        click(w->Pos.x + 60, w->Pos.y + top + row * 0.5f); frame(5); CHECK(g.nodes().size() == count && !welcome());
        // Click phải ngoài khung hay trong khung đều mở menu thêm node.
        ctrl(ImGuiKey_N); frame(5); w = welcome(); CHECK(w); rclick(w->Pos.x - 60, w->Pos.y); CHECK(popup()); key(ImGuiKey_Escape); frame(3); rclick(w->Pos.x + 90, w->Pos.y + 90); CHECK(popup() && g.nodes().empty()); key(ImGuiKey_Escape); frame(3);
        // Mọi cỡ giao diện.
        for (int size : interfaceSizes) { editor.settings_.size = size; frame(4); std::printf("%d%%: %s\n", size, welcome() ? "shown" : "hidden"); }
        editor.settings_.size = 100; frame(3); std::filesystem::remove(file); w = welcome(); CHECK(w); click(w->Pos.x + 60, w->Pos.y + top + row * 0.5f); frame(5); CHECK(editor.noticeFailed_ && editor.settings_.recent.empty());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
