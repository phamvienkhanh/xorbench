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
#include "core/table_node.h"
#include "core/group_test.h"
#include "core/inspect.h"
#include <thread>
#include <chrono>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact102/settings.json");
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
        // Differential Test: chọn nhóm trong panel, gõ hiệu, bật Every input.
        using D = DifferentialTestNode;
        const NodeId st = make("State", 0, 0), box = make("S-box", 300, 0), v = make("Hex", 600, 0);
        g.find(st)->setChoice(0, 0); g.find(st)->setChoice(1, 1); g.find(st)->setNumber(0, 2); static_cast<TableNode&>(*g.find(box)).usePreset(3);
        CHECK(g.connect(st, 0, box, 0) && g.connect(box, 0, v, 0));
        editor.selection_ = {box}; frame(2); editor.groupSelected(); frame(3); const NodeId group = *editor.selection_.begin();
        const NodeId test = make("Differential Test", 300, 300); Node& node = *g.find(test);
        const auto settle = [&] { for (int i = 0; i < 5000 && (frame(1), node.busy()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); frame(2); };
        editor.selection_ = {test}; frame(5); ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        const auto hover = [&](ImGuiID want) { for (float y = 40; y < pw->Size.y; y += 6) { move(pw->Pos.x + 80, pw->Pos.y + y); if (ImGui::GetCurrentContext()->HoveredId == want) return pw->Pos.y + y; } return -1.0f; };
        const ImGuiID base = ImHashData(&test, sizeof test, pw->ID); int number = D::Group;
        float y = hover(ImHashStr("##group", 0, ImHashData(&number, sizeof number, base))); CHECK(y > 0); click(pw->Pos.x + 80, y); frame(3); CHECK(popup());
        if (popup()) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + ImGui::GetStyle().WindowPadding.y + 0.4f * ImGui::GetTextLineHeightWithSpacing()); frame(3); }
        CHECK(node.numbers()[D::Group].value == group);
        settle(); CHECK(node.error() == "Type a difference of 1 byte for \"s\", now it has 0 bytes");
        node.setLocal(D::Difference, Bytes{0xB0}); node.setToggle(D::everyInput, true); frame(2); settle();
        std::printf("%s | %s\n", node.error().c_str(), node.status().c_str());
        CHECK(node.error().empty() && node.status() == "Most common: 20, 128 of 256 pairs, p = 0.5 = 2^-1.00");
        CHECK(toString(node.outputValue(D::Report)).find("Round 1") != std::string::npos);
        frame(10); editor.selection_ = {test}; editor.removeSelected(); frame(5); CHECK(g.find(test) == nullptr);
        // Linear Test trên cùng nhóm: panel vẽ được, mặt nạ B0 và 40 lệch +1/4.
        using L = LinearTestNode;
        const NodeId lin = make("Linear Test", 300, 300); Node& ln = *g.find(lin);
        ln.setNumber(L::Group, group); ln.setLocal(L::InputMask, Bytes{0xB0}); ln.setLocal(L::OutputMask, Bytes{0x40}); ln.setToggle(L::everyInput, true);
        editor.selection_ = {lin}; frame(5);
        for (int i = 0; i < 5000 && (frame(1), ln.busy()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); frame(3);
        std::printf("%s | %s\n", ln.error().c_str(), ln.status().c_str());
        CHECK(ln.error().empty() && ln.status().find("Bias: +0.2500") == 0);
        // Last Round Attack: panel vẽ được ở cả hai cách, đổi cách thì đổi input.
        using A = LastRoundAttackNode;
        const NodeId atk = make("Last Round Attack", 300, 600); Node& an = *g.find(atk);
        editor.selection_ = {atk}; frame(5); CHECK(an.status() == "Choose a group in the panel");
        an.setNumber(A::EncryptGroup, group); an.setNumber(A::UndoGroup, group); frame(5); CHECK(!an.error().empty()); std::printf("attack: %s\n", an.error().c_str());
        an.setChoice(0, A::Linear); frame(5); CHECK(an.inputs()[A::OutputMask].visible && !an.inputs()[A::Expected].visible);
        // Integral Test trên nhóm một S-box: phần tử 0 active thì phần tử 0 ra mọi giá trị, phần tử 1 không đổi.
        using I = IntegralTestNode;
        const NodeId itg = make("Integral Test", 300, 900); Node& in = *g.find(itg);
        in.setNumber(I::Group, group); in.setChoice(0, 3); editor.selection_ = {itg}; frame(5);
        for (int i = 0; i < 5000 && (frame(1), in.busy()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); frame(3);
        std::printf("%s | %s\n", in.error().c_str(), in.status().c_str());
        CHECK(in.error().empty() && toString(in.outputValue(I::Report)).find("round 1  AC") != std::string::npos);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
