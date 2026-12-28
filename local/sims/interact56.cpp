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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact56/settings.json");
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
        const NodeId a = make("Text", 60, 100), b = make("Hash", 420, 100), c2 = make("Text", 800, 100); g.find(a)->setLocal(0, toBytes("abc")); frame(2);
        CHECK(g.connect(a, 0, b, 0) && g.connect(b, 0, c2, 0)); frame(3); editor.propertiesCollapsed_ = true; frame(20);
        const auto esc = [&] { ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false); frame(3); };
        const auto openChange = [&](NodeId id) {
            rclick(at(id).x + 30, at(id).y + 10); CHECK(popup());
            ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window;
            for (float y = w->Pos.y + 10; y < w->Pos.y + w->Size.y && editor.changing_ == 0; y += 4) { move(w->Pos.x + 30, y); frame(1);
                // Chỉ bấm đúng dòng Change type..., ngay trên Watch.
                if (std::fabs(y - (w->Pos.y + w->Size.y - 8 - 4.6f * ImGui::GetTextLineHeightWithSpacing() - 8)) < 3) { click(w->Pos.x + 30, y); frame(2); } if (!popup()) break; } };
        const std::string before = editor.projectText();
        openChange(b); CHECK(editor.changing_ == b && popup());
        ImGui::GetIO().AddInputCharactersUTF8("hmac"); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, false); frame(3);
        CHECK(!popup() && editor.changing_ == 0 && editor.placed_.size() == 3 && g.links().size() == 2 && g.find(b) == nullptr);
        const NodeId now = *editor.selection_.begin(); CHECK(g.find(now)->title() == "HMAC" && editor.placedOf(now).pos.x == 420);
        editor.undo(); frame(2); CHECK(g.find(b) != nullptr && g.links().size() == 2);
        { std::FILE* f = std::fopen("before.txt", "w"); std::fputs(before.c_str(), f); std::fclose(f); f = std::fopen("after.txt", "w"); std::fputs(editor.projectText().c_str(), f); std::fclose(f); }
        // Đóng menu thì không đổi gì, và menu thêm node lần sau trở lại bình thường.
        editor.selection_ = {b}; openChange(b); esc(); CHECK(!popup() && editor.changing_ == 0 && g.find(b) != nullptr);
        rclick(at(b).x, at(b).y + 400); CHECK(popup() && editor.changing_ == 0); esc();
        // Mở project khác khi menu còn mở.
        editor.selection_ = {b}; openChange(b); CHECK(editor.changing_ == b); editor.applyProject(Project{}); frame(3); CHECK(editor.changing_ == 0); esc(); CHECK(editor.placed_.empty());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
