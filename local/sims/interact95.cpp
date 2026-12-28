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
#include "core/function_examples.h"
#include "project/samples.h"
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact95/settings.json");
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
        // Sửa code bằng editor ngoài, trang Python trong settings, đoạn mẫu, và project mẫu AES.
        setPythonPath("/usr/bin/python3"); namespace fs = std::filesystem; setenv("PATH", "/usr/bin:/bin", 1);
        const auto settle = [&] { for (int i = 0; i < 400; ++i) { frame(2); bool busy = false; for (auto& [id, n] : g.nodes()) busy |= n->busy(); if (!busy) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } frame(4); };
        const NodeId a = make("State", 40, 40), f = make("Function", 400, 40); CHECK(g.connect(a, 0, f, 0)); editor.selection_ = {f}; settle();
        const auto code = [&] { return readFunction(g.find(f)->stored())->code; };
        const auto poll = [&] { std::this_thread::sleep_for(std::chrono::milliseconds(350)); editor.checkOutside(); settle(); };
        g.find(f)->setName("My layer/1"); editor.settings_.editorCommand = "true --any"; editor.editOutside(f); CHECK(editor.outside_.contains(f) && !editor.noticeFailed_);
        const fs::path file = editor.outside_[f].file; CHECK(fs::exists(file) && file.extension() == ".py" && file.filename().string().rfind("My_layer_1-", 0) == 0); frame(5);
        const auto write = [&](const std::string& text) { std::ofstream(file) << text; };
        const std::string first = code(); poll(); CHECK(code() == first);
        write("def transform(s):\n    s[0][0] = 9\n    return {'out': s}\n"); editor.checkOutside(); CHECK(code() == first);  // vừa ghi xong, có thể còn dở
        poll(); CHECK(g.find(f)->error().empty() && g.find(f)->codeAllowed() && stateData(g.find(f)->outputValue(0))[0] == 9);
        // Editor thay file bằng cách đổi tên.
        { const fs::path next = file.string() + "~"; std::ofstream(next) << "def transform(s):\n    s[0][0] = 8\n    return {'out': s}\n"; fs::rename(next, file); } poll(); CHECK(stateData(g.find(f)->outputValue(0))[0] == 8);
        // Undo trong app thì file đổi theo.
        frame(40); ctrl(ImGuiKey_Z); settle(); CHECK(code().find("= 9") != std::string::npos); poll(); { std::ifstream in(file); const std::string now((std::istreambuf_iterator<char>(in)), {}); CHECK(now == code()); }
        fs::remove(file); poll(); CHECK(code().find("= 9") != std::string::npos);  // file bị xóa thì node giữ code
        write("def transform(s):\n    return {'out': s}\n"); poll(); CHECK(code().find("= 9") == std::string::npos);
        editor.stopOutside(f); CHECK(editor.outside_.empty() && !fs::exists(file)); frame(3);
        // Lệnh không có thật: báo lỗi, không để lại file.
        editor.settings_.editorCommand = "no-such-editor -n"; editor.editOutside(f); CHECK(editor.outside_.empty() && editor.noticeFailed_ && editor.notice_.find("no-such-editor") != std::string::npos);
        // Xóa node thì thôi theo dõi.
        editor.settings_.editorCommand = "true"; editor.editOutside(f); const fs::path file2 = editor.outside_[f].file; CHECK(fs::exists(file2)); editor.selection_ = {f}; frame(40); key(ImGuiKey_Delete); frame(3); CHECK(g.find(f) == nullptr); poll(); CHECK(editor.outside_.empty() && !fs::exists(file2));
        // Đoạn mẫu: thay cả port, undo được.
        const NodeId e = make("Function", 400, 300); editor.selection_ = {e}; settle(); const Bytes before = g.find(e)->stored(); frame(40);
        for (const auto& x : functionExamples()) { editor.insertExample(e, x.setup); settle(); CHECK(g.find(e)->codeAllowed() && !g.find(e)->busy()); }
        CHECK(g.find(e)->inputs()[1].visible && g.find(e)->inputs()[1].shownName() == "n"); frame(40); ctrl(ImGuiKey_Z); settle(); CHECK(g.find(e)->stored() != writeFunction(functionExamples().back().setup));
        // Mọi mẫu gõ vào settings và nút Test.
        // Đổi tên port bằng ô nhập: tên sai thì không đổi, tên đúng thì đổi khi rời ô.
        { const NodeId q = make("Function", 40, 500); editor.selection_ = {q}; settle(); ImGuiWindow* pw = ImGui::FindWindowByName("Properties"); const int slot = 0; ImGuiID box = ImHashData(&q, sizeof q, pw->ID); box = ImHashStr("in", 0, box); box = ImHashData(&slot, sizeof slot, box); box = ImHashStr("##name", 0, box);
          const auto rename = [&](const char* text) { ImGui::ActivateItemByID(box); frame(4); CHECK(ImGui::GetActiveID() == box); ctrl(ImGuiKey_A); type(text); frame(2); key(ImGuiKey_Enter); frame(3); };
          rename("2bad"); CHECK(g.find(q)->inputs()[0].shownName() == "s"); rename("for"); CHECK(g.find(q)->inputs()[0].shownName() == "s"); rename("block"); CHECK(g.find(q)->inputs()[0].shownName() == "block" && !editor.draftName_);
          CHECK(g.connect(a, 0, q, 0)); settle(); CHECK(g.find(q)->error().find("block") != std::string::npos); }
        editor.selection_.clear(); editor.settingsPage_ = 3; editor.openSettings_ = true; frame(5); CHECK(ImGui::IsPopupOpen("Settings", ImGuiPopupFlags_AnyPopupId));
        { ImGuiWindow* page = nullptr; for (auto* w : ImGui::GetCurrentContext()->Windows) if (w->Active && std::string(w->Name).find("/page_") != std::string::npos) page = w; CHECK(page != nullptr);
          if (page) { float y = 0; for (y = page->Pos.y + 60; y < page->Pos.y + 200 && !editor.pythonTest_.valid() && editor.pythonTested_.empty(); y += 12) click(page->Pos.x + 50, y); } }
        for (int i = 0; i < 300 && editor.pythonTested_.empty(); ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(5)); } std::printf("%s\n", editor.pythonTested_.c_str()); CHECK(editor.pythonTested_.rfind("Works: Python 3.", 0) == 0);
        key(ImGuiKey_Escape); frame(3);
        // Project mẫu AES: không hỏi, mọi node chạy được, nhóm và bên trong vẽ được.
        editor.settings_.pythonPath = "/usr/bin/python3"; editor.storeSettings(); { const Settings again = loadSettings("cfg/interact95/settings.json"); CHECK(again.pythonPath == "/usr/bin/python3" && again.editorCommand == "true"); }
        editor.history_.markSaved(g, editor.projectNodes()); editor.modified_ = false;
        for (int i = 0; i < (int)samples().size(); ++i) if (samples()[i].name == "Build AES from its layers") { editor.applyProject(openSample(samples()[i], builtinNodes())); }
        settle(); CHECK(!editor.question_ && editor.failingNodes().empty()); bool same = false; for (auto& [id, n] : g.nodes()) same = same || (n->title() == "Compare" && n->outputValue(0) == boolBytes(true)); CHECK(same);
        for (auto& q : std::vector(editor.placed_)) { if (g.find(q.id)->groupRole() == GroupRole::Shell) { editor.showGroup(q.id); frame(5); } } for (auto& q : std::vector(editor.placed_)) if (editor.shown(q)) { editor.selection_ = {q.id}; frame(3); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
