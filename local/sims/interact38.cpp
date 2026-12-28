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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact38/settings.json");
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
        const NodeId node = make("Byte Statistics", 0, 0);
        Bytes data(200000); for (std::size_t i = 100000; i < data.size(); ++i) data[i] = static_cast<std::uint8_t>((i * 2654435761u) >> 13);
        g.find(node)->setLocal(0, data); editor.selection_ = {node}; frame(10);
        // Mở bằng chữ Statistics trong panel.
        ImGuiWindow* panel = ImGui::FindWindowByName("Properties"); CHECK(panel != nullptr);
        for (float y = 400; y < panel->Size.y - 10 && !popup(); y += 8) { move(panel->Pos.x + panel->Size.x - 40, panel->Pos.y + y); if (ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand) click(panel->Pos.x + panel->Size.x - 40, panel->Pos.y + y); }
        CHECK(popup() && editor.viewer_ && editor.viewer_->input);
        auto& b = editor.bytes_;
        for (int i = 0; i < 2000 && !b.statistics; ++i) frame(1);
        CHECK(b.statistics && b.statistics->entropy.size() > 400 && !b.studying.valid());
        CHECK(editor.waitTime() > 0.5);
        ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window;
        // Rê khắp biểu đồ, rồi click nửa sau thì tới đoạn đó ở trang Bytes.
        for (float x = 10; x < w->Size.x; x += 37) for (float y : {120.0f, w->Size.y - 120}) move(w->Pos.x + x, w->Pos.y + y);
        click(w->Pos.x + w->Size.x * 0.75f, w->Pos.y + 160); frame(4);
        CHECK(b.anchor > 120000 && b.anchor < 180000 && b.caret - b.anchor + 1 == b.statistics->window && b.top > 0);
        // Về lại trang Statistics bằng tab, dữ liệu đổi thì tính lại.
        g.find(node)->setLocal(0, Bytes(5, 'a')); frame(4);
        b.page = Editor::BytesPage::Statistics; for (int i = 0; i < 500 && !(b.statistics && b.statistics->counts['a'] == 5); ++i) frame(1);
        CHECK(b.statistics && b.statistics->counts['a'] == 5 && b.statistics->same.size() == 2);
        for (float x = 10; x < w->Size.x; x += 97) for (float y : {120.0f, w->Size.y - 120}) move(w->Pos.x + x, w->Pos.y + y);
        for (int n : {1, 0, 3}) { g.find(node)->setLocal(0, Bytes(static_cast<std::size_t>(n), 'a')); frame(30); }
        key(ImGuiKey_Escape); frame(3); CHECK(!popup());
        // Đóng khi đang tính.
        g.find(node)->setLocal(0, Bytes(30000000, 'a')); frame(2); editor.openViewer({Editor::ViewerKind::Bytes, node, true, 0}, Editor::BytesPage::Statistics); frame(3); key(ImGuiKey_Escape); frame(3); CHECK(!popup() && !b.studying.valid());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
