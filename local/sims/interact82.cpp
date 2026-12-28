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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact82/settings.json");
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
        const auto shiftDelete = [&] { auto& io = ImGui::GetIO(); io.AddKeyEvent(ImGuiMod_Shift, true); io.AddKeyEvent(ImGuiKey_Delete, true); frame(2); io.AddKeyEvent(ImGuiKey_Delete, false); io.AddKeyEvent(ImGuiMod_Shift, false); frame(2); };
        const NodeId text = make("Text", 0, 100), one = make("Hash", 420, 100), two = make("Hash", 840, 100), view = make("Hex", 1260, 100), alone = make("Hex", 0, 700);
        g.find(text)->setLocal(0, toBytes("hello")); CHECK(g.connect(text, 0, one, 0) && g.connect(one, 0, two, 0) && g.connect(two, 0, view, 0)); frame(3);
        editor.selection_ = {one}; editor.selectConnected(true); CHECK((editor.selection_ == std::set<NodeId>{one, two, view}));
        editor.selection_ = {two}; editor.selectConnected(false); CHECK((editor.selection_ == std::set<NodeId>{text, one, two})); editor.selectConnected(true); CHECK(editor.selection_.size() == 4 && !editor.selection_.contains(alone));
        // Qua một nhóm: chọn khung nhóm, không chọn node bên trong.
        editor.selection_ = {one}; editor.groupSelected(); frame(3); const NodeId group = *editor.selection_.begin();
        editor.selection_ = {text}; editor.selectConnected(true); CHECK((editor.selection_ == std::set<NodeId>{text, group, two, view}));
        editor.showGroup(group); frame(3); editor.selection_ = {one}; editor.selectConnected(true); CHECK(editor.selection_.size() == 2); editor.showGroup(0); frame(3);
        // Giữ giá trị của output, cả của khung nhóm.
        const Bytes value = g.find(one)->outputValue(0); editor.keepValue({group, 0}); frame(3); const NodeId kept = *editor.selection_.begin();
        CHECK(g.find(kept)->title() == "Hex" && g.find(kept)->outputValue(0) == value && editor.titleOf(kept).ends_with(", kept"));
        editor.keepValue({text, 0}); frame(3); CHECK(g.find(*editor.selection_.begin())->title() == "Text" && g.find(*editor.selection_.begin())->outputValue(0) == toBytes("hello"));
        // Shift+Delete, rồi hoàn tác.
        frame(30); editor.selection_ = {two}; frame(3); const auto before = g.nodes().size(); shiftDelete(); CHECK(g.nodes().size() == before - 1 && g.linkTo(view, 0) && g.find(view)->outputValue(0) == value);
        frame(30); ctrl(ImGuiKey_Z); CHECK(g.nodes().size() == before && g.linkTo(view, 0)->from == two && g.find(view)->outputValue(0) != value);
        // Menu của output: mở được và vẽ được.
        editor.selection_.clear(); const NodeView v = editor.viewOf(editor.placedOf(two)); editor.menuPort_ = Editor::PortHover{two, false, 0, 0};
        const ImVec2 q = portPos(layoutNode(v, editor.theme_, at(two), editor.worldScale()), false, 0); rclick(q.x, q.y); CHECK(popup()); frame(3); key(ImGuiKey_Escape);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
