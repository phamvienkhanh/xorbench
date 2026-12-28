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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact50/settings.json");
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
        const NodeId text = make("Text", 100, 100), hash = make("AES Encrypt", 500, 300), note = make("Note", 100, 600), wide = make("Text", 700, 600); editor.selection_.clear(); frame(30);
        const auto lay = [&](NodeId id) { return layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, at(id), editor.worldScale()); };
        // Thả ở (x, y) theo tọa độ world của góc node.
        const auto dropAt = [&](NodeId id, float x, float y) { editor.selection_.clear(); frame(3); const float z = editor.worldScale(); const ImVec2 p = at(id), q = pos(id); const float gx = p.x + 90 * z, gy = p.y + 10 * z; drag(gx, gy, gx + (x - q.x) * z, gy + (y - q.y) * z); frame(3); };
        dropAt(hash, 500, 104); CHECK(pos(hash).y == 100 && pos(hash).x == 500 && editor.guides_.empty());  // mép trên
        dropAt(hash, 500, 115); CHECK(pos(hash).y == 115);
        dropAt(hash, 96, 340); CHECK(pos(hash).x == 100 && pos(hash).y == 340);  // mép trái
        // Dây thẳng được ưu tiên hơn mép trên.
        CHECK(g.connect(text, 0, hash, 1)); frame(3);
        const float out = portPos(lay(text), false, 0).y - at(text).y, in = portPos(lay(hash), true, 1).y - at(hash).y; const float level = 100 + out - in; std::printf("level %.1f\n", level);
        dropAt(hash, 500, level + 4); CHECK(std::abs(portPos(lay(text), false, 0).y - portPos(lay(hash), true, 1).y) < 0.01f);
        for (float zoom : {0.5f, 1.6f}) { editor.setZoom(zoom, ImVec2(0, 0)); frame(3); dropAt(hash, 420 + 40 * zoom, level + 3 / zoom); std::printf("zoom %.2f: %.2f, wanted %.2f\n", zoom, pos(hash).y, level); CHECK(std::abs(portPos(lay(text), false, 0).y - portPos(lay(hash), true, 1).y) < 0.01f); }
        editor.setZoom(1.0f, ImVec2(0, 0)); frame(3);
        // Trong lúc kéo có đường chỉ, thả ra thì hết.
        { editor.selection_.clear(); dropAt(hash, 500, 300); editor.selection_.clear(); frame(30); const ImVec2 p = at(hash); move(p.x + 90, p.y + 10); down(); move(p.x + 90, p.y + 10 - (300 - level) + 2); CHECK(!editor.guides_.empty()); frame(5); CHECK(std::abs(pos(hash).y - level) < 0.01f); up(); frame(2); CHECK(editor.guides_.empty()); }
        // Click không kéo: đứng yên dù đang gần thẳng hàng.
        for (auto& p : editor.placed_) if (p.id == hash) p.pos.y = level + 3; frame(3); { const ImVec2 p = at(hash); click(p.x + 90, p.y + 10); } CHECK(pos(hash).y == level + 3);
        // Kéo nhiều node: giữ khoảng cách. Ghi chú không hút.
        editor.selection_ = {hash, wide}; frame(30); { const ImVec2 d(pos(wide).x - pos(hash).x, pos(wide).y - pos(hash).y); const ImVec2 p = at(hash); drag(p.x + 90, p.y + 10, p.x + 90, p.y + 9 + 60); drag(at(hash).x + 90, at(hash).y + 10, p.x + 90, p.y + 10); CHECK(std::abs(pos(hash).y - level) < 0.01f && std::abs(pos(wide).y - pos(hash).y - d.y) < 0.01f && std::abs(pos(wide).x - pos(hash).x - d.x) < 0.01f); }
        dropAt(note, 104, 603); CHECK(pos(note).x == 104 && pos(note).y == 603);
        // Mép phải của node rộng.
        for (auto& p : editor.placed_) if (p.id == wide) { p.shape.width = 400; p.pos = ImVec2(100, 400); } editor.selection_.clear(); frame(3); { const float right = 500 - editor.theme_.nodeWidth; dropAt(hash, right + 4, 250); CHECK(pos(hash).x == right); }
        // Tắt thì thôi.
        editor.settings_.snapNodes = false; dropAt(hash, 500, level + 4); CHECK(std::abs(pos(hash).y - level - 4) < 0.01f);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
