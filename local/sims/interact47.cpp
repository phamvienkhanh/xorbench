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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact47/settings.json");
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
        const std::string dir = std::filesystem::absolute("cfg/interact47").string();
        const auto write = [&](const char* name, const std::string& text) { std::ofstream(dir + "/" + name) << text; return dir + "/" + name; };
        const std::string one = write("one.bin", "abc"), two = write("two.txt", "hello");
        const auto count = [&] { return g.nodes().size(); };
        move(700, 400); editor.dropFiles({one}); CHECK(editor.waitTime() == 0); frame(2);
        CHECK(count() == 1 && editor.selection_.size() == 1); const NodeId first = editor.placed_.back().id;
        CHECK(g.find(first)->title() == "Read File" && toString(g.find(first)->outputValue(0)) == "abc" && editor.waitTime() > 0);
        { const ImVec2 p = at(first); CHECK(p.x < 700 && p.x + 200 > 700 && p.y < 400 && p.y + 40 > 400); }
        // Nhiều file: xếp cột, không đè nhau, chọn sẵn; thư mục bị bỏ qua.
        editor.dropFiles({one, dir, two}); frame(2); CHECK(count() == 3 && editor.selection_.size() == 2 && editor.noticeFailed_);
        { const auto& a = editor.placed_[1]; const auto& b = editor.placed_[2]; CHECK(a.pos.x == b.pos.x && b.pos.y > a.pos.y + 60 && toString(g.find(b.id)->outputValue(0)) == "hello"); }
        frame(5); ctrl(ImGuiKey_Z); frame(3); CHECK(count() == 1); 
        // File project: mở; đang có thay đổi thì hỏi trước.
        editor.saveTo(dir + "/p.json"); frame(3); make("Text", 0, 0); frame(3); CHECK(count() == 2);
        editor.dropFiles({dir + "/p.json"}); frame(5); CHECK(editor.pending_ && popup() && count() == 2);
        editor.dropFiles({one}); frame(3); CHECK(count() == 2 && editor.noticeFailed_);  // đang hỏi thì không nhận
        editor.finishPending(); frame(5); CHECK(count() == 1 && !editor.pending_);
        editor.dropFiles({dir + "/p.json", one}); frame(3); CHECK(count() == 3 && !editor.pending_);
        // Project hỏng: báo lỗi, giữ nguyên. File không tồn tại: node báo lỗi.
        editor.dropFiles({write("bad.json", "{\"format\": \"xorbench\"")}); frame(3); CHECK(count() == 3 && editor.noticeFailed_);
        editor.dropFiles({dir + "/none"}); frame(3); CHECK(count() == 4 && !g.find(editor.placed_.back().id)->error().empty());
        editor.dropFiles({}); frame(3); CHECK(count() == 4);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
