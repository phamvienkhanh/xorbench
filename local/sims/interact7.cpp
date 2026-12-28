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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact7/settings.json");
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


        editor.addNode(4, ImVec2(20, 60)); editor.addNode(7, ImVec2(320, 60)); editor.addNode(8, ImVec2(700, 60)); editor.addNode(3, ImVec2(20, 400)); frame(5);  // 1 Random 2 Enc 3 Dec 4 Text
        g.find(1)->runAction(); g.find(4)->setLocal(0, toBytes("hello")); g.find(2)->setLocal(2, Bytes(12, 1)); g.find(3)->setLocal(2, Bytes(12, 1)); editor.selection_.clear(); frame(3);
        auto in = [&](int n, int row) { return ImVec2(ox + editor.pan_.x + pos(n).x, editor.pan_.y + pos(n).y + 49 + 22 * row); };
        auto outp = [&](int n, int row) { ImVec2 p = in(n, row); p.x += 200; return p; };
        auto wire = [&](ImVec2 a, ImVec2 b) { drag(a.x, a.y, b.x, b.y); click(ox + 1000, 900); };
        wire(outp(4, 0), in(2, 0)); wire(outp(1, 0), in(2, 1)); wire(outp(1, 0), in(3, 1)); wire(outp(2, 0), in(3, 0)); wire(outp(2, 1), in(3, 4));
        CHECK(g.links().size() == 5 && toString(g.find(3)->outputValue(0)) == "hello");
        ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        for (int id : {2, 3}) for (int mode : {0, 3, 9}) {   // GCM, CBC, ECB
            g.find(id)->setChoice(0, mode); editor.selection_ = {id}; frame(5);
            std::printf("aes %d mode %d bottom %.0f / %.0f scroll %.0f\n", id, mode, pw->DC.CursorMaxPos.y, pw->Pos.y + pw->Size.y, pw->ScrollMax.y);
            CHECK(pw->ScrollMax.y <= 1 && pw->Pos.y + pw->Size.y - pw->DC.CursorMaxPos.y < 30); }
        CHECK(!g.linkTo(3, 4));
        // ECB: chỉ còn hai port, thả dây vào chỗ port cũ không nối được
        editor.selection_.clear(); frame(3); const size_t before = g.links().size();
        wire(outp(4, 0), in(2, 3)); CHECK(g.links().size() == before);
        g.find(2)->setChoice(0, 3); g.find(3)->setChoice(0, 3); g.find(2)->setLocal(2, Bytes(16, 1)); g.find(3)->setLocal(2, Bytes(16, 1)); frame(3);
        CHECK(toString(g.find(3)->outputValue(0)) == "hello");
        // xuất ngay sau khi đổi mode: file vẫn nạp lại được
        g.find(2)->setChoice(0, 0); g.find(2)->setLocal(2, Bytes(12, 1)); frame(2); wire(outp(2, 1), in(1, 0)); editor.graph_.connect(2, 1, 4, 0);
        g.find(2)->setChoice(0, 9); editor.saveTo("cfg/aes.json"); editor.selection_ = {1,2,3,4}; editor.removeSelected();
        editor.openFrom("cfg/aes.json"); if (editor.pending_) editor.finishPending(); CHECK(!editor.noticeFailed_ && g.nodes().size() == 4); frame(3);
        // cửa sổ thấp: panel cuộn được
        ImGui::GetIO().DisplaySize = ImVec2(1280, 600);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
