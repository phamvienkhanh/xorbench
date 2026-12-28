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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact78/settings.json");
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
        const Bytes der = *parseHex("302e020100300506032b657004220420e174e9fb7f9a05a03836c16742dfe0ebbeaaf331d0931f61bdd785592032a720");
        const NodeId hex = make("Hex", 0, 100); g.find(hex)->setLocal(0, der); frame(3);
        const auto open = [&](NodeId id) { editor.openViewer({Editor::ViewerKind::Bytes, id, false, 0}, Editor::BytesPage::Structure); frame(5); };
        const auto row = [&](int i) { ImGuiWindow* t = nullptr; for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) if (w->WasActive && std::string(w->Name).find("elements") != std::string::npos) t = w;
            CHECK(t); if (t) click(t->Pos.x + 200, t->Pos.y + (i + 1.5f) * (ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2)); frame(3); };
        open(hex); CHECK(editor.bytes_.tree.items.size() == 6 && !editor.bytes_.treeInPem);
        row(5); CHECK(editor.bytes_.anchor == 16 && editor.bytes_.caret == 47 && !editor.bytes_.page);
        CHECK(editor.viewer_.has_value());
        // Dữ liệu đổi trong lúc đang xem.
        editor.bytes_.page = Editor::BytesPage::Structure; frame(3); g.find(hex)->setLocal(0, toBytes("hello")); frame(3); CHECK(editor.bytes_.tree.items.empty());
        g.find(hex)->setLocal(0, Bytes(der.begin(), der.end() - 3)); frame(3); CHECK(editor.bytes_.tree.items.size() == 5 && !editor.bytes_.tree.error.empty());
        editor.viewer_.reset(); frame(3);
        const NodeId text = make("Text", 0, 300); g.find(text)->setLocal(0, toBytes("-----BEGIN PRIVATE 302e020100300506032b657004220420e174e9fb7f9a05a03836c16742dfe0ebbeaaf331d0931f61bdd785592032a720-----\n" + copyText(der, CopyFormat::Base64) + "\n-----END PRIVATE 302e020100300506032b657004220420e174e9fb7f9a05a03836c16742dfe0ebbeaaf331d0931f61bdd785592032a720-----\n")); frame(3);
        open(text); CHECK(editor.bytes_.tree.items.size() == 6 && editor.bytes_.treeInPem); row(5); CHECK(editor.bytes_.anchor == 0 && editor.bytes_.caret == 0);
        // Rất nhiều phần tử: chỉ vẽ phần thấy được.
        editor.viewer_.reset(); frame(3); Bytes many; for (int i = 0; i < 30000; ++i) many.insert(many.end(), {5, 0}); g.find(hex)->setLocal(0, many); frame(3); open(hex);
        CHECK(editor.bytes_.tree.items.size() == maxDerItems && !editor.bytes_.tree.error.empty());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
