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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact21/settings.json");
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
        const std::filesystem::path folder = "cfg/interact21/groups";
        std::error_code ec; for (const char* n : {"Seal.json", "bad.json"}) std::filesystem::remove(folder / n, ec); editor.savedGroups_ = listGroups(folder); frame(3); CHECK(editor.savedGroups_.empty());
        const NodeId a = make("Hash", 0, 0), b = make("Encode", 300, 0); CHECK(g.connect(a, 0, b, 0)); g.find(a)->setLocal(0, toBytes("abc")); editor.selection_ = {a, b}; frame(3);
        ctrl(ImGuiKey_G); const NodeId shell = *editor.selection_.begin(); g.find(shell)->setName("Seal"); frame(3); CHECK(g.nodes().size() == 5);
        // menu click phải: dòng thứ hai là Save to library
        auto menu = [&](int row) { editor.fitView(); frame(3); ImVec2 p = at(*editor.selection_.begin()); rclick(p.x + 60, p.y + 8); ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + 14 + row * ImGui::GetTextLineHeightWithSpacing()); frame(3); };
        menu(1); CHECK(editor.savedGroups_.size() == 1 && editor.savedGroups_[0].name == "Seal" && !editor.question_ && !editor.noticeFailed_);
        CHECK(!editor.selection_.empty() && g.nodes().size() == 5);
        // trùng tên thì hỏi: Esc giữ nguyên, Enter-click thay
        const auto stamp = std::filesystem::last_write_time(folder / "Seal.json"); menu(1); CHECK(editor.question_ && ImGui::IsPopupOpen("Group library", ImGuiPopupFlags_AnyPopupId)); key(ImGuiKey_Escape); frame(3); CHECK(!editor.question_ && std::filesystem::last_write_time(folder / "Seal.json") == stamp);
        menu(1); CHECK(editor.question_); { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 60, w->Pos.y + w->Size.y - 24); frame(3); } CHECK(!editor.question_ && std::filesystem::last_write_time(folder / "Seal.json") > stamp);
        // kéo thẻ ra canvas: bản sao độc lập, kết quả giống bản gốc
        editor.selection_.clear(); frame(4); float cy = 0; for (float y = 70; y < 200 && !cy; y += 8) { drag(100, y, ox + 700, 700); frame(4); if (g.nodes().size() != 5) cy = y + 8; }
        CHECK(g.nodes().size() == 10 && editor.selection_.size() == 1); const NodeId copy = *editor.selection_.begin(); CHECK(copy != shell && g.find(copy)->name() == "Seal"); { ImVec2 p = at(copy); CHECK(std::abs(p.x + 100 - ox - 700) < 3 && std::abs(p.y + 15 - 700) < 3); }
        int same = 0; for (auto& [id, n] : g.nodes()) same += n->title() == "Encode" && n->outputValue(0) == g.find(b)->outputValue(0); CHECK(same == 2 && !g.find(b)->outputValue(0).empty());
        ctrl(ImGuiKey_Z); CHECK(g.nodes().size() == 5);
        // kéo vào trong nhóm đang mở
        editor.showGroup(shell); frame(3); drag(100, cy, ox + 700, 700); frame(4); CHECK(g.nodes().size() == 10 && editor.placedOf(*editor.selection_.begin()).group == shell); editor.showGroup(0); frame(3);
        // file hỏng: báo lỗi, không đổi gì
        { std::ofstream(folder / "bad.json") << "{"; } editor.savedGroups_ = listGroups(folder); CHECK(editor.savedGroups_.size() == 2); editor.insertGroup(folder / "bad.json", ImVec2(0, 0)); CHECK(editor.noticeFailed_ && g.nodes().size() == 10);
        std::filesystem::remove(folder / "bad.json"); editor.savedGroups_ = listGroups(folder); frame(3);
        // tìm kiếm, và xóa khỏi thư viện có hỏi lại
        editor.search_ = "zzz"; frame(3); editor.search_ = "sea"; frame(3); editor.search_.clear(); frame(3);
        for (int i = 0; i < 2; ++i) { rclick(100, cy); { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + 14); frame(3); } CHECK(editor.question_); if (i == 0) { key(ImGuiKey_Escape); frame(3); CHECK(std::filesystem::exists(folder / "Seal.json")); } }
        { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 60, w->Pos.y + w->Size.y - 24); frame(3); } CHECK(editor.savedGroups_.empty() && !std::filesystem::exists(folder / "Seal.json") && g.nodes().size() == 10);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
