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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact10/settings.json");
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


        // 1 Compare 2 Branch 3 Write File 4 Hex 5 Select 6 Check 7 NOT
        editor.addNode(23, ImVec2(20, 60)); editor.addNode(24, ImVec2(300, 60)); editor.addNode(1, ImVec2(580, 60)); editor.addNode(2, ImVec2(580, 400));
        editor.addNode(25, ImVec2(20, 600)); editor.addNode(26, ImVec2(300, 600)); editor.addNode(30, ImVec2(20, 400)); editor.selection_.clear(); frame(3);
        auto wire = [&](float ax, float ay, float bx, float by) { drag(ox + ax, ay, ox + bx, by); click(ox + 1200, 900); };
        wire(220, 109, 300, 109); CHECK(g.linkTo(2, 0) != nullptr);          // Compare -> condition
        wire(500, 109, 580, 109); CHECK(g.linkTo(3, 0) && g.linkTo(3, 0)->fromPort == 0);  // true -> Write File
        wire(500, 131, 580, 449); CHECK(g.linkTo(4, 0) && g.linkTo(4, 0)->fromPort == 1);  // false -> Hex
        wire(780, 449, 20, 449); CHECK(g.linkTo(7, 0) && g.find(7)->outputs()[0].type == ValueType::Bytes); g.disconnect(7, 0);  // cổng nhận mọi kiểu
        g.find(2)->setLocal(1, {1,2,3}); frame(3); CHECK(g.find(3)->waiting() && g.find(4)->waiting());
        const std::string file = "cfg/branch.bin"; g.find(3)->setLocal(1, toBytes(file)); { FILE* f = fopen(file.c_str(), "w"); fputs("keep", f); fclose(f); }
        auto content = [&] { char b[16] = {}; FILE* f = fopen(file.c_str(), "r"); const size_t n = fread(b, 1, 15, f); fclose(f); return std::string(b, n); };
        g.find(1)->setLocal(0, {1}); frame(3); CHECK(g.find(3)->inactive() && g.find(4)->outputValue(0).size() == 3);
        // nút Write trên node và trong panel ở nhánh tắt: không ghi
        click(ox + 680, 186); CHECK((editor.selection_ == std::set<NodeId>{3}));  // nút Write; nút chọn file ở phía trên, không bấm vào
        CHECK(content() == "keep" && !editor.saveFile_);
        for (FlowMode m : {FlowMode::Off, FlowMode::OnChange, FlowMode::Always}) { editor.settings_.flow = m; frame(20); }
        ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        auto fits = [&] { frame(4); return pw->ScrollMax.y <= 1 && pw->Pos.y + pw->Size.y - pw->DC.CursorMaxPos.y < 30; };
        for (int c : {1, 2}) { g.find(1)->setLocal(1, {(unsigned char)c}); for (int id = 1; id <= 7; ++id) { editor.selection_ = {id}; if (id == 3 || id == 7) { frame(4); CHECK(pw->ScrollMax.y <= 1); } else CHECK(fits()); } }
        for (int k = 0; k < 6; ++k) for (int t : {0, 1}) { editor.selection_ = {6}; g.find(6)->setChoice(0, k); g.find(6)->setChoice(1, t); g.find(6)->setLocal(0, {65}); g.find(6)->setLocal(1, {65}); g.find(6)->setLocal(2, toBytes("1")); CHECK(fits() && g.find(6)->error().empty()); }
        CHECK(g.connect(6, 0, 7, 0)); CHECK(g.find(7)->outputs()[0].type == ValueType::Bool); editor.selection_ = {7}; frame(4); CHECK(pw->ScrollMax.y <= 1 && g.find(7)->outputValue(0) == boolBytes(false));
        // nhánh true bật lại: ghi được bằng nút
        g.find(1)->setLocal(1, {1}); frame(3); CHECK(!g.find(3)->inactive() && g.find(4)->inactive()); editor.selection_.clear(); frame(3); CHECK(content() == "keep"); click(ox + 680, 186); CHECK(content() == std::string("\x01\x02\x03"));
        for (float z : {0.25f, 3.0f, 1.0f}) { editor.setZoom(z, ImVec2(0, 0)); frame(3); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
