#include <chrono>
#include <random>
#include <unistd.h>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact64/settings.json");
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
        const NodeId a = make("Hex", 60, 100); std::mt19937 rng(1);
        // Bản ghi 12 byte: 4 byte đầu đứng yên, còn lại ngẫu nhiên.
        Bytes records; for (int i = 0; i < 1000; ++i) for (int j = 0; j < 12; ++j) records.push_back(j < 4 ? std::uint8_t(0xA0 + j) : std::uint8_t(rng()));
        const auto active = [&](const char* name) { for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) if (std::strstr(w->Name, name) && w->WasActive) return w; return (ImGuiWindow*)nullptr; };
        const auto open = [&](Editor::BytesPage p) { editor.openViewer({Editor::ViewerKind::Bytes, a, false, 0}, p); frame(5); };
        g.find(a)->setLocal(0, records); frame(5); open(Editor::BytesPage::Columns);
        CHECK(active("/still_") != nullptr && editor.bytes_.columns.size() == 16);
        editor.bytes_.columnWidth = 12; frame(3); CHECK(editor.bytes_.columns.size() == 12 && editor.bytes_.columns[3].distinct == 1 && editor.bytes_.columns[4].distinct > 200);
        // Click vào giữa biểu đồ: tới một byte của bản ghi đầu tiên.
        ImGuiWindow* still = active("/still_"); const float x = still->Pos.x + still->Size.x * 0.52f, y = still->Pos.y - 120;
        click(x, y); frame(3); std::printf("caret %zu\n", editor.bytes_.caret); CHECK(editor.bytes_.caret >= 5 && editor.bytes_.caret <= 6 && active("/still_") == nullptr);
        // Mọi độ dài, dữ liệu ngắn và dữ liệu lớn.
        for (std::size_t size : {std::size_t(1), std::size_t(5), std::size_t(300), std::size_t(6) << 20}) {
            Bytes data(size); for (auto& b : data) b = std::uint8_t(rng()); editor.viewer_.reset(); frame(3); g.find(a)->setLocal(0, data); frame(5); open(Editor::BytesPage::Columns);
            for (int width : {1, 2, 255, 4096}) { editor.bytes_.columnWidth = width; const auto t0 = std::chrono::steady_clock::now(); frame(1); const auto t1 = std::chrono::steady_clock::now(); frame(1);
                std::printf("%zu bytes, length %d: first %.1f ms, then %.1f ms\n", size, width, std::chrono::duration<double, std::milli>(t1 - t0).count(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count());
                CHECK(editor.bytes_.columns.size() == std::min(size, std::size_t(width))); } }
        // Từ biểu đồ khoảng cách của Statistics.
        editor.viewer_.reset(); frame(3); g.find(a)->setLocal(0, records); frame(5); open(Editor::BytesPage::Statistics); for (int i = 0; i < 200 && !editor.bytes_.statistics; ++i) { frame(1); usleep(1000); } frame(3);
        ImGuiWindow* top = ImGui::FindWindowByName("###Viewer"); click(top->Pos.x + top->Size.x * 0.5f, top->Pos.y + top->Size.y * 0.8f); frame(3);
        std::printf("length %d\n", editor.bytes_.columnWidth); CHECK(editor.bytes_.columnWidth > 100 && active("/still_") != nullptr);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
