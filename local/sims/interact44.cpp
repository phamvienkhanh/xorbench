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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact44/settings.json");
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
        const NodeId text = make("Text", 0, 0), hash = make("Hash", 400, 0), cmp = make("Compare", 800, 0);
        g.find(text)->setLocal(0, toBytes("hello")); CHECK(g.connect(text, 0, hash, 0) && g.connect(hash, 0, cmp, 0) && g.connect(hash, 0, cmp, 1)); editor.selection_.clear(); frame(30);
        const auto lay = [&](NodeId id) { return layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, at(id), editor.worldScale()); };
        const auto shape = [&](NodeId id) { return editor.placedOf(id).shape; };
        const auto mid = [](const Box& b) { return ImVec2((b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2); };
        const float tall = lay(cmp).frame.max.y - lay(cmp).frame.min.y;
        ImVec2 t = mid(lay(cmp).toggle); click(t.x, t.y); frame(3);
        CHECK(shape(cmp).collapsed && lay(cmp).frame.max.y - lay(cmp).frame.min.y < tall / 2 && pos(cmp).x == 800);
        // Không nối, không rút dây được khi đang thu gọn; kéo ở cạnh trái là kéo node.
        const std::size_t links = g.links().size(); const ImVec2 in = portPos(lay(cmp), true, 0); drag(in.x + 2, in.y, in.x + 2, in.y + 200); CHECK(g.links().size() == links && !popup() && std::abs(pos(cmp).y - 200) < 2);
        const ImVec2 out = portPos(lay(text), false, 0); const ImVec2 into = portPos(lay(cmp), true, 0); drag(out.x, out.y, into.x - 3, into.y); if (popup()) { key(ImGuiKey_Escape); frame(3); } CHECK(g.links().size() == links);
        CHECK(g.find(cmp)->outputValue(0) == boolBytes(true));
        t = mid(lay(cmp).toggle); click(t.x, t.y); frame(3); CHECK(!shape(cmp).collapsed);
        // Đổi độ rộng bằng mép phải, có hoàn tác.
        editor.selection_.clear(); frame(3); const Box edge = lay(hash).edge; const float ex = edge.max.x - 2, ey = edge.max.y - 6;
        move(ex, ey); frame(2); CHECK(ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeEW);
        drag(ex, ey, ex + 150, ey); frame(5); CHECK(std::abs(shape(hash).width - 350) < 2 && pos(hash).x == 400);
        ctrl(ImGuiKey_Z); frame(3); CHECK(shape(hash).width == 0); ctrl(ImGuiKey_Y); frame(3); CHECK(shape(hash).width > 340);
        { const Box e = lay(hash).edge; drag(e.max.x - 2, e.max.y - 6, e.max.x + 3000, e.max.y - 6); CHECK(shape(hash).width <= 900 && shape(hash).width > 700); }
        { const Box e = lay(hash).edge; editor.selection_.clear(); drag(e.max.x - 2, e.max.y - 6, e.max.x - 900, e.max.y - 6); CHECK(shape(hash).width == 0); }
        // Nhiều node một lúc, chép, lưu và mở lại.
        editor.selection_ = {text, hash}; editor.collapseSelected(); frame(3); CHECK(shape(text).collapsed && shape(hash).collapsed && editor.allCollapsed()); editor.duplicateSelected(); frame(3); CHECK(editor.placed_.back().shape.collapsed);
        for (WireStyle w : {WireStyle::Curved, WireStyle::Stepped}) { editor.settings_.wire = w; frame(5); }
        editor.selection_ = {text, hash}; editor.collapseSelected(); frame(2); CHECK(!shape(text).collapsed);
        // Đang nhập text thì thu gọn: ô nhập đóng lại. Nhóm cũng thu gọn được.
        editor.textEdit_ = text; editor.textFocus_ = true; frame(4); editor.selection_ = {text}; editor.collapseSelected(); frame(4); CHECK(editor.textEdit_ == 0);
        editor.groupSelected(); frame(3); NodeId shell = 0; for (const auto& p : editor.placed_) if (g.find(p.id)->groupRole() == GroupRole::Shell) shell = p.id;
        t = mid(lay(shell).toggle); click(t.x, t.y); frame(3); CHECK(shape(shell).collapsed && !editor.openGroup_ && editor.view_ == 0); ctrl(ImGuiKey_L); frame(5);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
