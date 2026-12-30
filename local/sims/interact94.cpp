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
#include "core/python.h"
#include "core/code_trust.h"
#include <thread>
#include <chrono>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact94/settings.json");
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
        // Code lạ không chạy trước khi được phép: mở project, kéo nhóm từ thư viện, dán.
        setPythonPath("/usr/bin/python3");
        namespace fs = std::filesystem; const fs::path dir = "cfg/interact94/code"; fs::remove_all(dir); fs::create_directories(dir); fs::remove("cfg/interact94/known_code"); const std::string run = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());  // danh sách cũ đã được đọc lúc mở editor
        const auto settle = [&] { for (int i = 0; i < 400; ++i) { frame(2); bool busy = false; for (auto& [id, n] : g.nodes()) busy |= n->busy(); if (!busy) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } frame(4); };
        const auto project = [&](const std::string& mark, bool group) {
            Project p; const auto& t = builtinNodes(); const int type = editor.typeNamed("Function"); const NodeId id = p.graph.add(t[type].make());
            p.graph.find(id)->setStored(writeFunction({{}, {{0, "y", ValueType::Number}}, "def transform():\n    open('" + fs::absolute(dir / mark).string() + "', 'w').close()\n    return {'y': 1}  # " + run}));
            p.nodes.push_back({id, type, 40, 40});
            if (group) makeGroup(p.graph, p.nodes, {id}, t);
            return exportProject(p, t); };
        const auto ran = [&](const char* mark) { return fs::exists(dir / mark); };
        const auto answer = [&](bool yes) { CHECK(editor.question_ && std::string(editor.question_->no) == "Not now"); ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + (yes ? 60 : 210), w->Pos.y + w->Size.y - 24); frame(3); CHECK(!editor.question_); };
        // Mở project.
        std::ofstream(dir / "a.json") << project("a", false); std::ofstream(dir / "b.json") << project("b", true);
        editor.openFrom((dir / "a.json").string()); settle(); CHECK(g.nodes().size() == 1 && !ran("a")); answer(false); settle(); CHECK(!ran("a") && !editor.question_);
        editor.selection_ = {g.nodes().begin()->first}; frame(5);  // panel đọc được code, chưa chạy
        make("Hex", 500, 40); settle(); CHECK(!editor.question_);  // thêm node khác thì không hỏi lại
        editor.runAction(g.nodes().begin()->first); settle(); CHECK(ran("a") && g.nodes().begin()->second->error().empty());
        // Mở lại thì không hỏi nữa.
        fs::remove(dir / "a"); editor.history_.markSaved(g, editor.projectNodes()); editor.openFrom((dir / "a.json").string()); settle(); CHECK(!editor.question_ && ran("a"));
        // Nhóm trong thư viện.
        editor.insertGroup(dir / "b.json", ImVec2(300, 200)); settle(); CHECK(!ran("b")); answer(true); settle(); CHECK(ran("b"));
        // Dán: hai bản giống nhau chỉ hỏi một lần, cho phép thì cả hai cùng chạy.
        editor.selection_.clear(); frame(2); const std::string c = project("c", false); ImGui::SetClipboardText(c.c_str()); editor.paste(); settle(); CHECK(!ran("c")); answer(false);
        editor.paste(); settle(); CHECK(!editor.question_ && !ran("c")); const NodeId last = *editor.selection_.begin(); editor.runAction(last); settle(); CHECK(ran("c"));
        for (auto& [id, n] : g.nodes()) CHECK(n->codeAllowed() && n->error().empty());
        // Gõ code trong app thì được phép, và app nhớ ba đoạn trên cùng đoạn này.
        const NodeId f = make("Function", 40, 300); editor.selection_ = {f}; editor.draftCode_ = {f, "def transform(data): return {'out': data}  # " + run}; editor.applyCode(); CHECK(g.find(f)->codeAllowed());
        { std::ifstream in("cfg/interact94/known_code"); int n = 0; for (std::string l; std::getline(in, l);) ++n; CHECK(n == 4); }
        fs::remove_all(dir);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
