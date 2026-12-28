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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact86/settings.json");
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
        const std::string first = "Meet me at the old bridge before noon, and bring the map.", second = "The password for tonight is swordfish, tell nobody else!!";
        Bytes both = toBytes(first); for (size_t i = 0; i < both.size(); ++i) both[i] ^= uint8_t(second[i]);
        const NodeId id = make("Crib Drag", 40, 40); g.find(id)->setLocal(0, both); g.find(id)->setLocal(1, toBytes(" password ")); editor.selection_ = {id}; frame(30);
        const auto press = [&](const char* child, const char* label) {
            for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) {
                if (!w->WasActive || std::string(w->Name).find(child) == std::string::npos) continue;
                const ImGuiID want = w->GetID(label);
                for (float y = w->Pos.y + 4; y < w->Pos.y + w->Size.y; y += 6) { frame(1); move(w->Pos.x + 60, y); if (ImGui::GetCurrentContext()->HoveredId == want) { down(); up(); frame(3); return true; } }
            }
            return false; };
        const auto text = [&](int i) { frame(3); return toString(g.find(id)->outputValue(3 + i)); };
        const auto steps = editor.history_.size();
        // Nút trong panel nằm trong PushID(id).
        { ImGuiWindow* w = ImGui::FindWindowByName("Properties"); const ImGuiID want = ImGui::GetIDWithSeed("Read both texts...", nullptr, w->GetID(id)); for (float y = w->Pos.y + 4; y < w->Pos.y + w->Size.y; y += 6) { frame(1); move(w->Pos.x + 60, y); if (ImGui::GetCurrentContext()->HoveredId == want) { down(); up(); break; } } } frame(5); CHECK(editor.viewer_ && editor.viewer_->kind == Editor::ViewerKind::Crib);
        // Chọn chỗ khớp tốt nhất rồi giữ lại trong text 2.
        CHECK(!editor.crib_.hits.at.empty() && editor.crib_.hits.at[0] == 3);
        ImGuiWindow* places = nullptr; for (auto* w : ImGui::GetCurrentContext()->Windows) if (w->WasActive && std::strstr(w->Name, "places")) places = w; CHECK(places != nullptr);
        if (places) click(places->Pos.x + 40, places->Pos.y + 16); CHECK(editor.crib_.at == std::size_t(3));
        CHECK(press("guess", "The guess is in text 2"));
        CHECK(text(0).substr(0, 14) == "___" + first.substr(3, 10) + "_" && text(1).substr(3, 10) == " password " && editor.bytes_.caret == 13 && editor.crib_.second);
        // Gõ tiếp vào text 2, đổi sang text 1 bằng Tab, xóa bằng Backspace.
        type("for "); CHECK(text(0).substr(3, 14) == first.substr(3, 14));
        key(ImGuiKey_Tab); CHECK(!editor.crib_.second); type("dgeX"); CHECK(text(0).substr(17, 4) == "dgeX"); key(ImGuiKey_Backspace); CHECK(text(0).substr(17, 4) == "dge_" && editor.bytes_.caret == 20);
        CHECK(ImGui::GetCurrentContext()->ActiveId == 0);
        // Tới cuối: con trỏ đứng ở ký tự cuối, Backspace xóa đúng nó.
        editor.bytes_.caret = both.size() - 1; type("."); CHECK(text(0).back() == '.' && text(1).back() == '!'); key(ImGuiKey_Backspace); CHECK(text(0).back() == '_');
        editor.bytes_.caret = 0; key(ImGuiKey_Backspace); CHECK(editor.bytes_.caret == 0); type("\xc3\xa9"); 
        key(ImGuiKey_UpArrow); key(ImGuiKey_DownArrow); key(ImGuiKey_LeftArrow);
        CHECK(editor.history_.size() == steps); key(ImGuiKey_Escape); frame(5); CHECK(!editor.viewer_ && editor.history_.size() == steps + 1);
        ctrl(ImGuiKey_Z); frame(5); CHECK(g.find(id)->stored().empty());
        ctrl(ImGuiKey_Z, true); frame(5); CHECK(!g.find(id)->stored().empty()); const std::string kept = text(0);
        editor.applyProject(importProject(editor.projectText(), builtinNodes())); frame(5); CHECK(toString(g.nodes().begin()->second->outputValue(3)) == kept);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
