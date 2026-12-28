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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact41/settings.json");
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
        const NodeId text = make("Text", 0, 0), hash = make("Hash", 700, 0), flip = make("Flip Bits", 300, 400), note = make("Note", 0, 500);
        g.find(text)->setLocal(0, toBytes("hello\nworld")); CHECK(g.connect(text, 0, hash, 0)); editor.selection_.clear(); frame(30);
        const auto port = [&](NodeId id, bool input, int i) { const auto l = layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, at(id), editor.worldScale()); return portPos(l, input, i); };
        const auto tooltip = [&] { for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (c->Active && (c->Flags & ImGuiWindowFlags_Tooltip) && !c->Hidden) return true; return false; };
        const ImVec2 a = port(text, false, 0), b = port(hash, true, 0);
        const ImVec2 mid((a.x + b.x) / 2, (a.y + b.y) / 2);
        for (WireStyle w : {WireStyle::Curved, WireStyle::Straight, WireStyle::Angled, WireStyle::Stepped}) { editor.settings_.wire = w; move(mid.x, mid.y); frame(3); CHECK(tooltip()); move(mid.x, mid.y + 60); frame(3); CHECK(!tooltip()); }
        editor.settings_.wire = WireStyle::Curved;
        // Dữ liệu dài, rỗng, bool đều không sao.
        for (const std::string& t : {std::string(), std::string(5000, 'x'), std::string("\xFF\xFE")}) { g.find(text)->setLocal(0, toBytes(t)); move(mid.x, mid.y); frame(4); CHECK(tooltip()); }
        // Kéo node lên giữa dây.
        g.find(text)->setLocal(0, toBytes("hello")); frame(5); const Bytes before = g.find(hash)->outputValue(0);
        const auto grab = [&](NodeId id) { const ImVec2 p = at(id); return ImVec2(p.x + 90, p.y + 10); };
        const auto center = [&](NodeId id) { const auto l = layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, at(id), editor.worldScale()); return ImVec2((l.frame.min.x + l.frame.max.x) / 2, (l.frame.min.y + l.frame.max.y) / 2); };
        const auto dropOn = [&](NodeId id, ImVec2 where) { const ImVec2 from = grab(id), c = center(id); drag(from.x, from.y, from.x + where.x - c.x, from.y + where.y - c.y); frame(5); };
        const ImVec2 old = pos(flip);
        dropOn(flip, mid);
        CHECK(g.links().size() == 2 && g.linkTo(flip, 0) && g.linkTo(flip, 0)->from == text && g.linkTo(hash, 0)->from == flip);
        CHECK(g.find(hash)->outputValue(0) != before);
        ctrl(ImGuiKey_Z); frame(5); CHECK(g.links().size() == 1 && g.linkTo(hash, 0)->from == text && pos(flip).y == old.y && g.find(hash)->outputValue(0) == before);
        // Thả xa dây, thả ghi chú, thả node đã có dây, hoặc chỉ click: không đổi gì.
        dropOn(flip, ImVec2(mid.x, mid.y + 250)); CHECK(g.links().size() == 1);
        dropOn(note, mid); CHECK(g.links().size() == 1);
        const NodeId other = make("Text", 0, 250); CHECK(g.connect(other, 0, flip, 0)); frame(3);
        dropOn(flip, mid); CHECK(g.links().size() == 2 && g.linkTo(hash, 0)->from == text);
        g.disconnect(flip, 0); frame(3); const ImVec2 spot = grab(flip); click(spot.x, spot.y); CHECK(g.links().size() == 1);
        // Thả ghi chú khi con trỏ nằm đúng trên dây.
        { for (auto& p : editor.placed_) if (p.id == note) p.pos = ImVec2(0, 500); frame(3); const ImVec2 from = grab(note), old = pos(note); move(a.x + 16, a.y + 1); frame(3); CHECK(tooltip()); drag(from.x, from.y, a.x + 16, a.y + 1); frame(3); CHECK(pos(note).x != old.x); CHECK(tooltip()); CHECK(g.links().size() == 1 && g.nodes().size() == 5); editor.selection_.clear(); for (auto& p : editor.placed_) if (p.id == note) p.pos = old; frame(3); }
        // Tắt chèn: thả lên dây không đổi gì, dây không sáng, rê chuột vẫn xem được.
        { editor.settings_.insertOnWire = false; const ImVec2 from = pos(flip); for (auto& p : editor.placed_) if (p.id == flip) p.pos = ImVec2(300, 400); frame(3);
          dropOn(flip, mid); CHECK(pos(flip).y != 400); CHECK(g.links().size() == 1 && g.linkTo(hash, 0)->from == text); CHECK(editor.dropped_ == 0);
          for (auto& p : editor.placed_) if (p.id == flip) p.pos = ImVec2(300, 400); editor.selection_.clear(); move(mid.x, mid.y); frame(3); CHECK(tooltip());
          editor.settings_.insertOnWire = true; frame(3); CHECK(g.links().size() == 1); dropOn(flip, mid); CHECK(g.links().size() == 2 && g.linkTo(hash, 0)->from == flip);
          ctrl(ImGuiKey_Z); frame(5); CHECK(g.links().size() == 1); for (auto& p : editor.placed_) if (p.id == flip) p.pos = from; frame(3); }
        // Node nhận số không chèn được vào dây text.
        const NodeId math = make("Math", 300, 600); frame(2); dropOn(math, mid); CHECK(g.links().size() == 1);
        // Cổng logic chưa có kiểu thì theo dây.
        const NodeId gate = make("AND", 600, 600); frame(2); dropOn(gate, mid); CHECK(g.links().size() == 3 - 1 && g.linkTo(hash, 0)->from == gate);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
