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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact12/settings.json");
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


        // 1 Hex 2 XOR 3 Hex 4 AES 5 AES decrypt: dây xuôi, ngược, ngang hàng, nhiều port
        editor.addNode(2, ImVec2(500, 100)); editor.addNode(29, ImVec2(100, 400)); editor.addNode(2, ImVec2(500, 500)); editor.addNode(7, ImVec2(800, 100)); editor.addNode(8, ImVec2(1050, 400)); editor.selection_.clear(); frame(3);
        CHECK(g.connect(1, 0, 2, 0) && g.connect(1, 0, 2, 1) && g.connect(2, 0, 3, 0) && g.connect(1, 0, 4, 0) && g.connect(3, 0, 4, 1) && g.connect(4, 0, 5, 0) && g.connect(4, 1, 5, 4));
        g.find(1)->setLocal(0, Bytes(16, 1)); g.find(4)->setLocal(2, Bytes(12, 1));
        for (WireStyle w : {WireStyle::Curved, WireStyle::Straight, WireStyle::Angled, WireStyle::Stepped}) for (FlowMode m : {FlowMode::OnChange, FlowMode::Always}) for (float z : {0.25f, 1.0f, 3.0f}) {
            editor.settings_.wire = w; editor.settings_.flow = m; editor.setZoom(z, ImVec2(0, 0)); g.find(1)->setLocal(0, Bytes(16, (unsigned char)(z * 4))); frame(20); }
        editor.setZoom(1.0f, ImVec2(0, 0)); editor.pan_ = ImVec2(0, 0); frame(2);
        // kéo dây ở dạng Stepped: từ output, từ input, đi ngược, thả ra ngoài
        const size_t n = g.links().size();
        drag(ox + 700, 549, ox + 50, 900); CHECK(popup()); key(ImGuiKey_Escape); frame(3); CHECK(!popup()); drag(ox + 500, 549, ox + 1300, 900); CHECK(g.links().size() == n - 1);
        drag(ox + 300, 449, ox + 500, 549); CHECK(g.linkTo(3, 0) && g.links().size() == n);
        // chọn từng dạng trong settings, lưu ngay
        editor.settings_ = Settings{}; saveSettings(editor.settingsFile_, editor.settings_); click(ox + 1300, 900); click(20, 1080 - 14); CHECK(popup());
        editor.settingsPage_ = 1; frame(3);
        std::set<int> seen; ImGuiWindow* w = ImGui::FindWindowByName("Settings"); CHECK(w != nullptr);
        if (w) for (float y : {110.0f, 210.0f}) for (float x : {250.0f, 500.0f}) { click(w->Pos.x + x, w->Pos.y + y); CHECK(popup()); seen.insert((int)editor.settings_.wire); CHECK(loadSettings(editor.settingsFile_).wire == editor.settings_.wire); }
        CHECK(seen.size() == 4 && !editor.openFile_ && !editor.saveFile_);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
