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
#include "core/group_test.h"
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact100/settings.json");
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

        // Diffusion Test: chọn nhóm trong panel, mở bảng bit, chọn vòng.
        using D = DiffusionTestNode;
        const NodeId st = make("State", 0, 0), box = make("S-box", 300, 0), perm = make("Permutation", 500, 0), v = make("Hex", 700, 0);
        CHECK(g.connect(st, 0, box, 0) && g.connect(box, 0, perm, 0) && g.connect(perm, 0, v, 0));
        editor.selection_ = {box, perm}; frame(2); editor.groupSelected(); frame(3); const NodeId group = *editor.selection_.begin();
        const NodeId in = endOf(g, editor.projectNodes(), group, GroupRole::Inputs), out = endOf(g, editor.projectNodes(), group, GroupRole::Outputs);
        editor.showGroup(group); frame(3); const NodeId prev = make("Previous Round", 0, 200); g.find(prev)->setChoice(0, 3); const int port = g.linkTo(box, 0)->fromPort; g.disconnect(box, 0);
        CHECK(g.connect(in, port, prev, 0) && g.connect(prev, 0, box, 0) && g.connect(perm, 0, prev, 1)); g.find(out)->setChoice(0, 1); g.find(out)->setNumber(0, 5); editor.showGroup(0); frame(3);
        const NodeId test = make("Diffusion Test", 300, 400); Node& node = *g.find(test);
        const auto settle = [&] { for (int i = 0; i < 5000 && (frame(1), node.busy()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); frame(2); };
        editor.selection_ = {test}; frame(5); ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        const auto hover = [&](ImGuiID want) { for (float y = 40; y < pw->Size.y; y += 6) { move(pw->Pos.x + 80, pw->Pos.y + y); if (ImGui::GetCurrentContext()->HoveredId == want) return pw->Pos.y + y; } return -1.0f; };
        const ImGuiID base = ImHashData(&test, sizeof test, pw->ID); int number = D::Group;
        float y = hover(ImHashStr("##group", 0, ImHashData(&number, sizeof number, base))); CHECK(y > 0); click(pw->Pos.x + 80, y); frame(3); CHECK(popup());
        ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + ImGui::GetStyle().WindowPadding.y + 0.4f * ImGui::GetTextLineHeightWithSpacing()); frame(3); CHECK(node.numbers()[D::Group].value == group);
        const auto start = std::chrono::steady_clock::now(); settle(); std::printf("%s | %s, %.0f ms\n", node.error().c_str(), node.status().c_str(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        CHECK(node.error().empty() && node.status().find("No full diffusion") == 0);  // không có MixColumns thì mỗi byte đi riêng
        y = hover(ImHashStr("Open bit map...", 0, base)); CHECK(y > 0); click(pw->Pos.x + 80, y); frame(5); CHECK(editor.viewer_ && editor.viewer_->kind == Editor::ViewerKind::Diffusion);
        ImGuiWindow* map = nullptr; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (c->WasActive && std::strstr(c->Name, "/map_")) map = c; CHECK(map != nullptr);
        if (map) { move(map->Pos.x + 20, map->Pos.y + 20); frame(20); CHECK(map->DrawList->VtxBuffer.Size > 1000 && map->Pos.y + 128 < ImGui::GetIO().DisplaySize.y); std::printf("%d vertices, map %.0fx%.0f in %.0fx%.0f\n", map->DrawList->VtxBuffer.Size, map->ContentSize.x, map->ContentSize.y, map->Size.x, map->Size.y); CHECK(!map->ScrollbarY); }
        ImGuiTable* t = nullptr; auto& tables = ImGui::GetCurrentContext()->Tables; for (int i = 0; i < tables.GetMapSize(); ++i) if (auto* k = tables.TryGetMapData(i)) t = k; CHECK(t != nullptr);
        if (t) { click(t->OuterRect.Min.x + 20, t->OuterRect.Min.y + ImGui::GetTextLineHeight() * 1.6f + ImGui::GetStyle().CellPadding.y * 3); frame(3); CHECK(editor.diffusionRound_ == 0); }
        // Node đổi hoặc bị xóa khi cửa sổ đang mở.
        g.find(out)->setNumber(0, 2); frame(1); settle(); CHECK(editor.viewer_); editor.selection_ = {test}; editor.removeSelected(); frame(5); CHECK(!editor.viewer_);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
