#include <cstring>
#include <cmath>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact4/settings.json");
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


        auto wheel = [&](float x, float y, float n) { move(x, y); ImGui::GetIO().AddMouseWheelEvent(0, n); frame(3); };
        editor.addNode(3, ImVec2(100, 100)); editor.addNode(2, ImVec2(500, 100)); editor.addNode(29, ImVec2(500, 400));
        editor.selection_.clear(); frame(3);
        auto sx = [&](float x) { return ox + (x + editor.pan_.x) * editor.zoom_; };
        auto sy = [&](float y) { return (y + editor.pan_.y) * editor.zoom_; };
        auto near = [](float a, float b) { return std::abs(a - b) < 0.6f; };
        // điểm dưới chuột đứng yên
        wheel(ox + 500, 100, 5); CHECK(editor.zoom_ > 1.6f && near(sx(500), ox + 500) && near(sy(100), 100));
        for (float z : {2.0f, 0.5f}) {
            editor.setZoom(z, ImVec2(0, 0)); editor.pan_ = ImVec2(z > 1 ? -80 : 60, z > 1 ? -60 : 40); editor.selection_.clear(); frame(3);
            click(sx(560), sy(110)); CHECK(editor.selection_ == std::set<NodeId>{2});             // chọn
            const ImVec2 was = pos(2); drag(sx(560), sy(110), sx(560) + 40, sy(110) + 20);
            CHECK(near(pos(2).x, was.x + 40 / z) && near(pos(2).y, was.y + 20 / z));                // kéo theo tỉ lệ
            drag(sx(pos(2).x + 60), sy(pos(2).y + 10), sx(560), sy(110));
            click(ox + 1000, 900); 
            drag(sx(300), sy(149), sx(pos(2).x), sy(pos(2).y + 49)); CHECK(g.linkTo(2, 0) != nullptr); // nối
            drag(sx(pos(2).x), sy(pos(2).y + 49), ox + 1000, 900); CHECK(g.linkTo(2, 0) == nullptr);   // ngắt
            click(ox + 1000, 900);
            click(sx(160), sy(100 + 77)); CHECK(editor.textEdit_ == 1); type("q"); CHECK(!g.find(1)->inputs()[0].local.empty());
            click(ox + 1000, 900);
            click(sx(pos(2).x + 8 + 23 + 11), sy(pos(2).y + 77 + 9)); CHECK(editor.hex_.node == 2);   // ô hex
            type("ab"); CHECK(!g.find(2)->inputs()[0].local.empty()); g.find(2)->setLocal(0, {});
            click(ox + 1000, 900);
            // đóng/mở panel trái: node đứng yên
            const float at = sx(500); click(ox + 8, 30); CHECK(near((500 + editor.pan_.x) * z, at)); click(8, 30); CHECK(near(sx(500), at));
        }
        // giới hạn
        for (int i = 0; i < 40; ++i) wheel(ox + 700, 500, 3); CHECK(editor.zoom_ == maxZoom);
        for (int i = 0; i < 40; ++i) wheel(ox + 700, 500, -3); CHECK(editor.zoom_ == minZoom); frame(5);
        // thanh zoom
        editor.selection_.clear(); frame(3);
        const float by = 1052 - 14 - 120 - 8 - 13, br = 1920 - 14;
        click(br - 56, by); CHECK(editor.zoom_ == 1.0f && !editor.marquee_);
        const float cx = (1690 / 2.0f) - editor.pan_.x; 
        click(br - 10, by); CHECK(near(editor.zoom_, 1.2f) && editor.zoom_ > 1.1f && near((cx + editor.pan_.x) * editor.zoom_, 845));
        click(br - 100, by); CHECK(std::abs(editor.zoom_ - 1.0f) < 0.001f);
        wheel(100, 500, 3); CHECK(std::abs(editor.zoom_ - 1.0f) < 0.001f);   // lăn trên panel không zoom
        wheel(1800, 1000, 3); CHECK(std::abs(editor.zoom_ - 1.0f) < 0.001f);  // lăn trên minimap không zoom
        // minimap đưa tâm nhìn đúng chỗ khi đang zoom
        editor.setZoom(2.0f, ImVec2(0, 0)); frame(3);
        frame(30); move(1800, 1000); down(); const ImVec2 p1 = editor.pan_; frame(10); CHECK(p1.x == editor.pan_.x && p1.y == editor.pan_.y); up();
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
