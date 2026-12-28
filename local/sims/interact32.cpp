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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact32/settings.json");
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
        // Dò mật khẩu theo danh sách: chọn "Each line" bằng chuột, lưu thành project mẫu.
        frame(5); auto panel = [&] { return ImGui::FindWindowByName("Properties"); };
        auto put = [&](NodeId id, float x, float y) { for (auto& p : editor.placed_) if (p.id == id) p.pos = ImVec2(x, y); };
        auto note = [&](const char* text, float x, float y, int w, int h, int color) { const NodeId id = make("Note", x, y); g.find(id)->setName(text); g.find(id)->setNumber(0, w); g.find(id)->setNumber(1, h); g.find(id)->setChoice(0, color); };
        const NodeId list = make("Text", 0, 0), secret = make("Text", 0, 300), sha = make("Hash", 300, 300), word = make("Text", 300, 0), hash = make("Hash", 600, 0), compare = make("Compare", 900, 0), found = make("Text", 1200, 0);
        g.find(list)->setLocal(0, toBytes("123456\npassword\nqwerty\nletmein\ndragon\nmonkey\nxorbench\nsunshine")); g.find(secret)->setLocal(0, toBytes("xorbench"));
        CHECK(g.connect(list, 0, word, 0) && g.connect(word, 0, hash, 0) && g.connect(hash, 0, compare, 0) && g.connect(secret, 0, sha, 0) && g.connect(sha, 0, compare, 1) && g.connect(word, 0, found, 0)); frame(3);
        editor.selection_ = {word, hash, compare}; ctrl(ImGuiKey_G); frame(3); const NodeId group = *editor.selection_.begin(); g.find(group)->setName("Try each password");
        const NodeId inId = endOf(g, editor.placed_, group, GroupRole::Inputs), outId = endOf(g, editor.placed_, group, GroupRole::Outputs); Node& in = *g.find(inId); Node& out = *g.find(outId);
        for (int i = 0; i < 16; ++i) if (in.inputs()[i].visible) in.setInputLabel(i, g.linkTo(inId, i)->from == list ? "passwords" : "hash");
        CHECK(addPort(out) && g.connect(compare, 0, outId, 1)); out.setOutputLabel(0, "password"); out.setOutputLabel(1, "found"); editor.selection_ = {group}; frame(40);
        auto wait = [&] { frame(3); for (int i = 0; i < 5000 && out.busy(); ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } frame(5); };
        for (float y = 60; y < 300 && out.choices()[0].selected == 0; y += 8) { click(panel()->Pos.x + 100, y); if (popup()) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + 10 + ImGui::GetTextLineHeightWithSpacing() * 3.4f); frame(3); } } CHECK(out.choices()[0].selected == 3);
        wait(); CHECK(g.find(found)->outputValue(0) == g.find(list)->outputValue(0) && out.status() == "Ran 8 rounds" && panel()->ScrollMax.y == 0);
        out.setNumber(StopWhen, 1); out.setToggle(2, false); wait(); std::printf("%s, %s\n", toString(g.find(found)->outputValue(0)).c_str(), out.status().c_str()); CHECK(toString(g.find(found)->outputValue(0)) == "xorbench" && out.status() == "Found in round 7 of 8");
        editor.selection_.clear(); editor.openGroup_ = group; frame(5); put(inId, 0, 0); put(word, 320, 0); put(hash, 640, 0); put(compare, 960, 0); put(outId, 1280, 0);
        note("Mỗi vòng nhận một dòng của \"passwords\".\nHash của nó trùng với \"hash\" thì \"found\" ra true và nhóm dừng.", -40, 330, 1300, 170, 1); editor.fitView(); frame(3); editor.selection_.clear(); editor.openGroup_ = 0; frame(5);
        put(list, 0, 0); put(secret, 0, 260); put(sha, 320, 260); put(group, 660, 0); put(found, 1000, 0); note("Dò mật khẩu theo danh sách.\nDanh sách ở Text phía trên, mỗi dòng một từ. Đổi mật khẩu ở Text phía dưới, nhóm chỉ thấy hash của nó.", -40, -140, 1330, 680, 1); wait(); editor.fitView(); frame(3); editor.selection_.clear();
        CHECK(editor.saveTo(std::filesystem::absolute("find-password.json").string()));
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
