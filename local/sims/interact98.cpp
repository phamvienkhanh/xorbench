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
#include "core/group_test.h"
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact98/settings.json");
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

        // Check Decryption: chọn nhóm và port trong panel.
        using D = DecryptionTestNode;
        const auto box = [&](const char* title) { const NodeId a = make("Hex", 0, 0), b = make("Hex", 0, 200), x = make("XOR", 300, 0), v = make("Hex", 700, 0);
            g.find(a)->setLocal(0, Bytes(16, 0x0F)); g.find(b)->setLocal(0, Bytes(16, 0xF0)); CHECK(g.connect(a, 0, x, 0) && g.connect(b, 0, x, 1) && g.connect(x, 0, v, 0));
            editor.selection_ = {x}; frame(2); editor.groupSelected(); frame(3); const NodeId id = *editor.selection_.begin(); CHECK(g.find(id)->groupRole() == GroupRole::Shell); g.find(id)->setName(title); return id; };
        const NodeId one = box("Enc"), two = box("Dec"), test = make("Check Decryption", 300, 400);
        const auto settle = [&] { for (int i = 0; i < 2000 && (frame(1), g.find(test)->busy()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); frame(2); };
        editor.selection_ = {test}; frame(5); ImGuiWindow* pw = ImGui::FindWindowByName("Properties"); Node& node = *g.find(test);
        CHECK(node.error().empty() && node.status() == "Choose a group in the panel");
        const auto open = [&](int number, const char* name) { ImGuiID want = ImHashStr(name, 0, ImHashData(&number, sizeof number, ImHashData(&test, sizeof test, pw->ID)));
            for (float y = 40; y < pw->Size.y; y += 6) { move(pw->Pos.x + 80, pw->Pos.y + y); if (ImGui::GetCurrentContext()->HoveredId == want) { click(pw->Pos.x + 80, pw->Pos.y + y); frame(3); return popup(); } } return false; };
        const auto row = [&](int i) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + ImGui::GetStyle().WindowPadding.y + (float(i) + 0.4f) * ImGui::GetTextLineHeightWithSpacing()); frame(3); };
        CHECK(!open(D::Plaintext, "##port"));  // chưa chọn nhóm thì chưa có port để chọn
        CHECK(open(D::EncryptGroup, "##group")); row(0); CHECK(node.numbers()[D::EncryptGroup].value == one);
        CHECK(open(D::DecryptGroup, "##group")); row(1); CHECK(node.numbers()[D::DecryptGroup].value == two);
        settle(); if (!node.error().empty()) std::printf("%s\n", node.error().c_str());
        CHECK(node.error().empty() && node.outputValue(D::Ok) == boolBytes(true));
        CHECK(open(D::Plaintext, "##port")); row(1); CHECK(node.numbers()[D::Plaintext].value == 1); settle(); std::printf("%s | %s\n", node.status().c_str(), node.error().c_str());
        // Đổi nhóm thì port chọn trước đó bị bỏ.
        CHECK(open(D::EncryptGroup, "##group")); row(1); CHECK(node.numbers()[D::EncryptGroup].value == two && !node.numbers()[D::Plaintext].value); settle(); CHECK(node.outputValue(D::Ok) == boolBytes(true));
        // Node nằm trong nhóm thì không thử được chính nhóm đó; nhóm bị xóa thì báo.
        editor.selection_ = {two}; editor.removeSelected(); frame(3); editor.selection_ = {test}; settle(); CHECK(!node.error().empty() || g.find(test) == nullptr); editor.undo(); settle(); CHECK(node.error().empty());
        editor.settings_.propertiesWidth = 280; frame(5);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
