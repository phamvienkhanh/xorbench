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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact52/settings.json");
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
        const NodeId text = make("Text", 0, 0), hash = make("Hash", 400, 0), aes = make("AES Encrypt", 800, 0), note = make("Note", 0, 500); g.find(text)->setLocal(0, toBytes("line one\nline two")); CHECK(g.connect(text, 0, hash, 0)); editor.selection_.clear(); frame(30);
        ImGuiWindow* c = ImGui::FindWindowByName("Canvas");
        const auto row = [&](int i, float x) { return ImVec2(c->Pos.x + 14 + x, c->Pos.y + editor.canvasSize_.y - 14 - editor.watchedSize_.y + 5 + (i + 0.5f) * (ImGui::GetTextLineHeight() + 8)); };
        CHECK(editor.watchedSize_.y == 0);
        // Ghim từ menu click phải: dò từng dòng tới khi trúng Watch.
        const auto watchFromMenu = [&](NodeId id) { const std::size_t before = editor.watched_.size(); const ImVec2 p = at(id); for (int i = 0; i < 40 && editor.watched_.size() == before; ++i) { editor.selection_ = {id}; rclick(p.x + 60, p.y + 10); if (!popup()) break; ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; const float h = ImGui::GetTextLineHeightWithSpacing(); const float y = w->Pos.y + w->Size.y - 14 - 8 - h * 2.0f - i * 4; move(w->Pos.x + 20, y); frame(2); std::string name; if (g.find(id) == nullptr) return; const auto links = g.links().size(); const auto shape = editor.placedOf(id).shape.collapsed; click(w->Pos.x + 20, y); if (popup()) { key(ImGuiKey_Escape); click(c->Pos.x + 900, c->Pos.y + 700); } if (editor.placedOf(id).shape.collapsed != shape || editor.rename_ != 0 || g.links().size() != links) break; } };
        watchFromMenu(hash); CHECK(editor.watched_.size() == 1 && editor.watched_[0].node == hash); editor.rename_ = 0; editor.selection_.clear(); frame(3); CHECK(editor.watchedSize_.y > 0);
        for (int p : {0, 1}) editor.watched_.push_back({aes, p}); editor.watched_.push_back({text, 0}); frame(3); CHECK(editor.watchedNow().size() == 4);
        // Rê chuột: chú thích, không khoanh vùng, không chọn dây hay port phía sau.
        { const ImVec2 p = row(0, 50); move(p.x, p.y); frame(3); int tips = 0; for (ImGuiWindow* k : ImGui::GetCurrentContext()->Windows) tips += k->Active && (k->Flags & ImGuiWindowFlags_Tooltip) && !k->Hidden; CHECK(tips == 1 && !editor.portHover_); }
        // Click thì tới node.
        { const ImVec2 p = row(3, 50); click(p.x, p.y); CHECK(editor.selection_ == std::set<NodeId>{text} && !editor.marquee_ && editor.dragNode_ == 0); }
        // Trong nhóm khác vẫn thấy, click thì ra ngoài.
        editor.selection_ = {hash}; editor.groupSelected(); frame(5); const NodeId shell = editor.placedOf(hash).group; CHECK(shell != 0 && editor.watchedNow().size() == 4); { const ImVec2 p = row(0, 50); click(p.x, p.y); frame(3); CHECK(editor.view_ == shell); } { const ImVec2 p = row(3, 50); click(p.x, p.y); frame(3); CHECK(editor.view_ == 0); }
        // Xóa node thì ẩn, hoàn tác thì hiện lại.
        editor.selection_ = {aes}; editor.removeSelected(); frame(5); CHECK(editor.watchedNow().size() == 2); ctrl(ImGuiKey_Z); frame(5); CHECK(editor.watchedNow().size() == 4);
        // Port bị ẩn: AES-CBC không có tag.
        { const auto& o = g.find(aes)->choices()[0].options; for (int i = 0; i < (int)o.size(); ++i) if (o[i] == "CBC") g.find(aes)->setChoice(0, i); } frame(3); CHECK(editor.watchedNow().size() == 3);
        // Dấu x bỏ ghim đúng dòng.
        { const ImVec2 p = row(0, editor.watchedSize_.x - 10); const auto sel = editor.selection_; click(p.x, p.y); CHECK(editor.watched_.size() == 3 && editor.watched_[0].node == aes && editor.selection_ == sel); }
        // Giá trị xấu, dài, rỗng.
        for (const std::string& t : {std::string(), std::string(3000, 'x'), std::string("\xFF\x00\n", 3)}) { g.find(text)->setLocal(0, toBytes(t)); frame(3); } (void)note;
        editor.applyProject(Project{}); frame(3); CHECK(editor.watched_.empty() && editor.watchedSize_.y == 0);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
