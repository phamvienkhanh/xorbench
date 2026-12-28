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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact6/settings.json");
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


        // đóng nhóm Data: mục đầu tiên bên dưới là Cipher Design
        click(60, 88); CHECK(editor.collapsedGroups_.size() == 1);
        drag(60, 88 + 33 + 40, ox + 300, 500); CHECK(g.nodes().size() == 1 && g.find(1)->title() == "State");
        // đang tìm thì nhóm đã đóng vẫn hiện
        click(60, 47); type("read"); drag(60, 130, ox + 700, 500); CHECK(g.nodes().size() == 2 && g.find(2)->title() == "Read File");
        editor.search_.clear(); click(ox + 1000, 900); click(60, 88); CHECK(editor.collapsedGroups_.empty());

        editor.addNode(4, ImVec2(60, 60)); editor.addNode(5, ImVec2(400, 60)); editor.addNode(6, ImVec2(400, 500)); frame(5);  // 3 Random, 4 Hash, 5 HMAC
        ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        for (int id : {3, 4, 5}) { editor.selection_ = {id}; frame(4);
            std::printf("node %d panel bottom %.0f / %.0f\n", id, pw->DC.CursorMaxPos.y, pw->Pos.y + pw->Size.y);
            CHECK(pw->ScrollMax.y <= 1 && pw->Pos.y + pw->Size.y - pw->DC.CursorMaxPos.y < 30); }
        // Random: nút trên node; giá trị không đổi khi tính lại
        CHECK(g.find(3)->outputValue(0).empty());
        const float by = 60 + 30 + 8 + 22 + 13 + 4 + 25 + 8 + 12;
        click(ox + 60 + 100, by); const Bytes r1 = g.find(3)->outputValue(0); CHECK(r1.size() == 16);
        drag(ox + 260, 109, ox + 400, 109); CHECK(g.linkTo(4, 0) != nullptr && g.find(3)->outputValue(0) == r1);
        // dropdown thuật toán trong panel
        editor.selection_ = {4}; frame(4); const Bytes h1 = g.find(4)->outputValue(0); CHECK(h1.size() == 32);
        for (float y = 140; y < 200 && !popup(); y += 6) click(1700, y);
        CHECK(popup());
        if (popup()) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 40, w->Pos.y + 14 + 2 * ImGui::GetTextLineHeightWithSpacing() + 4); }
        CHECK(!popup() && g.find(4)->choices()[0].selected == 2 && g.find(4)->outputValue(0).size() == 48);
        // nhân bản giữ lựa chọn và giá trị đã tạo
        editor.selection_ = {3, 4}; editor.duplicateSelected(); frame(3);
        int same = 0; for (auto& [id, n] : g.nodes()) if (id > 5) same += (n->title() == "Random Bytes" && n->outputValue(0) == r1) || (n->title() == "Hash" && n->choices()[0].selected == 2);
        CHECK(same == 2);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
