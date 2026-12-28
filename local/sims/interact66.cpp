#include <unistd.h>
#include <chrono>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact66/settings.json");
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
        const NodeId a = make("Text", 60, 100), enc = make("Encode", 500, 100); g.connect(a, 0, enc, 0); std::string text; for (int i = 0; i < 20000; ++i) text += "line " + std::to_string(i) + (i % 7 ? "\n" : std::string(300, 'x') + "\n"); g.find(a)->setLocal(0, toBytes(text)); editor.selection_ = {enc}; frame(10);
        const auto child = [&](const char* name) -> ImGuiWindow* { for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) if (std::strstr(w->Name, name) && w->WasActive) return w; return nullptr; };
        editor.openViewer({Editor::ViewerKind::Bytes, a, false, 0}, Editor::BytesPage::Text); frame(5); CHECK(child("/text_") != nullptr && editor.bytes_.rows.size() > 20000);
        std::printf("rows %zu\n", editor.bytes_.rows.size());
        ImGuiWindow* w = child("/text_"); const auto t0 = std::chrono::steady_clock::now(); frame(20); std::printf("%.2f ms a frame\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20);
        ImGui::SetScrollY(w, w->ScrollMax.y); frame(3); CHECK(w->ScrollMax.x <= 0); std::printf("scroll max x %.0f y %.0f\n", w->ScrollMax.x, w->ScrollMax.y);
        click(w->Pos.x + 200, w->InnerRect.Max.y - 20); frame(3); std::printf("anchor %zu caret %zu of %zu\n", editor.bytes_.anchor, editor.bytes_.caret, text.size());
        CHECK(child("/text_") == nullptr && editor.bytes_.anchor > text.size() - 400 && editor.bytes_.anchor == editor.bytes_.rows.back().begin && editor.bytes_.caret == text.size() - 2);
        // Mọi loại dữ liệu, cả cửa sổ rất hẹp.
        for (const Bytes& data : {Bytes{10}, Bytes{0}, Bytes(6 << 20, 10), Bytes(6 << 20, 'a'), Bytes(100000, 255)}) { editor.viewer_.reset(); frame(3); g.find(a)->setLocal(0, data); frame(5); editor.openViewer({Editor::ViewerKind::Bytes, a, false, 0}, Editor::BytesPage::Text);
            const auto t1 = std::chrono::steady_clock::now(); frame(3); for (int i = 0; i < 300 && !child("/text_"); ++i) { frame(1); usleep(2000); } std::printf("%zu bytes: %zu rows, %.0f ms\n", data.size(), editor.bytes_.rows.size(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count()); CHECK(child("/text_") != nullptr); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
