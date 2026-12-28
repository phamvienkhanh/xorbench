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
#include "core/state.h"
#include "editor/widgets.h"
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact92/settings.json");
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
        // Node State: gõ vào ô trên node và trong panel, chép, dán, tooltip, cửa sổ xem.
        const NodeId a = make("State", 40, 40); frame(5);
        const auto data = [&](NodeId id) { return stateData(g.find(id)->outputValue(0)); };
        const auto cellOn = [&](NodeId id, int cell) {  // giữa ô trên node
            const NodeView view = editor.viewOf(editor.placedOf(id)); const NodeLayout layout = layoutNode(view, editor.theme_, at(id), editor.worldScale());
            const auto body = stateBody(*g.find(id), editor.theme_, layout.body, editor.worldScale()); CHECK(body);
            return ImVec2(layout.body.min.x + body->grid.labelWidth + body->grid.cellWidth * (cell % body->grid.columns + 0.5f),
                          layout.body.min.y + editor.theme_.hexCellHeight * editor.worldScale() * (cell / body->grid.columns + 0.5f)); };
        ImVec2 p = cellOn(a, 5); click(p.x, p.y); CHECK(editor.hex_.node == a && editor.hex_.cursor.index == 5);
        type("ab1"); CHECK(data(a)[5] == 0xAB && data(a)[6] == 0x10 && editor.hex_.cursor.index == 6);
        key(ImGuiKey_Backspace); CHECK(data(a)[6] == 0); key(ImGuiKey_DownArrow); CHECK(editor.hex_.cursor.index == 10);
        type("7f"); CHECK(data(a)[10] == 0x7F); key(ImGuiKey_Home); ctrl(ImGuiKey_C);
        CHECK(std::string(ImGui::GetClipboardText()) == "00 00 00 00\n00 AB 00 00\n00 00 7F 00\n00 00 00 00");
        ImGui::SetClipboardText("1 2 3 4"); ctrl(ImGuiKey_V); CHECK(data(a)[0] == 1 && data(a)[3] == 4 && data(a)[5] == 0xAB);
        const Bytes before = data(a); ImGui::SetClipboardText("hello"); ctrl(ImGuiKey_V); CHECK(data(a) == before && !editor.notice_.empty());
        frame(40); ctrl(ImGuiKey_Z); CHECK(data(a)[0] == 0 || data(a) != before);
        // Mọi hình dạng đều vẽ được trên node, trong panel và trong tooltip.
        const NodeId b = make("State", 40, 420), x = make("XOR", 480, 40), v = make("Hex", 800, 40); CHECK(g.connect(a, 0, x, 0) && g.connect(x, 0, v, 0));
        for (const int size : {0, 1, 2, 3, 4, 5}) for (const int shape : {0, 1}) for (const int fill : {0, 1}) {
            Node& n = *g.find(b); n.setChoice(0, shape); n.setChoice(1, size); n.setChoice(3, fill); n.setNumber(0, 4096); n.setNumber(1, 16); n.setNumber(2, 256);
            editor.selection_ = {b}; frame(3); CHECK(n.error().empty()); editor.selection_ = {x}; frame(2); }
        CHECK(g.connect(b, 0, x, 1)); g.disconnect(x, 0); frame(3); CHECK(g.find(x)->outputs()[0].type == ValueType::State);
        editor.selection_ = {x}; frame(3);
        editor.openViewer({Editor::ViewerKind::Bytes, x, false, 0}); frame(5); CHECK(editor.portData(x, false, 0).size() == g.find(v)->outputValue(0).size()); key(ImGuiKey_Escape); editor.viewer_.reset(); frame(3);
        // Dây State: rê chuột lên thân các node và hai đầu dây không lỗi.
        for (float mx = 240; mx < 1000; mx += 23) { move(mx, 140); }
        // Hình dạng sai: panel vẫn vẽ, hết con trỏ trong lưới.
        editor.selection_ = {b}; g.find(b)->setNumber(2, 0); frame(3); CHECK(!g.find(b)->error().empty()); type("12"); key(ImGuiKey_Backspace);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
