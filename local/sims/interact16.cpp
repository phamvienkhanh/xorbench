#include <cstring>
#include <cmath>
#include <set>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact16/settings.json");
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


        auto stored = [&] { return loadSettings(editor.settingsFile_); };
        auto lum = [](ImU32 c) { ImVec4 v = ImGui::ColorConvertU32ToFloat4(c); auto f = [](float x) { return x <= 0.03928f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f); }; return 0.2126f * f(v.x) + 0.7152f * f(v.y) + 0.0722f * f(v.z); };
        auto over = [](ImU32 a, ImU32 b) { ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b); float t = x.w; return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x * t + y.x * (1 - t), x.y * t + y.y * (1 - t), x.z * t + y.z * (1 - t), 1)); };
        auto ratio = [&](ImU32 a, ImU32 b) { float x = lum(a), y = lum(b); return (std::max(x, y) + 0.05f) / (std::min(x, y) + 0.05f); };
        for (const ThemeEntry& e : themes) {
            const Theme t = e.make();
            auto need = [&](const char* what, ImU32 a, ImU32 b, float min) { if (ratio(a, b) < min) { std::printf("LOW %s %s %.2f < %.1f\n", e.name, what, ratio(a, b), min); ++failures; } };
            for (ImU32 bg : {t.nodeBg, t.headerBg, t.panelBg, t.canvasBg, t.previewBg}) { need("title", t.titleText, bg, 4.5f); need("label", t.labelText, bg, 4.5f); }
            for (ImU32 bg : {t.nodeBg, t.panelBg, t.previewBg}) need("preview", t.previewText, bg, 4.5f);
            need("error", t.errorText, over(t.errorBg, t.nodeBg), 4.5f); need("true", t.valueTrue, t.previewBg, 3.0f); need("false", t.valueFalse, t.previewBg, 3.0f);
            for (ImU32 c : {t.portBytes, t.portText, t.portBool, t.portNumber, t.borderSelected}) { need("port/canvas", c, t.canvasBg, 3.0f); need("port/node", c, t.nodeBg, 3.0f); }
            for (std::size_t i = 0; i < t.accents.size(); ++i) { char b[32]; std::snprintf(b, 32, "accent %zu", i); need(b, t.accents[i], t.canvasBg, 3.0f); need("title/header", t.titleText, over(withAlpha(t.accents[i], 60), t.nodeBg), 4.5f); }
        }
        for (int i = 0; i < (int)builtinNodes().size(); ++i) if (!builtinNodes()[i].group.empty()) editor.addNode(i, ImVec2((i % 7) * 220.0f, (i / 7) * 180.0f));
        frame(5);
        click(20, 1080 - 14); CHECK(popup()); editor.settingsPage_ = 1; frame(3);
        ImGuiWindow* w = ImGui::FindWindowByName("Settings"); CHECK(w && w->Active && w->WindowRounding == 10.0f);
        std::set<int> pages;
        for (float y = w->Pos.y + 36; y < w->Pos.y + 170; y += 6) { click(w->Pos.x + 20, y); pages.insert(editor.settingsPage_); }
        CHECK(pages.size() == 4 && popup());
        for (float y = w->Pos.y + 36; y < w->Pos.y + 170 && editor.settingsPage_ != 0; y += 6) click(w->Pos.x + 20, y);
        CHECK(editor.settingsPage_ == 0); frame(3);
        for (ImGuiWindow* c : ImGui::GetCurrentContext()->Windows) if (c->Active && strstr(c->Name, "Settings/page")) CHECK(!c->ScrollbarY && c->ScrollMax.y == 0);
        std::set<int> seen;
        for (float y : {110.0f, 210.0f, 310.0f}) for (float x : {250.0f, 500.0f}) {
            click(w->Pos.x + x, w->Pos.y + y); frame(3); CHECK(popup()); seen.insert((int)editor.settings_.theme);
            const Theme t = themes[(int)editor.settings_.theme].make();
            CHECK(stored().theme == editor.settings_.theme && editor.theme_.canvasBg == t.canvasBg);
            CHECK(ImGui::ColorConvertFloat4ToU32(ImGui::GetStyle().Colors[ImGuiCol_WindowBg]) == t.panelBg && !editor.modified_ == !editor.isModified());
        }
        CHECK(seen.size() == 6);
        // mở lại app: dùng theme đã lưu
        { Editor again(builtinNodes(), editor.settingsFile_); CHECK(again.theme_.canvasBg == editor.theme_.canvasBg && again.settings_.theme == editor.settings_.theme); }
        click(ox + 100, 1000); CHECK(!popup());
        CHECK(!editor.openFile_ && !editor.saveFile_);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
