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
#include "core/table_node.h"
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact101/settings.json");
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
        // S-box: Open tables... mở DDT và LAT, rê chuột và click vào một ô.
        const NodeId box = make("S-box", 0, 0); Node& node = *g.find(box);
        editor.selection_ = {box}; frame(5); ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        const auto hover = [&](ImGuiID want) { for (float y = 40; y < pw->Size.y; y += 6) { move(pw->Pos.x + 80, pw->Pos.y + y); if (ImGui::GetCurrentContext()->HoveredId == want) return pw->Pos.y + y; } return -1.0f; };
        const ImGuiID base = ImHashData(&box, sizeof box, pw->ID);
        float y = hover(ImHashStr("Open tables...", 0, base)); CHECK(y > 0); click(pw->Pos.x + 80, y); frame(5);
        CHECK(editor.viewer_ && editor.viewer_->kind == Editor::ViewerKind::Sbox && editor.sboxShown_.size == 256 && editor.sboxShown_.ddt.size() == 65536);
        const auto child = [&](const char* name) { ImGuiWindow* found = nullptr; for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (c->WasActive && std::strstr(c->Name, name)) found = c; return found; };
        ImGuiWindow* ddt = child("/ddt_"); CHECK(ddt != nullptr);
        if (ddt) { CHECK(!ddt->ScrollbarY && ddt->DrawList->VtxBuffer.Size > 65536 * 4); std::printf("ddt 256: %.0fx%.0f in %.0fx%.0f\n", ddt->ContentSize.x, ddt->ContentSize.y, ddt->Size.x, ddt->Size.y); }
        // Bảng Heys 16 phần tử: ô có số, có tên hàng và cột. Click ô (B, 2) chép "0B 02".
        static_cast<TableNode&>(node).usePreset(3); frame(5); CHECK(editor.sboxShown_.size == 16 && editor.sboxShown_.ddt[0xB * 16 + 2] == 8);
        ddt = child("/ddt_");
        if (ddt) {
            const ImVec2 o = ddt->DC.CursorStartPos; const float hd = ImGui::GetTextLineHeight() * 1.6f;
            const float cell = std::min(std::min(ddt->Size.x - hd, ddt->Size.y - hd) / 16, 40.0f * editor.scale_); std::printf("cell %.1f\n", cell);
            click(o.x + hd + cell * 2.5f, o.y + hd + cell * 11.5f); frame(3);
            CHECK(std::string(ImGui::GetClipboardText()) == "0B 02");
        }
        // Trang Linear.
        ImGuiTabBar* bar = nullptr; auto& bars = ImGui::GetCurrentContext()->TabBars; for (int i = 0; i < bars.GetMapSize(); ++i) if (auto* b = bars.TryGetMapData(i)) bar = b;
        CHECK(bar != nullptr && bar->Tabs.Size == 2);
        if (bar && bar->Tabs.Size == 2) { click(bar->BarRect.Min.x + bar->Tabs[1].Offset + 20, bar->BarRect.Min.y + 8); frame(5); }
        ImGuiWindow* lat = child("/lat_"); CHECK(lat != nullptr);
        if (lat) { const ImVec2 o = lat->DC.CursorStartPos; const float hd = ImGui::GetTextLineHeight() * 1.6f; const float cell = std::min(std::min(lat->Size.x - hd, lat->Size.y - hd) / 16, 40.0f * editor.scale_);
            click(o.x + hd + cell * 4.5f, o.y + hd + cell * 11.5f); frame(3); CHECK(std::string(ImGui::GetClipboardText()) == "0B 04"); }
        // Bảng hỏng thì không có nút, node bị xóa thì cửa sổ đóng.
        // Matrix: panel có PROPERTIES, MixColumns là MDS.
        { const NodeId mx = make("Matrix", 0, 300); editor.selection_ = {mx}; frame(5);
          CHECK(editor.facts_.second.size() == 5 && editor.facts_.second[2][1] == "5" && editor.facts_.second[4][1] == "yes");
          static_cast<TableNode&>(*g.find(mx)).usePreset(1); frame(5); CHECK(editor.facts_.second.size() == 5 && editor.facts_.second[4][1] == "yes");
          editor.selection_ = {box}; frame(3); }
        node.setLocal(TableNode::table, Bytes(12, 0)); frame(5); CHECK(editor.viewer_); editor.selection_ = {box}; editor.removeSelected(); frame(5); CHECK(!editor.viewer_);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
