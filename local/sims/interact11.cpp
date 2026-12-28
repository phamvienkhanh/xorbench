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
#define private public
#include "project/history.h"
#undef private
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact11/settings.json");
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


        auto ctrl = [&](ImGuiKey k, bool shift = false) { auto& io = ImGui::GetIO(); io.AddKeyEvent(ImGuiMod_Ctrl, true); if (shift) io.AddKeyEvent(ImGuiMod_Shift, true); io.AddKeyEvent(k, true); frame(2); io.AddKeyEvent(k, false); io.AddKeyEvent(ImGuiMod_Shift, false); io.AddKeyEvent(ImGuiMod_Ctrl, false); frame(2); };
        auto undo = [&] { ctrl(ImGuiKey_Z); }; auto redo = [&] { ctrl(ImGuiKey_Z, true); };
        auto steps = [&] { return editor.history_.current_; };
        editor.addNode(3, ImVec2(100, 100)); frame(3); editor.addNode(2, ImVec2(500, 100)); frame(3); editor.addNode(29, ImVec2(500, 400)); editor.selection_.clear(); frame(3);  // 1 Text 2 Hex 3 XOR
        CHECK(steps() == 3);
        // chọn, khoanh vùng, pan, zoom: không phải bước
        click(ox + 550, 110); click(ox + 150, 110); drag(ox + 20, 20, ox + 700, 300); click(ox + 1000, 900); editor.setZoom(1.3f, ImVec2(0, 0)); frame(3);
        click(ox + 560 * 1.3f, 110 * 1.3f); click(ox + 1000, 900); editor.setZoom(1.0f, ImVec2(0, 0)); editor.pan_ = ImVec2(0, 0); frame(3); CHECK(steps() == 3);
        // một lần kéo cả nhóm = một bước
        editor.selection_ = {1, 2}; frame(2); drag(ox + 550, 110, ox + 600, 160); CHECK(steps() == 4 && pos(1).x == 150 && pos(2).x == 550);
        undo(); CHECK(std::abs(pos(1).x - 100) < 0.1f && std::abs(pos(2).x - 500) < 0.1f && editor.selection_.size() == 2); redo(); CHECK(pos(1).x == 150); undo();
        click(ox + 1000, 900);
        // nối, rồi chuyển dây sang port khác = mỗi thao tác một bước
        drag(ox + 300, 149, ox + 500, 149); CHECK(steps() == 4 && g.linkTo(2, 0));
        drag(ox + 500, 149, ox + 500, 449); CHECK(steps() == 5 && !g.linkTo(2, 0) && g.linkTo(3, 0));
        undo(); CHECK(g.linkTo(2, 0) && !g.linkTo(3, 0)); undo(); CHECK(g.links().empty()); click(ox + 1000, 900);
        // nhập text: cả lần nhập là một bước; Ctrl+Z trong ô chỉ của ô đó
        click(ox + 160, 177); type("abc"); CHECK(steps() == 3 && toString(g.find(1)->inputs()[0].local) == "abc");
        undo(); CHECK(steps() == 3 && g.nodes().size() == 3 && editor.textEdit_ == 1);
        type("xyz"); const Bytes typed = g.find(1)->inputs()[0].local; CHECK(!typed.empty());
        // click thẳng sang kéo node khác: chữ vừa nhập và lần kéo là hai bước
        drag(ox + 560, 410, ox + 660, 460); CHECK(steps() == 5);
        undo(); CHECK(g.find(1)->inputs()[0].local == typed && std::abs(pos(3).x - 500) < 0.1f); undo(); CHECK(g.find(1)->inputs()[0].local.empty() && g.nodes().size() == 3);
        click(ox + 1000, 900);
        // hex: mỗi byte một bước
        click(ox + 500 + 8 + 11, 100 + 77 + 9); type("0a0b0c"); CHECK(steps() == 6);
        undo(); CHECK((g.find(2)->inputs()[0].local == Bytes{0x0a, 0x0b})); ctrl(ImGuiKey_Y); CHECK((g.find(2)->inputs()[0].local == Bytes{0x0a, 0x0b, 0x0c}));
        // xóa nhóm rồi lấy lại, cả dây
        click(ox + 1000, 900); drag(ox + 700, 149, ox + 500, 449); editor.selection_ = {2, 3}; frame(3); key(ImGuiKey_Delete); CHECK(g.nodes().size() == 1);
        undo(); CHECK(g.nodes().size() == 3 && g.linkTo(3, 0) && editor.placed_.size() == 3); redo(); CHECK(g.nodes().size() == 1 && editor.selection_.empty()); undo();
        // menu trên nền: Undo ở gần cuối
        rclick(ox + 300, 700); CHECK(popup()); { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; const auto at = steps(); click(w->Pos.x + 30, w->Pos.y + w->Size.y - 14 - 2 * ImGui::GetTextLineHeightWithSpacing()); CHECK(!popup() && steps() == at - 1); }
        redo();
        // mở project khác: lịch sử bắt đầu lại, không undo ngược về project cũ
        editor.saveTo("cfg/undo.json"); editor.addNode(0, ImVec2(100, 600)); frame(3); editor.openFrom("cfg/undo.json"); CHECK(editor.pending_); editor.finishPending(); frame(3);
        CHECK(g.nodes().size() == 3 && !editor.history_.canUndo()); undo(); CHECK(g.nodes().size() == 3 && !editor.modified_);
        // khóa tạo nền
        editor.addNode(9, ImVec2(800, 100)); const int kg = editor.placed_.back().id; frame(3); editor.runAction(kg); while (g.find(kg)->busy()) frame(1); frame(3); CHECK(!g.find(kg)->outputValue(0).empty());
        undo(); CHECK(g.find(kg) && g.find(kg)->outputValue(0).empty()); redo(); CHECK(!g.find(kg)->outputValue(0).empty());
        for (int i = 0; i < 60; ++i) undo(); CHECK(g.nodes().size() == 3 && editor.placed_.size() == 3 && !editor.history_.canUndo()); for (int i = 0; i < 60; ++i) redo(); CHECK(g.nodes().size() == 4);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
