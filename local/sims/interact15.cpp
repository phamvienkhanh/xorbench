#include <cstring>
#include <fstream>
#include <iterator>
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
#define private public
#include "project/history.h"
#undef private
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact15/settings.json");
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


        const std::string dir = "cfg/", file = dir + "wires.json", other = dir + "other.json";
        auto stored = [&] { return loadSettings(editor.settingsFile_); };
        auto prompt = [&]() -> ImGuiWindow* { auto* w = ImGui::FindWindowByName("Project"); return w && w->Active ? w : nullptr; };
        auto answer = [&](int i) { auto* w = prompt(); CHECK(w); if (w) click(w->Pos.x + 60 + 148 * i, w->Pos.y + w->Size.y - 26); frame(3); };
        auto ctrl = [&](ImGuiKey k, bool shift = false) { auto& io = ImGui::GetIO(); io.AddKeyEvent(ImGuiMod_Ctrl, true); if (shift) io.AddKeyEvent(ImGuiMod_Shift, true); io.AddKeyEvent(k, true); frame(2); io.AddKeyEvent(k, false); io.AddKeyEvent(ImGuiMod_Shift, false); io.AddKeyEvent(ImGuiMod_Ctrl, false); frame(2); };
        auto load = [&](const std::string& f) { std::ifstream in(f); return importProject(std::string(std::istreambuf_iterator<char>(in), {}), builtinNodes()); };
        CHECK(editor.windowTitle() == "Untitled - XorBench" && !editor.modified_);
        editor.settings_ = {FlowMode::Always, true, WireStyle::Stepped}; editor.addNode(3, ImVec2(100, 100)); editor.selection_.clear(); frame(3);
        CHECK(editor.modified_ && editor.windowTitle() == "\xE2\x97\x8F Untitled - XorBench");
        editor.saveTo(file); frame(3); CHECK(!editor.modified_ && editor.windowTitle() == "wires - XorBench");
        // pan, zoom, chọn node, đổi settings: không phải chỉnh sửa
        editor.setZoom(1.5f, ImVec2(0, 0)); editor.pan_ = ImVec2(3, 4); editor.selection_ = {1}; editor.settings_.showFps = false; frame(3); CHECK(!editor.modified_); editor.setZoom(1, ImVec2(0, 0)); editor.pan_ = ImVec2(0, 0); editor.selection_.clear(); frame(3);
        // Ctrl+S khi đang gõ text: chữ đang gõ được lưu, ô vẫn giữ focus
        click(ox + 160, 177); type("hello"); CHECK(editor.modified_); ctrl(ImGuiKey_S); CHECK(!editor.modified_ && editor.textEdit_ == 1 && ImGui::GetIO().WantTextInput);
        CHECK(load(file).graph.nodes().begin()->second->inputs()[0].local == toBytes("hello")); type("!"); CHECK(editor.modified_);
        ctrl(ImGuiKey_S); click(ox + 1000, 900); CHECK(!editor.modified_);
        // Ctrl+S khi đang gõ đường dẫn trong panel, chưa bấm Enter
        editor.addNode(0, ImVec2(100, 500)); frame(4); const int rd = editor.placed_.back().id; bool typing = false;
        for (float y = 60; y < 340 && !typing; y += 4) { move(1650, y); if (ImGui::GetMouseCursor() != ImGuiMouseCursor_TextInput) continue; click(1650, y); typing = ImGui::GetIO().WantTextInput; } CHECK(typing); type("/no/x"); CHECK(g.find(rd)->inputs()[0].local.empty());
        ctrl(ImGuiKey_S); CHECK(toString(g.find(rd)->inputs()[0].local) == "/no/x" && !editor.modified_); CHECK(load(file).graph.links().empty() && load(file).nodes.size() == 2);
        // undo về trước lần lưu thì chưa lưu, redo thì lại đã lưu
        click(ox + 1000, 900); ctrl(ImGuiKey_Z); CHECK(editor.modified_); ctrl(ImGuiKey_Y); CHECK(!editor.modified_);
        // đóng app: hỏi, Cancel thì ở lại, Save thì lưu rồi đóng
        click(ox + 1000, 900); g.find(1)->setLocal(0, toBytes("new")); frame(2); editor.requestClose(); frame(3); CHECK(!editor.closed() && prompt());
        answer(2); CHECK(!editor.closed() && !popup() && !editor.pending_); editor.requestClose(); frame(3); key(ImGuiKey_Escape); frame(3); CHECK(!editor.closed() && !popup());
        editor.requestClose(); frame(3); answer(0); CHECK(editor.closed() && load(file).graph.nodes().begin()->second->inputs()[0].local == toBytes("new")); editor.closed_ = false;
        // lưu không được: ở lại, không mất gì
        g.find(1)->setLocal(0, toBytes("x")); editor.projectFile_ = "/no/such/p.json"; frame(2); editor.requestClose(); frame(3); answer(0); CHECK(!editor.closed() && !editor.pending_ && editor.modified_ && editor.noticeFailed_); editor.projectFile_ = file;
        // New: hỏi, Don't save; sau đó là project trống chưa có tên
        ctrl(ImGuiKey_N); CHECK(prompt()); answer(1); CHECK(g.nodes().empty() && editor.projectFile_.empty() && !editor.modified_ && !editor.history_.canUndo() && toBytes("new") == load(file).graph.nodes().begin()->second->inputs()[0].local);
        ctrl(ImGuiKey_N); CHECK(!popup());  // không có gì chưa lưu: không hỏi
        // menu từ footbar
        click(80, 1080 - 14); CHECK(popup()); { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; CHECK(w->Pos.y + w->Size.y <= 1053 && w->Pos.y > 800); editor.addNode(2, ImVec2(50, 50)); click(w->Pos.x + 20, w->Pos.y + 14); } frame(4); CHECK(prompt()); answer(1); CHECK(g.nodes().empty());
        // settings dây khác: hỏi, mặc định không dùng; chọn dùng thì áp dụng và lưu
        editor.settings_ = {FlowMode::Off, false, WireStyle::Straight}; saveSettings(editor.settingsFile_, editor.settings_);
        editor.openFrom(file); frame(4); CHECK(prompt() && !editor.importWires_ && g.nodes().empty()); answer(0);
        CHECK(g.nodes().size() == 2 && editor.projectFile_ == file && editor.settings_.wire == WireStyle::Straight && !editor.modified_);
        g.find(1)->setLocal(0, toBytes("y")); editor.openFrom(file); frame(4); { auto* w = prompt(); CHECK(w); if (w) click(w->Pos.x + 24, w->Pos.y + w->Size.y - 26 - 22 - ImGui::GetStyle().ItemSpacing.y * 2 - 8); } CHECK(editor.importWires_); answer(1);
        CHECK(!editor.pending_ && editor.settings_.wire == WireStyle::Stepped && stored().wire == WireStyle::Stepped && stored().flow == FlowMode::Always && !stored().showFps && toString(g.find(1)->inputs()[0].local) == "new");
        editor.openFrom(file); CHECK(!editor.pending_); frame(3); CHECK(!popup());
        CHECK(!editor.openFile_ && !editor.saveFile_);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
