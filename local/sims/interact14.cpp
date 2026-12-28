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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact14/settings.json");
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


        editor.addNode(31, ImVec2(100, 100)); editor.addNode(32, ImVec2(500, 100)); editor.addNode(2, ImVec2(100, 600)); frame(3);  // 1 Concat 2 Slice 3 Hex
        ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        auto bottom = [&] { return pw->Pos.y + pw->Size.y - pw->DC.CursorMaxPos.y; };
        for (int t : {0, 1}) for (int k = 0; k < 7; ++k) { g.find(1)->setChoice(1, t); g.find(1)->setChoice(0, k); editor.selection_ = {1}; frame(4); if (k < 3) std::printf("concat text=%d inputs=%d scroll %.0f\n", t, k + 2, pw->ScrollMax.y); if (k < 2) CHECK(pw->ScrollMax.y <= 1 && bottom() < 30);
            move(1750, 500); for (int i = 0; i < 40; ++i) { ImGui::GetIO().AddMouseWheelEvent(0, -3); frame(1); } CHECK(pw->Scroll.y >= pw->ScrollMax.y - 1); }
        g.find(1)->setChoice(0, 0); g.find(1)->setChoice(1, 0); g.find(1)->setLocal(0, {1,2,3}); g.find(1)->setLocal(1, {4,5,6}); editor.selection_.clear(); frame(3);
        drag(ox + 300, 149, ox + 500, 149); CHECK(g.linkTo(2, 0) != nullptr);
        for (int t : {0, 1}) { g.find(2)->setChoice(1, t); editor.selection_ = {2}; frame(4); CHECK(pw->ScrollMax.y <= 1 && bottom() < 30); }
        g.find(2)->setChoice(1, 0); frame(3);
        // gõ start vào ô một dòng trong panel: tìm ô bằng cách click từ dưới giữa panel trở xuống
        bool found = false; for (float y = 300; y < 900 && !found; y += 8) { move(1700, y); if (ImGui::GetMouseCursor() != ImGuiMouseCursor_TextInput) continue; click(1700, y); if (ImGui::GetIO().WantTextInput) { type("4"); found = g.find(2)->numbers()[0].value == 4; if (!found) key(ImGuiKey_Escape); } }
        CHECK(found && (g.find(2)->outputValue(0) == Bytes{5,6}));
        type("9"); frame(2); CHECK(!g.find(2)->error().empty()); frame(3);
        // chỉ nhận chữ số và dấu trừ; đang gõ dở thì giữ số cũ; xóa hết là để trống
        key(ImGuiKey_Backspace); key(ImGuiKey_Backspace); frame(2); CHECK(!g.find(2)->numbers()[0].value);
        type("ab.-"); CHECK(!g.find(2)->numbers()[0].value); type("2"); frame(2); CHECK(g.find(2)->numbers()[0].value == -2 && (g.find(2)->outputValue(0) == Bytes{5,6}));
        for (int k = 0; k < 40; ++k) type("9"); frame(2); CHECK(g.find(2)->numbers()[0].value && *g.find(2)->numbers()[0].value == -29999999999999999LL);
        click(ox + 1000, 900); CHECK(!ImGui::GetIO().WantTextInput); g.find(2)->setNumber(0, 0); frame(2);
        // nhiều output: panel cuộn tới cuối được, sửa số của output 2, kéo dây từ output 3
        for (int k = 7; k >= 0; --k) { g.find(2)->setChoice(0, k); editor.selection_ = {2}; frame(4); move(1750, 500); for (int i = 0; i < 60; ++i) { ImGui::GetIO().AddMouseWheelEvent(0, -3); frame(1); } CHECK(pw->Scroll.y >= pw->ScrollMax.y - 1); for (int i = 0; i < 60; ++i) { ImGui::GetIO().AddMouseWheelEvent(0, 3); frame(1); } }
        g.find(2)->setChoice(0, 2); frame(4); found = false;
        for (float y = 300; y < 1040 && !found; y += 8) { move(1860, y); if (ImGui::GetMouseCursor() != ImGuiMouseCursor_TextInput) continue; click(1860, y); if (ImGui::GetIO().WantTextInput) { type("1"); found = g.find(2)->numbers()[3].value == 1; if (!found) { key(ImGuiKey_Backspace); key(ImGuiKey_Escape); } } }
        CHECK(found && g.find(2)->outputValue(1).size() == 1 && g.find(2)->outputValue(2).size() == 6);
        click(ox + 1000, 900); drag(ox + 700, 149 + 44, ox + 100, 649); CHECK(g.linkTo(3, 0) && g.linkTo(3, 0)->from == 2 && g.linkTo(3, 0)->fromPort == 2);
        // start và length thẳng hàng: con trỏ chữ hiện ở cùng các dòng tại cột trái và cột phải
        { editor.selection_ = {2}; frame(4); std::vector<int> l, r; for (int y = 100; y < 1040; ++y) for (int c : {0, 1}) { move(c ? 1860 : 1700, (float)y); if (ImGui::GetMouseCursor() == ImGuiMouseCursor_TextInput) (c ? r : l).push_back(y); } CHECK(l == r && l.size() > 60); }
        // đổi tên input của Concat
        { editor.selection_ = {1}; frame(4); bool in = false; for (float y = 100; y < 600 && !in; y += 8) { move(1620, y); if (ImGui::GetMouseCursor() != ImGuiMouseCursor_TextInput) continue; click(1620, y); if (ImGui::GetIO().WantTextInput) { type("iv"); in = g.find(1)->inputs()[0].label == "iv"; if (!in) { key(ImGuiKey_Backspace); key(ImGuiKey_Backspace); key(ImGuiKey_Escape); } } }
          CHECK(in); for (int k = 0; k < 40; ++k) type("W"); frame(2); click(ox + 1000, 900); frame(3); CHECK(g.find(1)->inputs()[0].label.size() == 42 && g.find(1)->inputs()[0].name == "a"); }
        // đổi tên output trong panel: gõ, để trống, dây không ngắt, node phía sau không tính lại
        for (NodeId n : {NodeId(1), NodeId(2)}) {
            editor.selection_ = {n}; frame(4); found = false; const auto rev = g.find(3)->revision(); const auto links = g.links().size();
            for (float y = 200; y < 1040 && !found; y += 8) { move(1650, y); if (ImGui::GetMouseCursor() != ImGuiMouseCursor_TextInput) continue; click(1650, y); if (ImGui::GetIO().WantTextInput) { type("IV"); found = g.find(n)->outputs()[0].label == "IV"; if (!found) { key(ImGuiKey_Backspace); key(ImGuiKey_Backspace); key(ImGuiKey_Escape); } } }
            CHECK(found && g.find(3)->revision() == rev && g.links().size() == links);
            for (int k = 0; k < 60; ++k) type("W"); frame(3); CHECK(g.find(n)->outputs()[0].label.size() == 62);
            for (int k = 0; k < 62; ++k) key(ImGuiKey_Backspace); CHECK(g.find(n)->outputs()[0].shownName() == "result"); type("tag"); click(ox + 1000, 900); frame(3);
        }
        { const std::size_t n = g.nodes().size(); editor.selection_ = {2}; editor.duplicateSelected(); frame(3); CHECK(g.nodes().size() == n + 1); const NodeId c = *editor.selection_.begin(); CHECK(c != 2 && g.find(c)->outputs()[0].label == "tag" && g.find(c)->numbers()[3].value == 1 && g.find(c)->outputs()[2].visible); editor.selection_ = {c}; editor.removeSelected(); frame(3); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
