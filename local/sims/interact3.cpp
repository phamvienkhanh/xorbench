#include <cstring>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact3/settings.json");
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


        auto win = [&](const char* part) -> ImGuiWindow* { for (auto* w : ImGui::GetCurrentContext()->Windows) if (w->Active && strstr(w->Name, part)) return w; return nullptr; };
        const std::string dir = "cfg/";
        // menu thêm node trên nền
        rclick(ox + 300, 200); CHECK(popup());
        { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window;
          click(w->Pos.x + 30, w->Pos.y + 12 + ImGui::GetFrameHeightWithSpacing() + 2 * ImGui::GetTextLineHeightWithSpacing());  // nhóm Bits & Math
          CHECK(ImGui::GetCurrentContext()->OpenPopupStack.Size == 2);
          w = ImGui::GetCurrentContext()->OpenPopupStack[1].Window; click(w->Pos.x + 60, w->Pos.y + 14 + 2 * ImGui::GetTextLineHeightWithSpacing()); }
        std::printf("added %s\n", g.nodes().empty() ? "nothing" : g.find(1)->title().c_str()); CHECK(g.nodes().size() == 1 && g.find(1)->title() == "XOR" && pos(1).x == 300 && pos(1).y == 200);
        // panel XOR: ba lưới vừa khít
        ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        g.find(1)->setLocal(0, {1,2,3}); g.find(1)->setLocal(1, {4,5,6}); frame(5);
        std::printf("xor panel bottom %.0f / %.0f\n", pw->DC.CursorMaxPos.y, pw->Pos.y + pw->Size.y);
        CHECK(pw->ScrollMax.y <= 1 && pw->Pos.y + pw->Size.y - pw->DC.CursorMaxPos.y < 30);
        int grids = 0; ImGuiWindow* last = nullptr;
        for (auto* w : ImGui::GetCurrentContext()->Windows) if (w->Active && strstr(w->Name, "/hex")) { ++grids; if (!last || w->Pos.y > last->Pos.y) last = w; }
        CHECK(grids == 3);
        // click vào lưới result không sửa được gì
        click(last->Pos.x + 70, last->Pos.y + 15); CHECK(editor.hex_.node == 0); type("ff"); CHECK((g.find(1)->outputValue(0) == Bytes{5,7,5}));

        // panel trái đóng/mở: node đứng yên trên màn hình
        const float sx = ox + pos(1).x + editor.pan_.x;
        click(ox + 8, 30); CHECK(editor.settings_.libraryCollapsed);
        CHECK(pos(1).x + editor.pan_.x == sx && !ImGui::FindWindowByName("Library")->Active);
        click(sx + 50, 210); CHECK(editor.selection_.size() == 1);
        click(8, 30); CHECK(!editor.settings_.libraryCollapsed && ox + pos(1).x + editor.pan_.x == sx);

        // hiệu ứng: chạy lại khi dữ liệu đổi hoặc nối dây mới, không chạy khi giá trị như cũ
        editor.addNode(2, ImVec2(600, 200)); editor.selection_.clear(); frame(3);  // Hex id 2
        drag(ox + 500, 249, ox + 600, 249); CHECK(g.linkTo(2, 0) != nullptr);
        const auto fk = std::pair<NodeId, int>(2, 0);
        const double s0 = editor.flows_.at(fk).start; frame(40);
        CHECK(editor.flows_.at(fk).start == s0);
        g.find(1)->setLocal(0, {1,2,3}); frame(5); CHECK(editor.flows_.at(fk).start == s0);
        g.find(1)->setLocal(0, {9,2,3}); frame(5); CHECK(editor.flows_.at(fk).start > s0);
        for (FlowMode m : {FlowMode::Off, FlowMode::OnChange, FlowMode::Always}) { editor.settings_.flow = m; frame(80); }
        g.find(1)->setLocal(0, {9}); frame(5); CHECK(g.find(2)->waiting()); g.find(1)->setLocal(0, {9,2,3}); frame(3);

        // settings ở giữa màn hình: đổi lựa chọn thì lưu ngay, click ra ngoài hoặc Esc thì đóng
        editor.settings_ = Settings{};
        click(ox + 900, 700); CHECK(!editor.propertiesShown_); click(20, 1080 - 14); CHECK(popup());
        ImGuiWindow* sw = ImGui::FindWindowByName("Settings"); CHECK(sw && std::abs(sw->Pos.x + sw->Size.x / 2 - 960) < 2 && sw->Size.x == 640 && sw->Size.y == 440);
        editor.settingsPage_ = 1; frame(3);
        if (sw) for (float y = sw->Pos.y + 60; y < sw->Pos.y + 430 && editor.settings_.flow != FlowMode::Always; y += 8) click(sw->Pos.x + 186, y);
        CHECK(popup() && editor.settings_.flow == FlowMode::Always && loadSettings(editor.settingsFile_).flow == FlowMode::Always);
        if (sw) { for (float y = sw->Pos.y + 40; y < sw->Pos.y + 200 && editor.settingsPage_ != 2; y += 10) click(sw->Pos.x + 60, y); CHECK(editor.settingsPage_ == 2); for (float y = sw->Pos.y + 60; y < sw->Pos.y + 200 && editor.settings_.showFps; y += 8) click(sw->Pos.x + 600, y); CHECK(!editor.settings_.showFps && !loadSettings(editor.settingsFile_).showFps); }
        click(ox + 100, 900); CHECK(!popup()); CHECK(g.nodes().size() == 2);
        click(20, 1080 - 14); CHECK(popup()); key(ImGuiKey_Escape); CHECK(!popup());
        CHECK(!editor.openFile_ && !editor.saveFile_);

        // export rồi import
        editor.pan_ = ImVec2(7, 9);
        editor.saveTo(dir + "p.json"); frame(3); CHECK(!editor.noticeFailed_ && g.nodes().size() == 2 && g.links().size() == 1);
        CHECK(g.find(2)->outputValue(0).size() == 3);
        editor.saveTo("/no/such/dir/p.json"); CHECK(editor.noticeFailed_); frame(3);
        editor.openFrom(dir + "missing.json"); CHECK(editor.noticeFailed_ && !editor.pending_ && !editor.pendingProject_);
        { FILE* f = fopen((dir + "bad.json").c_str(), "w"); fputs("{\"format\": \"xorbench\"}", f); fclose(f); }
        editor.openFrom(dir + "bad.json"); CHECK(editor.noticeFailed_ && !editor.pending_ && !editor.pendingProject_ && g.nodes().size() == 2);
        g.find(1)->setLocal(0, {0,0,0}); editor.selection_ = {1, 2}; frame(3); CHECK(editor.modified_);
        // Save / Don't save / Cancel
        const auto answer = [&](int i) { ImGuiWindow* w = ImGui::FindWindowByName("Project"); CHECK(w && w->Active); if (w) click(w->Pos.x + 60 + 148 * i, w->Pos.y + w->Size.y - 26); frame(3); };
        editor.openFrom(dir + "p.json"); frame(3); CHECK(editor.pending_ && popup());
        key(ImGuiKey_Delete); CHECK(g.nodes().size() == 2);  // hộp thoại đang mở: Delete không xóa node
        answer(2); CHECK(!editor.pending_ && !popup() && g.find(1)->inputs()[0].local[0] == 0);
        editor.openFrom(dir + "p.json"); frame(3); answer(1);
        CHECK(!editor.pending_ && !popup() && editor.selection_.empty() && !editor.noticeFailed_ && !editor.modified_);
        CHECK(g.nodes().size() == 2 && g.links().size() == 1 && editor.placed_.size() == 2 && editor.pan_.x == 7);
        for (auto& [i, n] : g.nodes()) if (n->title() == "XOR") CHECK((n->inputs()[0].local == Bytes{9,2,3} && n->inputs()[1].local == Bytes{4,5,6}));
        editor.openFrom(dir + "p.json"); CHECK(!editor.pending_ && g.nodes().size() == 2); frame(5);  // không có gì chưa lưu: không hỏi
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
