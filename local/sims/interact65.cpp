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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact65/settings.json");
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
        const auto find = [&](NodeId id) -> auto& { return editor.placedOf(id); };
        const auto portAtScreen = [&](NodeId id, bool input, int port) { return portPos(layoutNode(editor.viewOf(find(id)), editor.theme_, at(id), editor.worldScale()), input, port); };
        const auto rport = [&](NodeId id, bool input, int port) { const ImVec2 p = portAtScreen(id, input, port); rclick(p.x, p.y); };
        const auto menu = [&] { return ImGui::GetCurrentContext()->OpenPopupStack.Size > 0 ? ImGui::GetCurrentContext()->OpenPopupStack.back().Window : nullptr; };
        // Click vào dòng thứ i của menu, tính theo chiều cao chữ, bỏ qua dòng tên port.
        const auto pick = [&](float y) { ImGuiWindow* w = menu(); if (!w) { CHECK(false); return; } click(w->Pos.x + 40, w->Pos.y + y); frame(3); };
        const float row = ImGui::GetTextLineHeightWithSpacing(), top = 8 * editor.scale_ + row * 1.4f, line = ImGui::GetStyle().ItemSpacing.y + 1;
        const NodeId a = make("Text", 100, 100), b = make("Text", 100, 400), hash = make("Hash", 500, 100); editor.selection_.clear();
        g.find(a)->setLocal(0, toBytes("hello world")); g.find(b)->setLocal(0, toBytes("hello wirld")); frame(3);
        rport(a, false, 0); CHECK(popup() && editor.menuPort_ && !editor.menuPort_->input && editor.selection_.empty());
        std::printf("menu %.0f x %.0f, row %.0f\n", menu()->Size.x, menu()->Size.y, row);
        pick(top); CHECK(editor.viewer_ && editor.viewer_->kind == Editor::ViewerKind::Bytes && editor.viewer_->node == a); key(ImGuiKey_Escape); frame(3); CHECK(!popup());
        // Watch bật rồi tắt.
        rport(a, false, 0); pick(top + row * 2); CHECK(editor.watched_.size() == 1); rport(a, false, 0); pick(top + row * 2); CHECK(editor.watched_.empty());
        // So sánh: mục "Compare with another output..." là dòng thứ tư, sau một vạch ngang.
        rport(a, false, 0); pick(top + row * 3 + line); CHECK(editor.compareWith_ && editor.compareWith_->node == a);
        rport(a, false, 0); CHECK(!editor.comparable(*editor.compareWith_, {a, 0})); ImGui::GetCurrentContext()->OpenPopupStack.back().Window ? click(1200, 700) : void(); frame(3); CHECK(!popup());
        const std::size_t before = editor.placed_.size();
        rport(b, false, 0); pick(top + row * 3 + line); frame(5);
        CHECK(editor.placed_.size() == before + 1 && !editor.compareWith_); const NodeId compared = editor.placed_.back().id;
        CHECK(g.linkTo(compared, 0) && g.linkTo(compared, 0)->from == a && g.linkTo(compared, 1) && g.linkTo(compared, 1)->from == b && g.find(compared)->choices()[0].selected == 1);
        CHECK(editor.viewer_ && editor.viewer_->kind == Editor::ViewerKind::Diff && popup() && editor.bytes_.lines.different.bytes == 1); key(ImGuiKey_Escape); frame(3); CHECK(!popup());
        editor.undo(); frame(2); CHECK(editor.placed_.size() == before);
        // Input chưa nối: thêm node vào đó. Input đã nối: ngắt.
        g.connect(a, 0, hash, 0); frame(2);
        rport(hash, true, 0); CHECK(popup() && editor.menuPort_->input); ImGuiWindow* w = menu(); pick(w->Size.y - 8 * editor.scale_ - row * 0.5f); CHECK(g.linkTo(hash, 0) == nullptr);
        rport(hash, true, 0); w = menu(); pick(w->Size.y - 8 * editor.scale_ - row * 0.5f); CHECK(popup() && editor.addWire_ && editor.addWire_->fromInput && editor.addWire_->node == hash);
        const std::size_t count = editor.placed_.size(); type("base64"); key(ImGuiKey_Enter); frame(5); std::printf("placed %zu -> %zu\n", count, editor.placed_.size());
        CHECK(editor.placed_.size() == count + 1 && g.linkTo(hash, 0)); if (g.linkTo(hash, 0)) { const NodeId added = editor.placed_.back().id; CHECK(find(added).pos.x < find(hash).pos.x); }
        // Mở project khác khi menu đang mở, hoặc khi đang chọn output để so.
        frame(3); rport(b, false, 0); CHECK(popup()); editor.compareWith_ = Editor::PortRef{b, 0}; editor.applyProject(Project{}); frame(5); CHECK(!editor.compareWith_ && !popup() && editor.placed_.empty());
        // Số so với số; bool không so được; port của nhóm.
        const NodeId n1 = make("Length", 100, 100), n2 = make("Length", 100, 300), t = make("Text", 100, 500); editor.selection_.clear(); frame(3);
        CHECK(editor.comparable({n1, 0}, {n2, 0}) && !editor.comparable({n1, 0}, {t, 0}) && !editor.comparable({n1, 0}, {n1, 0}));
        editor.comparePorts({n1, 0}, {n2, 0}); frame(3); const NodeId c = editor.placed_.back().id; CHECK(g.find(c)->choices()[0].selected == 2 && g.linkTo(c, 1) && !popup());
        editor.selection_ = {t}; editor.groupSelected(); frame(5); const NodeId shell = *editor.selection_.begin(); editor.selection_.clear(); frame(2);
        std::printf("shell %d ports %d\n", shell, portCount(editor.viewOf(find(shell)), false));
        CHECK(!editor.comparable({t, 0}, {n1, 0}));
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
