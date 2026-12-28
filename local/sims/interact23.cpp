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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact23/settings.json");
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

        frame(5);
        const NodeId a = make("Hex", 60, 120), b = make("Hex", 700, 120), n = make("Note", 0, 0); frame(3);
        auto num = [&](int i) { return *g.find(n)->numbers()[i].value; };
        auto world = [&](NodeId id, float x, float y) { const ImVec2 p = at(id); const float z = editor.worldScale(); return ImVec2(p.x + x * z, p.y + y * z); };
        // đổi kích thước bằng góc: một bước undo
        editor.selection_.clear(); frame(3);
        ImVec2 c0 = world(n, num(0) - 5, num(1) - 5); drag(c0.x, c0.y, c0.x + 320 * editor.worldScale(), c0.y + 260 * editor.worldScale()); frame(3);
        CHECK(std::abs(num(0) - 600) <= 2 && std::abs(num(1) - 400) <= 2 && editor.resizeNote_ == 0 && pos(n).x == 0 && pos(n).y == 0);
        editor.undo(); frame(3); CHECK(num(0) == 280 && num(1) == 140 && g.nodes().size() == 3);
        editor.redo(); frame(3); CHECK(std::abs(num(0) - 600) <= 2);
        // ghi chú nằm dưới: click node bên trong chọn node
        CHECK(editor.placed_.front().id == n);
        { const ImVec2 p = world(a, 60, 12); click(p.x, p.y); CHECK(editor.selection_ == std::set<NodeId>{a}); }
        // click vùng trống trong khung: bỏ chọn; khoanh trong khung: chọn node, không chọn ghi chú
        { const ImVec2 p = world(n, 30, 370); click(p.x, p.y); CHECK(editor.selection_.empty()); }
        { const ImVec2 p = world(n, 20, 380), q = world(a, 80, 20); drag(p.x, p.y, q.x, q.y); CHECK(editor.selection_ == std::set<NodeId>{a}); CHECK(pos(n).x == 0); }
        // kéo ghi chú: node trong khung đi theo, node ngoài thì không
        editor.selection_.clear(); frame(3);
        { const ImVec2 pa = pos(a), pb = pos(b), p = world(n, 40, 15); drag(p.x, p.y, p.x + 30, p.y + 40); frame(3); const float dx = pos(n).x, dy = pos(n).y;
          CHECK(dx > 5 && dy > 5 && std::abs(pos(a).x - pa.x - dx) < 0.1f && std::abs(pos(a).y - pa.y - dy) < 0.1f && pos(b).x == pb.x && pos(b).y == pb.y);
          CHECK(editor.selection_ == std::set<NodeId>{n});
          editor.undo(); frame(3); CHECK(pos(a).x == pa.x && pos(n).x == 0); }
        // kéo node trong khung thì ghi chú đứng yên
        { const ImVec2 p = world(a, 60, 12); const float x = pos(a).x; drag(p.x, p.y, p.x + 20, p.y); CHECK(pos(a).x > x && pos(n).x == 0); }
        // khoanh trọn khung thì chọn cả ghi chú
        editor.selection_.clear(); editor.pan_ = ImVec2(60, 60); frame(3);
        { const ImVec2 p = world(n, -20, -20), q = world(n, num(0) + 20, num(1) + 20); drag(p.x, p.y, q.x, q.y); CHECK(editor.selection_.contains(n) && editor.selection_.contains(a) && !editor.selection_.contains(b)); }
        // click phải: chữ thì ra menu của node, vùng trống thì ra menu thêm node
        editor.selection_.clear(); frame(3);
        { const ImVec2 p = world(n, 40, 15); rclick(p.x, p.y); CHECK(popup() && editor.selection_.contains(n)); key(ImGuiKey_Escape); frame(3); std::printf("after escape %d\n", popup()); if (popup()) { click(900, 900); frame(3); } CHECK(!popup()); editor.selection_.clear(); frame(3);
          const ImVec2 q = world(n, 30, 370); rclick(q.x, q.y); CHECK(popup() && editor.selection_.empty()); click(900, 900); frame(3); CHECK(!popup()); }
        // chép, dán, xóa
        editor.selection_ = {n}; g.find(n)->setName("Ghi chú\nhai dòng"); frame(3); { const ImVec2 p = world(n, 300, 300); move(p.x, p.y); }
        ctrl(ImGuiKey_C); ctrl(ImGuiKey_V); frame(3); CHECK(g.nodes().size() == 4 && g.find(*editor.selection_.begin())->name() == "Ghi chú\nhai dòng" && editor.selection_.size() == 1);
        key(ImGuiKey_Delete); frame(3); CHECK(g.nodes().size() == 3);
        // số lạ trong project, mọi theme, chữ rất dài, zoom
        g.find(n)->setNumber(0, -5); g.find(n)->setNumber(1, std::nullopt); frame(3); g.find(n)->setNumber(0, 9000000000LL); frame(3); editor.fitView(); frame(3); g.find(n)->setNumber(0, 300); g.find(n)->setNumber(1, 200);
        g.find(n)->setName(std::string(3000, 'x') + "\nđuôi"); frame(3); editor.fitView(); frame(3);
        for (int t = 0; t < 6; ++t) for (int c = 0; c < 6; ++c) { editor.settings_.theme = static_cast<ThemeId>(t); g.find(n)->setChoice(0, c); frame(2); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
