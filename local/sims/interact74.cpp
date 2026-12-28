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
#include "project/group.h"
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact74/settings.json");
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
        // Tìm một nút theo tên trong cửa sổ con đang mở, rồi bấm vào nó.
        const auto press = [&](const char* child, const char* label) {
            for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) {
                if (!w->WasActive || std::string(w->Name).find(child) == std::string::npos) continue;
                const ImGuiID id = w->GetID(label);
                for (float y = w->Pos.y + 4; y < w->Pos.y + w->Size.y; y += 6) { frame(1); move(w->Pos.x + 40, y); if (ImGui::GetCurrentContext()->HoveredId == id) { down(); up(); frame(3); return true; } }
            }
            return false; };
        const NodeId text = make("Text", 0, 100), hash = make("Hash", 420, 300), hex = make("Hex", 0, 500);
        g.find(text)->setLocal(0, toBytes("hello world")); g.find(hex)->setLocal(0, {1, 2, 3});
        CHECK(g.connect(text, 0, hash, 0)); editor.selection_.clear(); frame(5);
        const auto steps = editor.history_.size();
        const auto cut = [&](Editor::Viewer viewer, std::size_t a, std::size_t b) {
            editor.openViewer(viewer, Editor::BytesPage::Bytes); frame(5); editor.bytes_.anchor = a; editor.bytes_.caret = b; frame(3);
            const bool pressed = press("selection", "Cut out with a Slice node"); frame(5); return pressed; };
        CHECK(cut({Editor::ViewerKind::Bytes, text, false, 0}, 10, 6));
        CHECK(!popup() && !editor.viewer_ && g.nodes().size() == 4 && editor.history_.size() == steps + 1);
        NodeId slice = editor.placed_.back().id;
        CHECK(toString(g.find(slice)->outputValue(0)) == "world" && editor.selection_ == std::set<NodeId>{slice});
        const ImVec2 first = pos(slice);
        CHECK(first.x > pos(text).x + 100);
        // Từ input có dây: cắt ở output nối vào nó, và không đè lên node vừa thêm.
        CHECK(cut({Editor::ViewerKind::Bytes, hash, true, 0}, 0, 4));
        slice = editor.placed_.back().id;
        CHECK(toString(g.find(slice)->outputValue(0)) == "hello" && g.linkTo(slice, 0)->from == text && pos(slice).y > first.y + 100);
        // Input tự gõ: nút tắt.
        const auto count = g.nodes().size();
        cut({Editor::ViewerKind::Bytes, hex, true, 0}, 0, 1);
        CHECK(g.nodes().size() == count && editor.viewer_); key(ImGuiKey_Escape); frame(3);
        ctrl(ImGuiKey_Z); CHECK(g.nodes().size() == count - 1);
        // Node bên trong nhóm, và output của nhóm.
        const NodeId after = make("Length", 1200, 700); CHECK(g.connect(hash, 0, after, 0)); frame(3);
        editor.selection_ = {hash}; editor.groupSelected(); frame(5);
        const NodeId group = *editor.selection_.begin();
        CHECK(cut({Editor::ViewerKind::Bytes, hash, false, 0}, 0, 3)); slice = editor.placed_.back().id;
        CHECK(editor.placedOf(slice).group == group && editor.view_ == group && g.find(slice)->outputValue(0).size() == 4);
        editor.showGroup(0); frame(3);
        const NodeId end = endOf(g, editor.placed_, group, GroupRole::Outputs);
        if (!g.find(end)->outputs().empty() && !g.find(end)->outputValue(0).empty()) {
            CHECK(cut({Editor::ViewerKind::Bytes, end, false, 0}, 1, 1)); slice = editor.placed_.back().id;
            CHECK(editor.placedOf(slice).group == 0 && editor.view_ == 0 && g.find(slice)->outputValue(0).size() == 1);
        } else CHECK(false);
        editor.openViewer({Editor::ViewerKind::Bytes, text, false, 0}, Editor::BytesPage::Bytes); frame(5); editor.bytes_.anchor = 0; editor.bytes_.caret = 4; frame(3);
        CHECK(press("selection", "Change with a Patch node")); frame(5); const NodeId patch = editor.placed_.back().id;
        CHECK(g.find(patch)->title() == "Patch" && toString(g.find(patch)->inputValue(2)) == "hello" && toString(g.find(patch)->outputValue(0)) == "hello world");
        g.find(patch)->setLocal(2, toBytes("HELLO")); frame(5); CHECK(toString(g.find(patch)->outputValue(0)) == "HELLO world");
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
