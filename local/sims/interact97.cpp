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
#include "editor/node_view.h"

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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact97/settings.json");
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

        // Bảng test của nhóm.
        const NodeId a = make("Hex", 0, 0), b = make("Hex", 0, 200), x = make("XOR", 300, 0), v = make("Hex", 700, 0);
        g.find(a)->setLocal(0, Bytes(16, 0x0F)); g.find(b)->setLocal(0, Bytes(16, 0xF0));
        CHECK(g.connect(a, 0, x, 0) && g.connect(b, 0, x, 1) && g.connect(x, 0, v, 0));
        editor.selection_ = {x}; frame(2); editor.groupSelected(); frame(3);
        NodeId group = 0; for (auto& p : editor.placed_) if (g.find(p.id)->groupRole() == GroupRole::Shell) group = p.id;
        CHECK(group != 0); editor.selection_ = {group}; frame(5);
        const auto settle = [&] { for (int i = 0; i < 2000 && (frame(1), editor.tester_.busy()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); frame(2); };
        const auto view = [&] { return editor.viewOf(editor.placedOf(group)); };
        CHECK(view().message.empty() && editor.testStatus(group).empty());
        ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        const auto rows = [&] { return loadTests(g.find(group)->stored()); };
        // Hai nút trong panel nằm cùng hàng.
        const auto press = [&](const char* name, float x) { for (float y = 60; y < pw->Size.y; y += 8) { move(pw->Pos.x + x, pw->Pos.y + y); if (ImGui::GetCurrentContext()->HoveredId == ImHashStr(name, 0, ImHashData(&group, sizeof group, pw->ID))) { click(pw->Pos.x + x, pw->Pos.y + y); return true; } } return false; };
        CHECK(press("Add current", 60)); settle();
        CHECK(rows().size() == 1 && editor.testStatus(group) == "1 of 1 test passes" && view().message == "1 of 1 test passes" && !view().failed);
        CHECK(press("Open tests...", pw->Size.x - 60)); frame(5);
        CHECK(editor.viewer_ && editor.viewer_->kind == Editor::ViewerKind::Tests);
        const auto cell = [&](int row, int slot, bool input) {  // ô nằm ở đâu
            ImGuiTable* t = nullptr; auto& tables = ImGui::GetCurrentContext()->Tables; for (int i = 0; i < tables.GetMapSize(); ++i) if (auto* k = tables.TryGetMapData(i)) t = k;
            ImGuiID id = ImHashData(&row, sizeof row, t->InnerWindow->IDStack[0]); (void)id;
            const int column = 2 + (input ? slot : 2 + slot);
            const float h = ImGui::GetFrameHeight() + ImGui::GetStyle().CellPadding.y * 2;
            const float top = t->InnerWindow->InnerClipRect.Min.y; (void)top;
            return ImVec2((t->Columns[column].MinX + t->Columns[column].MaxX) / 2, t->OuterRect.Min.y + ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2 + h * (float(row) + 0.5f)); };
        const auto edit = [&](ImVec2 at, const char* text) { click(at.x, at.y); ctrl(ImGuiKey_A); if (*text) type(text); else key(ImGuiKey_Delete); key(ImGuiKey_Enter); settle(); };
        const std::vector<TestPort> outs = testPorts(g, editor.projectNodes(), group, false); CHECK(outs.size() == 1);
        // Sửa output mong đợi: hàng sai, đúng byte.
        edit(cell(0, 0, false), "ffffffffff00ffffffffffffffffffff"); CHECK(rows()[0].outputs.begin()->second[5] == 0 && editor.testStatus(group) == "0 of 1 test passes" && view().failed);
        CHECK(editor.tester_.results(group)->outcomes[0].error.find("offset 5") != std::string::npos);
        // Hex sai: giữ chữ, không đổi giá trị; sửa lại thì nhận.
        edit(cell(0, 0, true), "0"); CHECK(editor.tests_.drafts.size() == 1 && rows()[0].inputs.begin()->second == Bytes(16, 0x0F));
        edit(cell(0, 0, true), "01 02"); CHECK(editor.tests_.drafts.empty() && rows()[0].inputs.begin()->second == (Bytes{1, 2}));
        edit(cell(0, 0, true), ""); CHECK(rows()[0].inputs.size() == 1 && editor.tester_.results(group)->outcomes[0].error.find("has no value") != std::string::npos);
        // Nhập CSV.
        std::filesystem::create_directories("cfg"); { std::ofstream f("cfg/t.csv"); const auto in = testPorts(g, editor.projectNodes(), group, true); f << "name," << in[0].name << "," << in[1].name << "," << outs[0].name << "\n"; for (int i = 0; i < 300; ++i) f << "row " << i << ",00ff,ff00,ffff\n"; }
        editor.importTests(group, "cfg/t.csv"); settle(); CHECK(rows().size() == 301 && editor.testStatus(group) == "300 of 301 tests pass" && !editor.tests_.failed); if (editor.tests_.failed) std::printf("%s\n", editor.tests_.message.c_str());
        { std::ofstream f("cfg/bad.csv"); f << "nope\n1\n"; } editor.importTests(group, "cfg/bad.csv"); settle(); CHECK(editor.tests_.failed && rows().size() == 301);
        // Đóng rồi undo hết.
        key(ImGuiKey_Escape); frame(5); CHECK(!editor.viewer_); editor.undo(); settle(); CHECK(rows().size() == 1);
        // Đổi bên trong nhóm thì tự chạy lại.
        for (int i = 0; i < 4; ++i) editor.undo(); settle(); editor.redo(); settle(); std::printf("%zu rows, %s\n", rows().size(), editor.testStatus(group).c_str());
        // Nhóm bị xóa khi đang mở cửa sổ.
        editor.openViewer({Editor::ViewerKind::Tests, group}); frame(3); editor.selection_ = {group}; editor.removeSelected(); settle(); CHECK(!editor.viewer_);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
