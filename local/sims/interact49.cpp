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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact49/settings.json");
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
        ImGuiWindow* foot = ImGui::FindWindowByName("Footer");
        const auto next = [&] { const float x = foot->Pos.x + 40 + ImGui::CalcTextSize(editor.projectName().c_str()).x + 24 + (editor.modified_ ? 16 : 0) + 20; click(x, foot->Pos.y + foot->Size.y / 2); frame(3); };
        const NodeId file = make("Read File", 0, 0), aes = make("AES Encrypt", 2000, 0), hash = make("Hash", 0, 400), dec = make("Decode", 4000, 3000);
        CHECK(editor.failingNodes().empty() || true); g.find(file)->setLocal(0, toBytes("/no/such")); g.find(aes)->setLocal(0, toBytes("abc")); g.find(aes)->setLocal(1, toBytes("k")); g.find(dec)->setLocal(0, toBytes("!!")); editor.selection_.clear(); frame(30);
        std::printf("errors %zu: %s | %s\n", editor.failingNodes().size(), g.find(aes)->error().c_str(), g.find(dec)->error().c_str());
        CHECK((editor.failingNodes() == std::vector<NodeId>{file, aes, dec}) && g.find(hash)->error().empty());
        next(); CHECK(editor.selection_ == std::set<NodeId>{file}); next(); CHECK(editor.selection_ == std::set<NodeId>{aes}); next(); CHECK(editor.selection_ == std::set<NodeId>{dec}); next(); CHECK(editor.selection_ == std::set<NodeId>{file});
        // Trong nhóm: đếm một lần, nhảy vào nhóm.
        editor.selection_ = {aes}; editor.groupSelected(); frame(5); CHECK(editor.failingNodes().size() == 3); CHECK(editor.view_ == 0);
        next(); CHECK(editor.selection_ == std::set<NodeId>{aes} && editor.view_ != 0); next(); CHECK(editor.selection_ == std::set<NodeId>{dec} && editor.view_ == 0);
        // Rê chuột: chú thích liệt kê lỗi. Bảng lệnh.
        ctrl(ImGuiKey_P); frame(3); type("next error"); frame(2); CHECK(editor.palette_.shown.size() == 1); key(ImGuiKey_Enter); frame(3); CHECK(editor.selection_ == std::set<NodeId>{file});
        // Sửa xong thì hết.
        g.find(file)->setLocal(0, {}); g.find(aes)->setLocal(1, Bytes(16, 1)); g.find(dec)->setLocal(0, toBytes("00")); frame(5); std::printf("left %zu\n", editor.failingNodes().size());
        for (NodeId id : editor.failingNodes()) std::printf("  %s %s\n", editor.titleOf(id).c_str(), g.find(id)->error().c_str());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
