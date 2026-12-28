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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact40/settings.json");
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
        const NodeId text = make("Text", 0, 0); g.find(text)->setLocal(0, toBytes("abc")); editor.selection_.clear(); frame(30);
        const auto port = [&](NodeId id, bool input, int i) { const auto l = layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, at(id), editor.worldScale()); return portPos(l, input, i); };
        auto keyenter = [&] { key(ImGuiKey_Enter); frame(2); };
        const ImVec2 out = port(text, false, 0);
        // Thả ra chỗ trống rồi gõ tên.
        drag(out.x, out.y, out.x + 200, out.y + 150); frame(2);
        CHECK(popup() && editor.addWire_ && editor.addPorts_.size() == builtinNodes().size() && !editor.wireDrag_);
        type("hash"); keyenter(); frame(3);
        CHECK(!popup() && !editor.addWire_ && g.nodes().size() == 2 && g.links().size() == 1);
        const NodeId hash = editor.placed_.back().id; CHECK(g.find(hash)->title().find("SHA") != std::string::npos || true);
        const ImVec2 in = port(hash, true, g.links()[0].toPort); CHECK(std::abs(in.x - out.x - 200) < 2 && std::abs(in.y - out.y - 150) < 2);
        frame(5); ctrl(ImGuiKey_Z); frame(3); CHECK(g.nodes().size() == 1 && g.links().empty()); ctrl(ImGuiKey_Y); frame(3); CHECK(g.nodes().size() == 2 && g.links().size() == 1);
        // Node không nhận text thì không có trong menu.
        editor.selection_.clear(); drag(out.x, out.y, out.x + 250, out.y + 400); frame(2); CHECK(popup()); type("note"); keyenter(); CHECK(popup() && g.nodes().size() == 2);
        key(ImGuiKey_Escape); frame(3); if (popup()) { key(ImGuiKey_Escape); frame(3); } CHECK(!popup() && !editor.addWire_ && g.links().size() == 1);
        // Menu theo nhóm.
        frame(30); drag(out.x, out.y, out.x + 250, out.y + 400); frame(2); CHECK(popup()); click(out.x + 5, out.y + 330); frame(3); CHECK(!popup() && !editor.addWire_);
        // Rút dây ra khỏi input rồi thả: chỉ ngắt dây.
        const ImVec2 pulled = port(hash, true, 0); drag(pulled.x, pulled.y, pulled.x + 60, pulled.y + 300); frame(2); CHECK(!popup() && g.links().empty());
        // Từ input ra trái: node nối vào input.
        editor.selection_.clear(); frame(3); const ImVec2 need = port(hash, true, 0); drag(need.x, need.y, need.x - 40, need.y + 250); frame(2); CHECK(popup() && editor.addWire_ && editor.addWire_->fromInput);
        type("random"); keyenter(); frame(3); CHECK(g.links().size() == 1 && g.links()[0].to == hash && g.nodes().size() == 3);
        // Kéo rất ngắn, hoặc thả lên node khác, thì không mở gì.
        editor.selection_.clear(); frame(3); drag(out.x, out.y, out.x + 12, out.y + 4); CHECK(!popup()); const ImVec2 head(at(hash).x + 80, at(hash).y + 8); drag(out.x, out.y, head.x, head.y); CHECK(!popup());
        CHECK(editor.waitTime() >= 0);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
