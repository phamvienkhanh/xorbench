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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact55/settings.json");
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
        const NodeId a = make("Text", 60, 100), b = make("Hash", 900, 100); g.find(a)->setLocal(0, toBytes("abc")); frame(2);
        CHECK(g.connect(a, 0, b, 0)); frame(3); editor.selection_.clear(); editor.propertiesCollapsed_ = true; frame(20);
        const auto port = [&](NodeId id, bool input, int i) { return portPos(layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, at(id), editor.worldScale()), input, i); };
        const auto middle = [&] { const ImVec2 p = port(a, false, 0), q = port(b, true, 0); return ImVec2((p.x + q.x) / 2, (p.y + q.y) / 2); };
        const auto open = [&] { const ImVec2 m = middle(); move(m.x, m.y); frame(3); CHECK(editor.wireUnder_.has_value()); rclick(m.x, m.y); CHECK(popup() && editor.menuWire_.has_value()); };
        const auto pick = [&](float row) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + 8 + (row + 0.5f) * ImGui::GetTextLineHeightWithSpacing()); frame(3); };
        const auto text = [&](const char* s) { ImGui::GetIO().AddInputCharactersUTF8(s); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, false); frame(3); };
        // Chèn node vào giữa.
        open(); pick(0); CHECK(popup() && editor.addInto_.has_value() && !editor.menuWire_);
        for (int i = 0; i < (int)builtinNodes().size(); ++i) { if (builtinNodes()[i].name == "Read File") CHECK(true); if (builtinNodes()[i].name == "Note" || builtinNodes()[i].name == "Random Bytes") CHECK(editor.addPorts_[i] < 0); if (builtinNodes()[i].name == "Encode") CHECK(editor.addPorts_[i] >= 0); }
        text("encode");
        CHECK(!popup() && editor.placed_.size() == 3 && g.links().size() == 2 && !editor.addInto_);
        const NodeId mid = editor.placed_.back().id; CHECK(g.linkTo(mid, 0) && g.linkTo(mid, 0)->from == a && g.linkTo(b, 0)->from == mid);
        editor.undo(); frame(2); CHECK(g.links().size() == 1 && editor.placed_.size() == 2);
        // Mở rồi bỏ menu thêm node: dây giữ nguyên, lần sau thêm node không bị chèn vào dây.
        open(); pick(0); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false); frame(3);
        CHECK(!popup() && !editor.addInto_ && g.links().size() == 1);
        // Inspect.
        open(); pick(1); CHECK(popup() && editor.viewer_ && editor.viewer_->node == a && !editor.viewer_->input); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false); frame(3); CHECK(!popup());
        // Mở project khác khi menu còn mở.
        open(); { Project p = importProject(editor.projectText(), builtinNodes()); editor.applyProject(std::move(p)); } frame(3); CHECK(!popup() && !editor.menuWire_);
        const NodeId c = editor.placed_[0].id, d = editor.placed_[1].id; (void)c; frame(30); CHECK(g.links().size() == 1);
        open(); { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + w->Size.y - 14); frame(3); } CHECK(g.links().empty() && !popup() && g.linkTo(d, 0) == nullptr);
        // Click phải vào nền vẫn mở menu thêm node.
        rclick(middle().x, middle().y + 200); CHECK(popup() && !editor.menuWire_ && !editor.addInto_);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
