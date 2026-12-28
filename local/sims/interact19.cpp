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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact19/settings.json");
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
        ImGuiWindow* c = ImGui::FindWindowByName("Canvas");
        const NodeId a = make("Hex", 0, 0), b = make("Hash", 300, 60), o = make("Text", 0, 400);
        g.find(a)->setLocal(0, {1, 2, 3}); CHECK(g.connect(a, 0, b, 0)); frame(3); const Bytes want = g.find(b)->outputValue(0); CHECK(want.size() == 32);
        editor.selection_.clear(); frame(2); ctrl(ImGuiKey_V); ctrl(ImGuiKey_C); ctrl(ImGuiKey_X); CHECK(g.nodes().size() == 3);
        // chép hai node, dán ở con trỏ, giữ dây; dán lần nữa thì lệch đi
        editor.selection_ = {a, b}; frame(3); ctrl(ImGuiKey_C); CHECK(g.nodes().size() == 3 && editor.selection_.size() == 2);
        move(c->Pos.x + 700, 700); ctrl(ImGuiKey_V); CHECK(g.nodes().size() == 5 && g.links().size() == 2 && editor.selection_.size() == 2 && !editor.selection_.contains(a));
        NodeId pb = 0; for (NodeId id : editor.selection_) if (g.find(id)->title() == "Hash") pb = id; CHECK(pb && g.find(pb)->outputValue(0) == want);
        { float x = 0, y = 0; for (NodeId id : editor.selection_) { x += at(id).x / 2; y += at(id).y / 2; } CHECK(std::abs(x + 100 - c->Pos.x - 700) < 2 && std::abs(y + 15 - 700) < 2); }
        const auto one = editor.selection_; ctrl(ImGuiKey_V); CHECK(g.nodes().size() == 7 && editor.selection_ != one); for (NodeId id : editor.selection_) for (NodeId q : one) CHECK(std::abs(at(id).x - at(q).x) > 5);
        // cắt là một bước undo; dán lại được
        const auto two = editor.selection_; ctrl(ImGuiKey_X); CHECK(g.nodes().size() == 5); ctrl(ImGuiKey_Z); CHECK(g.nodes().size() == 7); ctrl(ImGuiKey_Z); ctrl(ImGuiKey_Z); CHECK(g.nodes().size() == 3 && g.links().size() == 1);
        ctrl(ImGuiKey_A); CHECK(editor.selection_ == std::set<NodeId>({a, b, o}));
        // phím không đụng tới node khi đang nhập hex hoặc text
        editor.selection_ = {a}; frame(4); editor.hex_.node = a; editor.hex_.input = 0; editor.hex_.cursor = {}; const auto pan = editor.pan_; const float z = editor.zoom_;
        ctrl(ImGuiKey_X); ctrl(ImGuiKey_V); ctrl(ImGuiKey_A); ImGui::GetIO().AddInputCharacter('f'); key(ImGuiKey_F); CHECK(g.nodes().size() == 3 && editor.selection_.size() == 1 && editor.zoom_ == z && editor.pan_.x == pan.x && editor.hex_.cursor.nibble == 15);
        key(ImGuiKey_Escape); CHECK(editor.hex_.node == 0);
        // F: mọi node vào tầm nhìn
        make("XOR", 4000, 3000); editor.selection_.clear(); editor.pan_ = ImVec2(-9000, 0); frame(3); key(ImGuiKey_F); for (auto& p : editor.placed_) { ImVec2 q = at(p.id); CHECK(q.x > c->Pos.x && q.x < c->Pos.x + c->Size.x && q.y > 0 && q.y < c->Size.y); }
        // nhóm: chép cả nhóm, dán vào trong chính bản gốc; Inputs/Outputs một mình thì không chép
        editor.selection_ = {a, b}; frame(3); ctrl(ImGuiKey_G); const NodeId group = *editor.selection_.begin(); const auto before = g.nodes().size(); ctrl(ImGuiKey_C);
        editor.showGroup(group); frame(4); ctrl(ImGuiKey_V); CHECK(g.nodes().size() == before + 5 && editor.selection_.size() == 1 && editor.placedOf(*editor.selection_.begin()).group == group);
        const NodeId in = endOf(g, editor.placed_, group, GroupRole::Inputs); editor.selection_ = {in}; frame(3); ctrl(ImGuiKey_C); ctrl(ImGuiKey_X); CHECK(g.find(in) && importProject(ImGui::GetClipboardText(), builtinNodes()).nodes.size() == 5 && g.nodes().size() == before + 5);
        ctrl(ImGuiKey_A); for (NodeId id : editor.selection_) CHECK(editor.placedOf(id).group == group);
        ctrl(ImGuiKey_X); CHECK(g.find(in));  // có Inputs trong lựa chọn: xem canGroup()
        // dán sang project khác, chuột ngoài canvas
        editor.showGroup(0); editor.selection_ = {o}; g.find(o)->setLocal(0, toBytes("hello")); frame(3); ctrl(ImGuiKey_C); editor.applyProject(Project{}); frame(4); CHECK(g.nodes().empty()); move(5, 500); ctrl(ImGuiKey_V);
        CHECK(g.nodes().size() == 1 && toString(g.nodes().begin()->second->outputValue(0)) == "hello"); { ImVec2 q = at(g.nodes().begin()->first); CHECK(q.x > c->Pos.x && q.x < c->Pos.x + c->Size.x && q.y > 0 && q.y < c->Size.y); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
