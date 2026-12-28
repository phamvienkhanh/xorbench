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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact31/settings.json");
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
        // Dò PIN 4 số từ SHA-256 của nó: dựng nhóm, chọn "stop when" bằng chuột, lưu thành project mẫu.
        frame(5); auto panel = [&] { return ImGui::FindWindowByName("Properties"); };
        auto put = [&](NodeId id, float x, float y) { for (auto& p : editor.placed_) if (p.id == id) p.pos = ImVec2(x, y); };
        auto note = [&](const char* text, float x, float y, int w, int h, int color) { const NodeId id = make("Note", x, y); g.find(id)->setName(text); g.find(id)->setNumber(0, w); g.find(id)->setNumber(1, h); g.find(id)->setChoice(0, color); };
        const NodeId secret = make("Text", 0, 0), sha = make("Hash", 300, 0), count = make("Round Number", 0, 300), digits = make("Number to Text", 300, 300), hash = make("Hash", 600, 300), compare = make("Compare", 900, 300), pin = make("Text", 1000, 0);
        g.find(secret)->setLocal(0, toBytes("0427")); g.find(digits)->setLocal(1, toBytes("4"));
        CHECK(g.connect(secret, 0, sha, 0) && g.connect(count, 0, digits, 0) && g.connect(digits, 0, hash, 0) && g.connect(hash, 0, compare, 0) && g.connect(sha, 0, compare, 1) && g.connect(digits, 0, pin, 0)); frame(3);
        editor.selection_ = {count, digits, hash, compare}; ctrl(ImGuiKey_G); frame(3); const NodeId group = *editor.selection_.begin(); g.find(group)->setName("Find the PIN");
        const NodeId inId = endOf(g, editor.placed_, group, GroupRole::Inputs), outId = endOf(g, editor.placed_, group, GroupRole::Outputs); Node& in = *g.find(inId); Node& out = *g.find(outId);
        for (int i = 0; i < 16; ++i) if (in.inputs()[i].visible) in.setInputLabel(i, "hash");
        CHECK(addPort(out) && g.connect(compare, 0, outId, 1)); out.setOutputLabel(0, "pin"); out.setOutputLabel(1, "found"); out.setChoice(0, 1); out.setNumber(Rounds, 10000); editor.selection_ = {group}; frame(40);
        auto wait = [&] { frame(3); for (int i = 0; i < 5000 && out.busy(); ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } frame(5); };
        wait(); CHECK(toString(g.find(pin)->outputValue(0)) == "9999");
        // chọn dòng thứ row trong combo của panel làm thỏa changed
        auto pick = [&](float row, auto&& changed) { for (float y = 60; y < 700 && !changed(); y += 8) { const auto rounds = out.choices()[0].selected; click(panel()->Pos.x + 100, y); if (!popup()) continue; ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; if (w && w->Size.y > 40 && w->Size.y < 70) { click(w->Pos.x + 30, w->Pos.y + 10 + ImGui::GetTextLineHeightWithSpacing() * row); frame(3); } else { click(ox + 500, 1000); editor.selection_ = {group}; frame(40); } CHECK(out.choices()[0].selected == rounds); } return changed(); };
        CHECK(pick(1.4f, [&] { return out.numbers()[StopWhen].value == 1; })); wait(); std::printf("pin %.40s, %s\n", toString(g.find(pin)->outputValue(0)).c_str(), out.status().c_str()); CHECK(toString(g.find(pin)->outputValue(0)) == "0427" && out.status() == "Found in round 428 of 10000"); CHECK(panel()->ScrollMax.y == 0);
        editor.undo(); wait(); CHECK(!out.numbers()[StopWhen].value && toString(g.find(pin)->outputValue(0)) == "9999"); editor.redo(); wait(); CHECK(toString(g.find(pin)->outputValue(0)) == "0427");
        // số vòng lấy từ một port mới, chọn cũng bằng chuột
        const NodeId math = make("Math", 0, 600); g.find(math)->setLocal(0, toBytes("50")); g.find(math)->setLocal(1, toBytes("50")); CHECK(addPort(in) && g.connect(math, 0, inId, 1)); editor.selection_ = {group}; frame(40);
        CHECK(pick(1.4f, [&] { return out.numbers()[RoundsFrom].value == 1; })); wait(); CHECK(out.status().starts_with("Ran 100 rounds") && g.find(pin)->inactive() && panel()->ScrollMax.y == 0);
        out.setNumber(RoundsFrom, std::nullopt); editor.selection_ = {math}; key(ImGuiKey_Delete); removePort(in, 1); wait(); CHECK(toString(g.find(pin)->outputValue(0)) == "0427");
        // file mẫu
        editor.selection_.clear(); editor.openGroup_ = group; frame(5); put(count, 0, 0); put(digits, 320, 0); put(hash, 640, 0); put(compare, 960, 0); put(inId, 640, 260); put(outId, 1280, 0);
        note("Mỗi vòng thử một PIN: 0000, 0001, 0002...\nHash của nó trùng với \"hash\" bên ngoài thì \"found\" ra true và nhóm dừng.", -40, 480, 1300, 170, 1); editor.fitView(); frame(3); editor.selection_.clear(); editor.openGroup_ = 0; frame(5);
        put(secret, 0, 0); put(sha, 320, 0); put(group, 640, 0); put(pin, 1000, 0); note("Dò mã PIN 4 số từ SHA-256 của nó.\nĐổi PIN ở Text bên trái, nhóm tự dò lại. Nhóm chỉ thấy hash, không thấy PIN.", -40, -140, 1330, 480, 1); wait(); editor.fitView(); frame(3); editor.selection_.clear();
        CHECK(editor.saveTo(std::filesystem::absolute("find-pin.json").string()));
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
