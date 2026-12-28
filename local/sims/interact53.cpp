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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact53/settings.json");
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
        // Thay project (hộp thoại chọn file chạy riêng) trong lúc một cửa sổ hoặc menu còn trỏ tới node cũ.
        const char* only = std::getenv("CASE");
        const auto runs = [&](const char* name) { return only == nullptr || std::string(only) == name; };
        const auto closeAll = [&] { for (int i = 0; i < 4 && popup(); ++i) { ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false); frame(2); } };
        const auto fill = [&] { NodeId last = 0; for (int i = 0; i < 12; ++i) last = make("Pack", 40.0f * i, 30.0f * i); frame(2); return last; };
        const auto noteOnly = [&] { Project p; for (int t = 0; t < (int)builtinNodes().size(); ++t) if (builtinNodes()[t].name == "Note") for (int i = 0; i < 2; ++i) { const NodeId id = p.graph.add(builtinNodes()[t].make()); p.nodes.push_back({id, t, 100.0f * i, 0}); } return p; };
        if (runs("viewer")) {
            fill(); const NodeId first = editor.placed_[0].id;
            editor.openViewer({Editor::ViewerKind::Bytes, first, false, 0}); frame(3); CHECK(popup());
            editor.applyProject(noteOnly()); frame(3); CHECK(!popup()); CHECK(!editor.viewer_);
        }
        if (runs("palette")) {
            const NodeId last = fill(); (void)last;
            editor.openPalette(); frame(3); CHECK(popup());
            ImGui::GetIO().AddInputCharactersUTF8("pack"); frame(2);
            for (int i = 0; i < 9; ++i) { ImGui::GetIO().AddKeyEvent(ImGuiKey_DownArrow, true); frame(1); ImGui::GetIO().AddKeyEvent(ImGuiKey_DownArrow, false); frame(1); }

            editor.applyProject(noteOnly()); frame(2);

            ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, false); frame(3);
            CHECK(editor.placed_.size() == 2); closeAll();
        }
        if (runs("wire")) {
            editor.applyProject(Project{}); frame(2);
            for (int i = 0; i < 5; ++i) make("Pack", 60, 300 + 90.0f * i);
            const NodeId first = make("Pack", 60, 60); frame(3);
            const auto view = editor.viewOf(editor.placedOf(first));
            const auto layout = layoutNode(view, editor.theme_, at(first), editor.worldScale());
            const ImVec2 out = portPos(layout, false, 0);
            ImGuiWindow* c = ImGui::FindWindowByName("Canvas");
            drag(out.x, out.y, out.x + 220, out.y + 10); (void)c; frame(3); CHECK(popup()); CHECK(bool(editor.addWire_));
            editor.applyProject(noteOnly()); frame(3); CHECK(!editor.addWire_);
            closeAll();
        }
        CHECK(!popup());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
