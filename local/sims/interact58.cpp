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
        static float applied = 1.0f; const float wanted = E->interfaceSize(); if (wanted != applied) { applyScale(wanted); applied = wanted; }
        ImGui_ImplNullRender_NewFrame();
        ImGui_ImplNullPlatform_NewFrame();
        ImGui::NewFrame();
        E->frame(applied);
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact58/settings.json");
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
        editor.settings_.size = 100; frame(3);
        // Mọi cỡ: vẽ được node, panel, settings; bấm vào node vẫn trúng.
        const NodeId a = make("Text", 40, 60), b = make("AES Encrypt", 340, 60); g.find(a)->setLocal(0, toBytes("abc")); frame(2); CHECK(g.connect(a, 0, b, 0));
        const ImVec4 text = ImGui::GetStyle().Colors[ImGuiCol_Text];
        for (const int size : interfaceSizes) {
            editor.settings_.size = size; frame(4);
            CHECK(std::fabs(ImGui::GetFontSize() - 13.0f * size / 100) < 1.0f || size != 100); CHECK(ImGui::GetStyle().FontScaleDpi == size / 100.0f && ImGui::GetStyle().Colors[ImGuiCol_Text].x == text.x);
            editor.selection_.clear(); editor.pan_ = ImVec2(0, 0); frame(2); click(at(a).x + 30 * editor.worldScale(), at(a).y + 10 * editor.worldScale()); frame(2); CHECK(editor.selection_ == std::set<NodeId>{a});
            std::printf("%d%%: at %.0f,%.0f pan %.0f,%.0f zoom %.2f sel %zu popup %d hovered %s canvas %.0f\n", size, at(a).x, at(a).y, editor.pan_.x, editor.pan_.y, editor.zoom_, editor.selection_.size(), (int)popup(), ImGui::GetCurrentContext()->HoveredWindow ? ImGui::GetCurrentContext()->HoveredWindow->Name : "-", editor.canvasSize_.x);
            editor.selection_ = {b}; frame(3); editor.selection_.clear();
            editor.settingsPage_ = 2; editor.openSettings_ = true; frame(4); CHECK(popup()); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false); frame(2); CHECK(!popup());
        }
        // Chọn bằng chuột trong Settings, được lưu.
        editor.settings_.size = 100; frame(3); editor.settingsPage_ = 2; editor.openSettings_ = true; frame(4);
        ImGuiWindow* page = nullptr; for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) if (std::string(w->Name).find("/page_") != std::string::npos) page = w; CHECK(page != nullptr);
        for (float y = page->Pos.y + 20; y < page->Pos.y + 90 && ImGui::GetCurrentContext()->OpenPopupStack.Size == 1; y += 6) click(page->Pos.x + 40, y);
        CHECK(ImGui::GetCurrentContext()->OpenPopupStack.Size == 2);
        ImGuiWindow* list = ImGui::GetCurrentContext()->OpenPopupStack.back().Window; click(list->Pos.x + 20, list->Pos.y + list->Size.y - 30); frame(4);
        std::printf("size %d\n", editor.settings_.size); CHECK(editor.settings_.size > 100 && loadSettings("cfg/interact58/settings.json").size == editor.settings_.size && popup());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
