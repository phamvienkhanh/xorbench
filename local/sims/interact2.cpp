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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact2/settings.json");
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

        CHECK(!editor.propertiesShown_);                       // mặc định đóng
        editor.addNode(3, ImVec2(100, 100));  // 1 Text
        editor.addNode(2, ImVec2(500, 100));  // 2 Hex
        editor.addNode(29, ImVec2(500, 400));  // 3 XOR
        editor.selection_.clear(); frame(3);
        CHECK(!editor.propertiesShown_);
        frame(30); move(ox + 150, 110); down();
        CHECK(!editor.propertiesShown_);                       // chờ thả chuột
        up(); CHECK(editor.propertiesShown_);
        click(1590 - 10, 30); CHECK(!editor.propertiesShown_ && editor.propertiesCollapsed_);  // nút đóng
        CHECK(editor.selection_.size() == 1);
        click(ox + 550, 110); CHECK(!editor.propertiesShown_);  // vẫn đóng khi chọn node khác
        click(1920 - 10, 30); CHECK(editor.propertiesShown_);  // nút mở
        click(ox + 900, 700); CHECK(!editor.propertiesShown_ && editor.selection_.empty());

        // hút: port vào của Hex ở (500, 149)
        const float ty = 149, hx = ox + 500;
        drag(ox + 300, ty, hx - 25, ty); CHECK(g.linkTo(2, 0) == nullptr && popup()); key(ImGuiKey_Escape); frame(3); CHECK(!popup());   // ngoài khoảng hút: mở menu thêm node
        drag(ox + 300, ty, hx - 14, ty + 6); CHECK(g.linkTo(2, 0) != nullptr);  // trong khoảng hút
        frame(30); move(ox + 700, ty); down(); move(ox + 100 - 5, ty);        // Hex -> Text: vòng lặp
        CHECK(editor.wireDrag_ && !editor.acceptsWire(1, 0) && !editor.wireTarget(ImVec2(ox, 0)));
        move(hx, 449); CHECK(editor.wireTarget(ImVec2(ox, 0)) && editor.wireTarget(ImVec2(ox, 0))->node == 3);
        up(); CHECK(g.linkTo(3, 0) != nullptr);

        // menu chuột phải
        rclick(ox + 900, 700); CHECK(popup()); click(ox + 900, 300); CHECK(!popup());
        rclick(ox + 550, 110); CHECK(popup() && editor.selection_ == std::set<NodeId>{2});
        g.find(2); item(1); CHECK(g.links().empty()); CHECK(!popup());
        g.find(1)->setLocal(0, toBytes("hi")); g.find(3)->setToggle(0, true);
        editor.selection_ = {1, 3}; frame(3);
        rclick(ox + 150, 110); CHECK(editor.selection_.size() == 2);
        item(0); CHECK(g.nodes().size() == 5);
        const int tx = g.find(4)->title() == "Text" ? 4 : 5, xr = 9 - tx;
        CHECK(g.find(tx)->title() == "Text" && g.find(xr)->title() == "XOR");
        CHECK(toString(g.find(tx)->inputs()[0].local) == "hi" && g.find(xr)->toggles()[0].on);
        CHECK((editor.selection_ == std::set<NodeId>{4, 5}) && pos(tx).x == 124 && pos(tx).y == 124 && pos(xr).x == 524 && pos(xr).y == 424);
        rclick(ox + 174, 134); item(2); CHECK(g.nodes().size() == 3 && editor.selection_.empty());

        // đang gõ đường dẫn trong panel rồi click phải node khác: không mất chữ đã gõ
        editor.addNode(0, ImVec2(100, 600)); frame(3);
        const int rd = editor.placed_.back().id;
        bool typing = false;
        for (float y = 60; y < 340 && !typing; y += 4) { move(1650, y); if (ImGui::GetMouseCursor() != ImGuiMouseCursor_TextInput) continue; click(1650, y); typing = ImGui::GetIO().WantTextInput; }
        CHECK(typing); type("/no/file");
        rclick(ox + 550, 110);
        CHECK(popup() && editor.selection_ == std::set<NodeId>{2});
        CHECK(toString(g.find(rd)->inputs()[0].local) == "/no/file");
        click(ox + 900, 300); CHECK(!popup());

        // space + kéo
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Space, true); frame(2);
        const auto sel = editor.selection_;
        drag(ox + 550, 110, ox + 450, 60);   // bắt đầu ngay trên node: vẫn là pan
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Space, false); frame(2);
        CHECK(editor.pan_.x == -100 && editor.pan_.y == -50 && pos(2).x == 500 && editor.selection_ == sel);
        CHECK(!editor.panning_ && !editor.marquee_);
        click(ox + 450, 60); CHECK(editor.selection_ == std::set<NodeId>{2});  // click đúng sau khi pan
        drag(ox + 450, 60, ox + 480, 90); CHECK(pos(2).x == 530 && pos(2).y == 130);

        // minimap: click giữa -> không chọn/khoanh; pan ổn định khi giữ chuột
        click(ox + 900, 700); 
        frame(30); move(1920 - 14 - 170, 1052 - 14 - 60); down();
        const ImVec2 p1 = editor.pan_; frame(20);
        CHECK(p1.x == editor.pan_.x && p1.y == editor.pan_.y && p1.x > -100);
        CHECK(!editor.marquee_ && editor.minimapDrag_);
        up(); CHECK(!editor.minimapDrag_);

        // node sát mép phải: panel hiện ra thì canvas dời để node không bị che
        editor.pan_ = ImVec2(0, 0); editor.selection_.clear(); frame(3);
        editor.addNode(3, ImVec2(1450, 300)); frame(3);
        const int far = editor.placed_.back().id;
        CHECK(ox + pos(far).x + editor.pan_.x + 200 < 1590);
        // nhập text tại chỗ vẫn giữ focus khi panel bật ra
        click(ox + 900, 700); editor.pan_ = ImVec2(0, 0); frame(3);
        click(ox + 160, 175); CHECK(editor.propertiesShown_ && editor.textEdit_ == 1);
        type("Z"); CHECK(toString(g.find(1)->inputs()[0].local).find('Z') != std::string::npos);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
