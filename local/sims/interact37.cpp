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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact37/settings.json");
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

        (void)rclick; (void)item; (void)at; (void)pos; (void)ctrl;
        const NodeId a = make("Hex", 0, 0), c = make("Hex", 0, 300), cmp = make("Compare", 300, 0);
        Bytes x(5000), y; for (std::size_t i = 0; i < x.size(); ++i) x[i] = static_cast<std::uint8_t>(i * 7);
        y = x; y[100] ^= 1; y[101] ^= 1; y[4000] ^= 0x80; y.resize(5100, 9);
        g.find(a)->setLocal(0, x); g.find(c)->setLocal(0, y); CHECK(g.connect(a, 0, cmp, 0) && g.connect(c, 0, cmp, 1));
        editor.selection_ = {cmp}; frame(10);
        ImGuiWindow* panel = ImGui::FindWindowByName("Properties");
        for (float py = 60; py < 300 && !editor.viewer_; py += 8) { click(panel->Pos.x + 100, panel->Pos.y + py); if (popup() && !editor.viewer_) { key(ImGuiKey_Escape); frame(3); } }
        CHECK(popup() && editor.viewer_ && editor.viewer_->kind == Editor::ViewerKind::Diff);
        auto& b = editor.bytes_;
        CHECK(b.lines.different.ranges.size() == 3 && b.lines.different.bytes == 103 && b.anchor == 100 && b.caret == 101);
        key(ImGuiKey_Enter); frame(2); CHECK(b.anchor == 4000 && b.top <= 250 && b.top + b.visible > 250);
        key(ImGuiKey_Enter); frame(2); CHECK(b.anchor == 5000 && b.caret == 5099);
        key(ImGuiKey_Enter); frame(2); CHECK(b.anchor == 100);
        key(ImGuiKey_DownArrow); CHECK(b.anchor == 117 && b.caret == 117);
        // Bấm vào lưới bên phải: hai lưới dùng chung vùng chọn và vị trí cuộn.
        ImGuiWindow* right = nullptr; for (ImGuiWindow* k : ImGui::GetCurrentContext()->Windows) if (k->Active && std::strstr(k->Name, "/b_")) right = k;
        CHECK(right != nullptr); if (right) { click(right->Pos.x + 100, right->Pos.y + 30); std::printf("anchor %zu top %lld\n", b.anchor, (long long)b.top); CHECK(b.anchor != 117 && b.anchor / 16 >= static_cast<std::size_t>(b.top) && b.anchor / 16 <= static_cast<std::size_t>(b.top) + 1); }
        // Dữ liệu đổi khi đang xem.
        g.find(c)->setLocal(0, x); frame(5); CHECK(b.lines.different.ranges.empty() && popup()); key(ImGuiKey_Enter); frame(2);
        g.find(a)->setLocal(0, {}); g.find(c)->setLocal(0, {}); frame(5); CHECK(popup()); key(ImGuiKey_Escape); frame(3); CHECK(!popup());
        CHECK(!g.find(a)->comparesInputs());
        // Một byte bị chèn: phần sau vẫn khớp; tắt đi thì so theo vị trí.
        { const NodeId c = make("Compare", 0, 900); frame(3); Bytes one; for (int i = 0; i < 300; ++i) one.push_back(std::uint8_t(i * 7 + i / 5)); Bytes two = one; two.insert(two.begin() + 40, 0xEE); g.find(c)->setLocal(0, one); g.find(c)->setLocal(1, two); editor.openViewer({Editor::ViewerKind::Diff, c}); frame(5);
          auto& v = editor.bytes_; CHECK(v.linedUp && v.lines.different.bytes == 1 && v.lines.length == 301 && v.caret == 40); key(ImGuiKey_DownArrow); frame(3); CHECK(v.caret == 56);
          v.lineUp = false; v.seen.clear(); frame(3); CHECK(!v.linedUp && v.lines.different.bytes > 200); v.lineUp = true; v.seen.clear(); frame(3); CHECK(v.linedUp);
          Bytes noise(300); for (int i = 0; i < 300; ++i) noise[i] = std::uint8_t(i * i * 31 + 9); g.find(c)->setLocal(1, noise); frame(5); CHECK(!v.linedUp && v.lines.different.bytes > 200);
          g.find(c)->setLocal(0, {}); g.find(c)->setLocal(1, {}); frame(3); key(ImGuiKey_Escape); frame(3); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
