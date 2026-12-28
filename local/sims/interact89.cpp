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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact89/settings.json");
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
        // Đặt một node Hash sát mép phải canvas khi panel còn đóng.
        const auto atEdge = [&] { editor.selection_.clear(); frame(40); ImGuiWindow* canvas = ImGui::FindWindowByName("Canvas"); const NodeId id = make("Hash", 0, 0); auto& p = editor.placed_.back(); p.pos = ImVec2((canvas->Size.x - 215) / editor.worldScale() - editor.pan_.x, 300 - editor.pan_.y); editor.selection_.clear(); frame(40); CHECK(!editor.propertiesShown_); return id; };
        const auto seen = [&](NodeId id) { ImGuiWindow* canvas = ImGui::FindWindowByName("Canvas"); return at(id).x + editor.theme_.nodeWidth * editor.worldScale() <= canvas->Pos.x + canvas->Size.x; };
        // Click: node giữ nguyên vị trí, canvas dời để node không bị che.
        const NodeId a = atEdge(); const ImVec2 was = pos(a), where = at(a);
        click(where.x + 60, where.y + 12); frame(10);
        CHECK(editor.propertiesShown_ && editor.selection_ == std::set<NodeId>{a} && pos(a).x == was.x && pos(a).y == was.y && seen(a));
        // Kéo: node dời đúng bằng đoạn chuột đi.
        const NodeId b = atEdge(); const ImVec2 b0 = pos(b), b1 = at(b);
        move(b1.x + 60, b1.y + 12); down(); move(b1.x + 40, b1.y + 212); move(b1.x + 30, b1.y + 252); up(); frame(10);
        CHECK(editor.propertiesShown_ && std::abs(pos(b).x - b0.x + 30) <= 8 && std::abs(pos(b).y - b0.y - 240) <= 8 && seen(b));  // 8: hút vào hàng
        // Đổi độ rộng: rộng thêm đúng bằng đoạn chuột đi, không bị cộng thêm đoạn canvas dời.
        const NodeId c = atEdge(); for (auto& p : editor.placed_) if (p.id == c) p.pos = ImVec2(p.pos.x - 60, p.pos.y + 200); frame(3); const ImVec2 c1 = at(c); const float w = editor.theme_.nodeWidth;
        move(c1.x + w - 2, c1.y + 60); down(); CHECK(editor.resizeNode_ == c); move(c1.x + w + 20, c1.y + 60); move(c1.x + w + 38, c1.y + 60); up(); frame(10);
        CHECK(std::abs(editor.placedOf(c).shape.width - w - 40) <= 2 && editor.propertiesShown_);
        // Dây: thả vào port nào thì nối port đó.
        const NodeId t = make("Text", 0, 0), h = make("Hash", 0, 0); g.find(t)->setLocal(0, toBytes("x"));
        { ImGuiWindow* canvas = ImGui::FindWindowByName("Canvas"); editor.selection_.clear(); frame(40); const float x = (canvas->Size.x - 215) - editor.pan_.x; for (auto& p : editor.placed_) { if (p.id == t) p.pos = ImVec2(x, 20 - editor.pan_.y); if (p.id == h) p.pos = ImVec2(x - 400, 20 - editor.pan_.y); } frame(3); }
        const auto port = [&](NodeId id, bool input, int i) { const NodeView view = editor.viewOf(editor.placedOf(id)); return portPos(layoutNode(view, editor.theme_, at(id), editor.worldScale()), input, i); };
        const ImVec2 from = port(t, false, 0), to = port(h, true, 0);
        move(from.x, from.y); down(); CHECK(editor.wireDrag_.has_value()); move(to.x + 60, to.y + 20); move(to.x, to.y); up(); frame(10);
        CHECK(g.linkTo(h, 0) && g.linkTo(h, 0)->from == t);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
