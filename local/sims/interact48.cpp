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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact48/settings.json");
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
        const NodeId text = make("Text", 0, 0), aes = make("AES Encrypt", 500, 0), num = make("Math", 0, 500); g.find(text)->setLocal(0, toBytes("hello")); editor.selection_.clear(); frame(30);
        const auto lay = [&](NodeId id) { return layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, at(id), editor.worldScale()); };
        const auto tips = [&] { int n = 0; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) n += c->Active && (c->Flags & ImGuiWindowFlags_Tooltip) && !c->Hidden; return n; };
        const auto at0 = [&](NodeId id, bool input, int i) { const ImVec2 p = portPos(lay(id), input, i); move(p.x, p.y); };
        // Hiện trễ, rời đi thì mất.
        at0(aes, true, 0); CHECK(editor.portHover_ && editor.portHover_->node == aes && editor.portHover_->input && tips() == 0); frame(25); CHECK(tips() == 1);
        move(5000, 5000); frame(3); CHECK(!editor.portHover_ && tips() == 0);
        // Mọi port của mọi loại node, có và không có dữ liệu.
        { const auto& t = builtinNodes(); for (int i = 0; i < (int)t.size(); ++i) { if (t[i].group.empty()) continue; editor.addNode(i, ImVec2(0, 800)); const NodeId id = editor.placed_.back().id; editor.selection_.clear(); editor.goTo(id); editor.selection_.clear(); frame(30);
            const NodeView v = editor.viewOf(editor.placedOf(id)); for (bool in : {true, false}) for (int p = 0; p < portCount(v, in); ++p) { if (!(in ? v.in.inputs()[p].visible : v.out.outputs()[p].visible)) continue; at0(id, in, p); frame(20); if (tips() != 1) { std::printf("%s %d %d: %d\n", t[i].name.c_str(), in, p, tips()); ++failures; } }
            editor.selection_ = {id}; editor.removeSelected(); frame(2); } }
        editor.pan_ = ImVec2(100, 100); editor.selection_.clear(); frame(3);
        // Port đã nối: chỉ một chú thích, không có thêm chú thích của dây.
        CHECK(g.connect(text, 0, aes, 0)); frame(3); at0(aes, true, 0); frame(25); CHECK(tips() == 1 && editor.portHover_); at0(text, false, 0); frame(25); CHECK(tips() == 1);
        // Đang kéo dây thì không hiện.
        down(); move(600, 700); frame(25); CHECK(!editor.portHover_ && tips() == 0); up(); frame(3); if (popup()) { key(ImGuiKey_Escape); click(ox + 900, 700); } frame(3);
        // Nhóm và node thu gọn.
        editor.selection_ = {aes}; editor.groupSelected(); frame(5); NodeId shell = 0; for (const auto& p : editor.placed_) if (g.find(p.id)->groupRole() == GroupRole::Shell) shell = p.id;
        editor.selection_.clear(); frame(3); at0(shell, true, 0); frame(25); CHECK(tips() == 1);
        editor.selection_ = {text}; editor.collapseSelected(); editor.selection_.clear(); frame(3); at0(text, false, 0); frame(25); CHECK(!editor.portHover_);
        // Xóa node khi chuột đang ở trên port.
        at0(num, true, 0); frame(25); CHECK(tips() == 1); editor.selection_ = {num}; editor.removeSelected(); frame(3); CHECK(!editor.portHover_);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
