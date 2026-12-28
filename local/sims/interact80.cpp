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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact80/settings.json");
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
        const auto find = [&](const char* what) { if (!popup()) ctrl(ImGuiKey_F, true); frame(3); CHECK(popup()); ctrl(ImGuiKey_A); ImGui::GetIO().AddInputCharactersUTF8(what); frame(3); };
        const NodeId text = make("Text", 0, 100), hash = make("Hash", 420, 100), aes = make("AES Encrypt", 840, 100);
        g.find(text)->setLocal(0, toBytes("one beef two beef")); g.find(aes)->setLocal(1, {0, 0xBE, 0xEF}); CHECK(g.connect(text, 0, hash, 0)); editor.selection_.clear(); frame(3);
        find("beef"); CHECK(editor.findText_ == "beef" && editor.found_.size() == 2);
        key(ImGuiKey_Enter); frame(5); CHECK(editor.viewer_ && editor.viewer_->node == text && editor.bytes_.anchor == 4 && editor.bytes_.caret == 7 && editor.bytes_.matches.size() == 2 && editor.found_.empty());
        key(ImGuiKey_Escape); frame(5); CHECK(!editor.viewer_ && !popup());
        // Click vào dòng thứ hai: khóa gõ ở input của AES.
        find("beef"); { ImGuiWindow* w = nullptr; for (ImGuiWindow* v : ImGui::GetCurrentContext()->Windows) if (v->WasActive && std::strstr(v->Name, "/found_")) w = v; CHECK(w); click(w->Pos.x + 30, w->Pos.y + ImGui::GetTextLineHeightWithSpacing() * 1.5f); } frame(5);
        CHECK(editor.viewer_ && editor.viewer_->node == aes && editor.viewer_->input && editor.viewer_->port == 1 && editor.bytes_.anchor == 1 && editor.bytes_.caret == 2 && editor.bytes_.searchKind == 1);
        key(ImGuiKey_Escape); frame(5);
        // Dữ liệu đổi lúc bảng đang mở, rồi project khác được mở.
        find("beef"); g.find(text)->setLocal(0, toBytes("nothing")); frame(3); CHECK(editor.found_.size() == 1);
        editor.applyProject(Project{}); frame(3); CHECK(editor.found_.empty()); key(ImGuiKey_Escape); frame(3); CHECK(!popup());
        ctrl(ImGuiKey_F); frame(3); CHECK(popup() && !editor.palette_.items.empty()); key(ImGuiKey_Escape);
        // Dữ liệu lớn: mỗi lần gõ không được lâu.
        const NodeId big = make("Hex", 0, 0); g.find(big)->setLocal(0, Bytes(std::size_t(50) << 20, 7)); frame(3); editor.selection_.clear();
        const auto start = std::chrono::steady_clock::now(); CHECK(findData(g, "needle").empty()); std::printf("50 MB: %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
