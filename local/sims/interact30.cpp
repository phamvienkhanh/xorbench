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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact30/settings.json");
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

        // Nhóm lặp chuỗi N lần, làm bằng chuột như người dùng, rồi lưu thành project mẫu.
        frame(5); const std::string out_file = std::filesystem::absolute("repeat-string.json").string();
        auto panel = [&] { return ImGui::FindWindowByName("Properties"); };
        auto center = [&](NodeId id) { const ImVec2 p = at(id); return ImVec2(p.x + 100 * editor.worldScale(), p.y + 12 * editor.worldScale()); };
        auto port = [&](NodeId id, bool input, int row) { const ImVec2 p = at(id); const Theme& t = editor.theme_; const float z = editor.worldScale(); return ImVec2(p.x + (input ? 2 : t.nodeWidth - 2) * z, p.y + (t.headerHeight + t.padding + t.rowHeight * (row + 0.5f)) * z); };
        auto wire = [&](NodeId from, int o, NodeId to, int i) { const ImVec2 a = port(from, false, o), b = port(to, true, i); const auto n = g.links().size(); drag(a.x, a.y, b.x, b.y); CHECK(g.links().size() == n + 1); };
        // Ba nhóm, mỗi nhóm một input, cùng nhận một chuỗi.
        const NodeId word = make("Text", 0, 220); g.find(word)->setLocal(0, toBytes("abc"));
        auto put = [&](NodeId id, ImVec2 pos) { for (auto& p : editor.placed_) if (p.id == id) p.pos = pos; };
        auto results = std::vector<NodeId>{make("Text", 700, 0), make("Text", 700, 300), make("Text", 700, 600)};
        auto inside = [&](NodeId group, auto&& build) { editor.selection_.clear(); editor.openGroup_ = group; frame(5); build(); editor.fitView(); frame(3); editor.selection_.clear(); editor.openGroup_ = 0; frame(5); };
        auto note = [&](const char* text, float x, float y, int w, int h, int color) { const NodeId id = make("Note", x, y); g.find(id)->setName(text); g.find(id)->setNumber(0, w); g.find(id)->setNumber(1, h); g.find(id)->setChoice(0, color); };
        auto group = [&](const char* name, NodeId only, NodeId result) { CHECK(g.connect(word, 0, only, only == 0 ? 0 : g.find(only)->title() == "Concat" ? 1 : 0) && g.connect(only, 0, result, 0)); frame(2); editor.selection_ = {only}; ctrl(ImGuiKey_G); frame(3); const NodeId id = *editor.selection_.begin(); CHECK(g.find(id)->groupRole() == GroupRole::Shell); g.find(id)->setName(name); return id; };
        auto end = [&](NodeId id, GroupRole role) { return endOf(g, editor.placed_, id, role); };
        auto one_input = [&](NodeId id) { int n = 0; for (auto& i : g.find(end(id, GroupRole::Inputs))->inputs()) n += i.visible; CHECK(n == 1); };
        auto wait = [&] { frame(3); for (int i = 0; i < 3000; ++i) { frame(1); bool busy = false; for (auto& [id, n] : g.nodes()) busy = busy || n->busy(); if (!busy) break; } frame(5); };
        auto shown = [&](int i) { return toString(g.find(results[i])->outputValue(0)); };

        // 1: chỉ ghép các vòng. Bật công tắc bằng chuột trong panel.
        const NodeId joined = group("Join all rounds", make("Text", 340, 0), results[0]); Node& out1 = *g.find(end(joined, GroupRole::Outputs)); out1.setChoice(0, 1); out1.setNumber(0, 5); frame(40);
        CHECK(!out1.toggles()[0].on); for (float y = 60; y < 420 && !out1.toggles()[0].on; y += 8) { click(panel()->Pos.x + 25, y); if (popup()) { click(ox + 500, 1000); editor.selection_ = {joined}; frame(40); } } CHECK(out1.toggles()[0].on && out1.choices()[0].selected == 1 && out1.numbers()[0].value == 5); one_input(joined);
        wait(); std::printf("1 [%s] %s\n", shown(0).c_str(), editor.viewOf(editor.placedOf(joined)).message.c_str()); CHECK(shown(0) == "abcabcabcabcabc"); CHECK(panel()->ScrollMax.y == 0);

        // 2 và 3: Concat với Previous Round bên trong
        auto accumulate = [&](const char* name, float y, NodeId result, const char* separator, int rounds, const char* text) {
            const NodeId join = make("Concat", 340, y); g.find(join)->setChoice(1, 1); g.find(join)->setLocal(8, toBytes(separator)); const NodeId id = group(name, join, result);
            inside(id, [&] { const NodeId in = end(id, GroupRole::Inputs), out = end(id, GroupRole::Outputs), prev = make("Previous Round", 0, 0); g.find(prev)->setChoice(0, 1);
                put(in, ImVec2(-340, 160)); put(prev, ImVec2(0, 0)); put(join, ImVec2(340, 0)); put(out, ImVec2(700, 0));
                CHECK(g.connect(prev, 0, join, 0) && g.connect(join, 0, prev, 1)); if (*separator) CHECK(g.connect(in, 0, prev, 0)); note(text, -360, 420, 1300, 170, 1); });
            Node& out = *g.find(end(id, GroupRole::Outputs)); out.setChoice(0, 1); out.setNumber(0, rounds); one_input(id); return id; };
        accumulate("Previous Round", 300, results[1], "", 5, "Previous Round đưa ra kết quả của vòng trước (vòng đầu lấy \"start\", để trống là rỗng).\nConcat nối thêm chuỗi vào sau, rồi đưa kết quả về \"next\" cho vòng sau.");
        accumulate("With separator", 600, results[2], ", ", 4, "Dấu ngăn cách nhập ở \"separator\" của Concat.\n\"start\" là chính chuỗi đó, nên rounds = số lần - 1.");
        note("Lặp một chuỗi N lần: mỗi nhóm chỉ có một input.\nChọn nhóm để đổi số vòng (rounds) trong panel, mở nhóm để xem bên trong.", -40, -140, 1040, 1000, 1);
        editor.selection_.clear(); wait(); std::printf("2 [%s]\n3 [%s]\n", shown(1).c_str(), shown(2).c_str()); CHECK(shown(1) == "abcabcabcabcabc" && shown(2) == "abc, abc, abc, abc, abc");
        // đổi chuỗi thì cả ba tự chạy lại
        g.find(word)->setLocal(0, toBytes("xy")); wait(); CHECK(shown(0) == "xyxyxyxyxy" && shown(1) == "xyxyxyxyxy" && shown(2) == "xy, xy, xy, xy, xy"); g.find(word)->setLocal(0, toBytes("abc")); wait();
        editor.fitView(); frame(3);
        CHECK(editor.saveTo(out_file));
        // mở lại bằng một app khác
        { std::filesystem::create_directories("cfg/interact30/second"); Editor other(builtinNodes(), "cfg/interact30/second/settings.json"); E = &other; frame(3); other.openFrom(out_file); frame(3); for (int i = 0; i < 300; ++i) frame(1); int good = 0; for (auto& [id, n] : other.graph_.nodes()) { CHECK(n->error().empty()); if (n->title() == "Text") { const std::string v = toString(n->outputValue(0)); good += v == "abcabcabcabcabc" || v == "abc, abc, abc, abc, abc"; } } std::printf("reopened: %zu nodes, good %d\n", other.graph_.nodes().size(), good); CHECK(good == 3);
          // không node nào đè lên node khác: click giữa tiêu đề từng node chọn đúng node đó
          std::printf("popup %d drafts %zu zoom %.2f pan %.0f %.0f\n", popup(), other.leftDrafts_.size(), other.zoom_, other.pan_.x, other.pan_.y); const auto all = other.placed_; for (const auto& p : all) { if (p.group != 0 || other.graph_.find(p.id)->title() == "Note") continue; ImGuiWindow* c = ImGui::FindWindowByName("Canvas"); const float z = other.worldScale(); click(c->Pos.x + (other.pan_.x + p.pos.x + 100) * z, c->Pos.y + (other.pan_.y + p.pos.y + 12) * z); if (other.selection_ != std::set<NodeId>{p.id}) std::printf("node %d %s at %.0f %.0f mouse %.0f %.0f sel %zu first %d\n", p.id, other.graph_.find(p.id)->label().c_str(), p.pos.x, p.pos.y, ImGui::GetMousePos().x, ImGui::GetMousePos().y, other.selection_.size(), other.selection_.empty() ? 0 : *other.selection_.begin()); CHECK(other.selection_ == std::set<NodeId>{p.id}); other.selection_.clear(); }
          E = &editor; frame(1); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
