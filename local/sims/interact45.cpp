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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact45/settings.json");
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
        const NodeId key1 = make("Random Bytes", 0, 0), iv = make("Random Bytes", 0, 300), aes = make("AES Encrypt", 500, 0), note = make("Note", 0, 600);
        const auto portNamed = [&](NodeId id, const char* n) { const auto& in = g.find(id)->inputs(); for (int i = 0; i < (int)in.size(); ++i) if (in[i].name == n) return i; return -1; };
        CHECK(g.connect(key1, 0, aes, portNamed(aes, "key")) && g.connect(iv, 0, aes, portNamed(aes, "iv"))); editor.selection_.clear(); frame(30);
        const auto view = [&](NodeId id) { return editor.viewOf(editor.placedOf(id)); };
        const auto lay = [&](NodeId id) { return layoutNode(view(id), editor.theme_, at(id), editor.worldScale()); };
        CHECK(view(key1).purpose == "key" && view(iv).purpose == "iv" && view(key1).title == "Random Bytes" && editor.titleOf(iv) == "Random Bytes \u2192 iv" && view(aes).purpose.empty());
        const auto twice = [&](ImVec2 p) { frame(30); move(p.x, p.y); for (int i = 0; i < 2; ++i) { ImGui::GetIO().AddMouseButtonEvent(0, true); frame(1); ImGui::GetIO().AddMouseButtonEvent(0, false); frame(1); } frame(4); };
        // Double-click vào tiêu đề rồi gõ tên.
        const float top = lay(key1).inputY.empty() ? lay(key1).outputY[0] : lay(key1).outputY[0]; const ImVec2 where = pos(key1);
        twice(ImVec2(at(key1).x + 80, at(key1).y + 10)); CHECK(editor.rename_ == key1); type("Session key"); key(ImGuiKey_Enter); frame(3);
        CHECK(editor.rename_ == 0 && g.find(key1)->name() == "Session key" && view(key1).title == "Session key" && !view(key1).kind.empty() && view(key1).purpose.empty());
        CHECK(lay(key1).outputY[0] - at(key1).y > top - at(iv).y + at(iv).y - at(key1).y + 5 && pos(key1).x == where.x);
        ctrl(ImGuiKey_Z); frame(3); CHECK(g.find(key1)->name().empty() && view(key1).purpose == "key"); ctrl(ImGuiKey_Y); frame(3); CHECK(g.find(key1)->name() == "Session key");
        // F2, Esc trả lại tên cũ, để trống thì về mặc định.
        editor.selection_ = {key1}; frame(3); key(ImGuiKey_F2); frame(3); CHECK(editor.rename_ == key1); type("other"); key(ImGuiKey_Escape); frame(3); CHECK(editor.rename_ == 0 && g.find(key1)->name() == "Session key");
        key(ImGuiKey_F2); frame(3); key(ImGuiKey_Delete); key(ImGuiKey_Enter); frame(3); CHECK(g.find(key1)->name().empty() && g.nodes().size() == 4);
        // Gõ tên ở tiêu đề của panel.
        { ImGuiWindow* panel = ImGui::FindWindowByName("Properties"); CHECK(panel != nullptr); click(panel->Pos.x + 150, panel->Pos.y + panel->WindowPadding.y + 8); CHECK(ImGui::GetIO().WantTextInput); type("Panel key"); key(ImGuiKey_Enter); frame(3); CHECK(g.find(key1)->name() == "Panel key"); g.find(key1)->setName(""); editor.selection_ = {key1}; frame(3); }
        // Click ra ngoài khi đang gõ vẫn giữ tên. Ghi chú không đổi tên bằng F2.
        key(ImGuiKey_F2); frame(3); type("K1"); click(at(aes).x + 100, at(aes).y + 700); frame(3); CHECK(editor.rename_ == 0 && g.find(key1)->name() == "K1");
        editor.selection_ = {note}; frame(3); key(ImGuiKey_F2); frame(3); CHECK(editor.rename_ == 0);
        // Thu gọn, node khác loại, bảng lệnh tìm theo cả tên lẫn loại.
        editor.selection_ = {key1}; editor.collapseSelected(); frame(3); key(ImGuiKey_F2); frame(3); CHECK(editor.rename_ == key1); key(ImGuiKey_Escape); frame(3);
        ctrl(ImGuiKey_P); frame(3); type("k1 random"); frame(2); CHECK(editor.palette_.shown.size() == 1); key(ImGuiKey_Enter); frame(3); CHECK(editor.selection_ == std::set<NodeId>{key1});
        ctrl(ImGuiKey_P); frame(3); type("random iv"); frame(2); CHECK(!editor.palette_.shown.empty() && editor.palette_.items[editor.palette_.shown[0]].name.find("iv") != std::string::npos); key(ImGuiKey_Escape); frame(3); if (popup()) { key(ImGuiKey_Escape); frame(3); }
        // Trong nhóm: gợi ý theo port bên trong; nhóm double-click vẫn mở.
        editor.selection_ = {aes}; editor.groupSelected(); frame(5); CHECK(view(iv).purpose == "iv"); NodeId shell = 0; for (const auto& p : editor.placed_) if (g.find(p.id)->groupRole() == GroupRole::Shell) shell = p.id;
        editor.selection_ = {shell}; frame(3); key(ImGuiKey_F2); frame(3); type("Lock"); key(ImGuiKey_Enter); frame(3); CHECK(g.find(shell)->label() == "Lock" && view(shell).kind.empty());
        editor.selection_.clear(); twice(ImVec2(at(shell).x + 80, at(shell).y + 10)); CHECK(editor.view_ == shell && editor.rename_ == 0);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
