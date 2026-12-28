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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact42/settings.json");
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
        std::vector<NodeId> ids; const char* names[] = {"Text", "Hash", "Compare", "Text", "Hash", "Note"};
        for (int i = 0; i < 6; ++i) ids.push_back(make(names[i], static_cast<float>((i * 37) % 90), static_cast<float>((i * 53) % 70)));
        CHECK(g.connect(ids[0], 0, ids[1], 0) && g.connect(ids[1], 0, ids[2], 0) && g.connect(ids[3], 0, ids[4], 0) && g.connect(ids[4], 0, ids[2], 1));
        editor.selection_.clear(); frame(5); const ImVec2 note = pos(ids[5]);
        ctrl(ImGuiKey_L); frame(3);
        CHECK(pos(ids[0]).x < pos(ids[1]).x && pos(ids[1]).x < pos(ids[2]).x && pos(ids[3]).x == pos(ids[0]).x && pos(ids[5]).x == note.x && pos(ids[5]).y == note.y);
        const auto portY = [&](NodeId id, bool input, int i) { const auto l = layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, pos(id), 1); return portPos(l, input, i).y; };
        CHECK(std::abs(portY(ids[0], false, 0) - portY(ids[1], true, 0)) < 40);
        ctrl(ImGuiKey_Z); frame(3); CHECK(pos(ids[0]).x == 0 && pos(ids[1]).x == 37); ctrl(ImGuiKey_Y); frame(3);
        // Chỉ hai node đang chọn.
        const ImVec2 still = pos(ids[2]); editor.selection_ = {ids[0], ids[1]}; ctrl(ImGuiKey_L); frame(3); CHECK(pos(ids[2]).x == still.x && pos(ids[2]).y == still.y);
        // Căn và chia đều.
        editor.selection_ = {ids[0], ids[3], ids[1]}; using A = Editor::Align;
        editor.alignSelected(A::Left); CHECK(pos(ids[0]).x == pos(ids[1]).x && pos(ids[3]).x == pos(ids[1]).x);
        editor.alignSelected(A::SpaceDown); frame(2);
        const auto box = [&](NodeId id) { return layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, pos(id), 1).frame; };
        for (NodeId a : editor.selection_) for (NodeId b : editor.selection_) if (a != b) CHECK(box(a).max.y <= box(b).min.y || box(b).max.y <= box(a).min.y);
        editor.alignSelected(A::Bottom); CHECK(std::abs(box(ids[0]).max.y - box(ids[1]).max.y) < 1); editor.alignSelected(A::SpaceAcross); editor.alignSelected(A::Top); CHECK(pos(ids[0]).y == pos(ids[1]).y); editor.alignSelected(A::Right);
        CHECK(std::abs(box(ids[0]).max.x - box(ids[3]).max.x) < 1);
        // Trong nhóm, và menu.
        editor.selection_ = {ids[0], ids[1]}; editor.groupSelected(); frame(3); editor.selection_.clear(); ctrl(ImGuiKey_L); frame(3);
        const NodeId shell = editor.typeOf(ids[2]) >= 0 ? editor.placed_.back().id : 0; (void)shell;
        for (const auto& p : editor.placed_) if (g.find(p.id)->groupRole() == GroupRole::Shell) editor.openGroup_ = p.id; frame(5); CHECK(editor.view_ != 0); ctrl(ImGuiKey_L); frame(5);
        rclick(900, 700); CHECK(popup()); key(ImGuiKey_Escape); frame(2); editor.selectAll(); frame(2); const ImVec2 head = at(ids[0]); rclick(head.x + 50, head.y + 8); CHECK(popup()); key(ImGuiKey_Escape);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
