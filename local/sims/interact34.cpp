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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact34/settings.json");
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

        (void)rclick; (void)popup; (void)item; (void)ctrl;
        const auto vertices = [] { return ImGui::GetDrawData()->TotalVtxCount; };
        editor.settings_.flow = FlowMode::OnChange;
        frame(5); CHECK(editor.waitTime() == 1);
        const NodeId a = make("Text", 0, 0), b = make("Hash", 300, 0);
        editor.selection_.clear(); frame(3);
        const int both = vertices();
        CHECK(g.connect(a, 0, b, 0)); g.find(a)->setLocal(0, toBytes("x"));
        frame(2); CHECK(editor.waitTime() == 0);   // chấm sáng đang chạy
        frame(120); CHECK(editor.waitTime() == 1);
        editor.settings_.flow = FlowMode::Always; frame(2); CHECK(editor.waitTime() == 0);
        const ImVec2 pan = editor.pan_;
        editor.pan_ = ImVec2(-5000, 0); frame(2);
        CHECK(editor.waitTime() == 1 && vertices() < both);  // cả hai node ở ngoài: không vẽ, không cần chạy hiệu ứng
        editor.pan_ = ImVec2(-150, pan.y); frame(2); CHECK(editor.waitTime() == 0);  // dây còn thấy một phần
        editor.pan_ = pan; editor.settings_.flow = FlowMode::Off; frame(2); CHECK(editor.waitTime() == 1);

        // Đang gõ chữ thì vẫn vẽ để con trỏ nhấp nháy, node đang gõ trôi ra ngoài màn hình thì không mất chữ.
        const ImVec2 p = at(a); click(p.x + 100, p.y + 105); CHECK(editor.textEdit_ == a);
        type("yz"); CHECK(editor.waitTime() == 0.1);
        editor.pan_ = ImVec2(-5000, 0); frame(3); CHECK(editor.textEdit_ == a); type("w");
        editor.pan_ = pan; frame(3); CHECK(toString(g.find(a)->inputs()[0].local) == "yzwx");
        key(ImGuiKey_Escape); click(p.x + 500, p.y + 400); frame(3); CHECK(editor.textEdit_ == 0 && editor.waitTime() == 1);

        // Đang tính ở nền.
        g.find(a)->setLocal(0, Bytes(60'000'000, 'a')); editor.settings_.flow = FlowMode::Off;
        frame(1); CHECK(g.find(b)->busy() ? editor.waitTime() == 0.03 : true);
        while (g.find(b)->busy() || g.find(a)->busy()) frame(1);
        frame(2); CHECK(editor.waitTime() == 1 && g.find(b)->outputValue(0).size() == 32);
        editor.notify("hello", false); frame(1); CHECK(editor.waitTime() == 0.1);
        g.find(a)->setLocal(0, {});
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
