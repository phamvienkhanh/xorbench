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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact99/settings.json");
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

        // S-box: bảng có sẵn, tính chất, dây vào bảng.
        const NodeId st = make("State", 0, 0), box = make("S-box", 300, 0); CHECK(g.connect(st, 0, box, 0));
        editor.selection_ = {box}; frame(5); ImGuiWindow* pw = ImGui::FindWindowByName("Properties"); Node& node = *g.find(box);
        const auto preset = [&](NodeId id, int i) { const ImGuiID want = ImHashStr("##preset", 0, ImHashData(&id, sizeof id, pw->ID)); pw->Scroll.y = 0; frame(2);
            for (float y = 40; y < pw->Size.y; y += 6) { move(pw->Pos.x + 80, pw->Pos.y + y); if (ImGui::GetCurrentContext()->HoveredId == want) { click(pw->Pos.x + 80, pw->Pos.y + y); frame(3); if (!popup()) return false;
                ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + ImGui::GetStyle().WindowPadding.y + (float(i) + 0.4f) * ImGui::GetTextLineHeightWithSpacing()); frame(3); return true; } } return false; };
        CHECK(node.error().empty() && editor.facts_.second.size() == 9 && editor.facts_.second[2][1] == "4");
        CHECK(preset(box, 1)); CHECK(node.inputs()[1].local.size() == 16 && editor.facts_.second[0][1] == "4 bits" && node.error().empty());
        editor.undo(); frame(3); CHECK(node.inputs()[1].local.size() == 256 && editor.facts_.second[0][1] == "8 bits");
        const NodeId h = make("Hex", 0, 300); g.find(h)->setLocal(0, Bytes(16, 1)); CHECK(g.connect(h, 0, box, 1)); editor.selection_ = {box}; frame(3);
        CHECK(!preset(box, 1) && editor.facts_.second[1][1] == "no");
        g.find(h)->setLocal(0, Bytes(5, 1)); frame(3); CHECK(!node.error().empty() && editor.facts_.second.empty());
        // Permutation: chọn bảng PRESENT đổi luôn các lựa chọn, và là một bước undo.
        const NodeId perm = make("Permutation", 600, 0); CHECK(g.connect(st, 0, perm, 0)); editor.selection_ = {perm}; frame(5); Node& pn = *g.find(perm); CHECK(pn.error().empty() && !pn.choices()[3].visible && editor.facts_.second.empty());
        CHECK(preset(perm, 1)); CHECK(pn.choices()[0].selected == 1 && pn.choices()[3].visible && pn.error().find("128 bits") != std::string::npos); editor.undo(); frame(3); CHECK(pn.choices()[0].selected == 0 && pn.error().empty());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
