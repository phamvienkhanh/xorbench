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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact33/settings.json");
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
        // Mở nhóm đang lặp và chọn vòng để xem bằng chuột và bàn phím, trên file mẫu dò PIN.
        const std::string file = std::filesystem::canonical("../../../../../local/examples/find-pin.json").string(); editor.openFrom(file); frame(5);
        NodeId group = 0, hash = 0, pin = 0; for (auto& p : editor.placed_) { if (g.find(p.id)->groupRole() == GroupRole::Shell) group = p.id; if (p.group != 0 && g.find(p.id)->title() == "Hash") hash = p.id; if (p.group == 0 && g.find(p.id)->title() == "Text" && !g.find(p.id)->inputs().empty() && g.linkTo(p.id, 0)) pin = p.id; }
        CHECK(group && hash && pin); auto& out = static_cast<GroupEndNode&>(*g.find(endOf(g, editor.placed_, group, GroupRole::Outputs)));
        auto wait = [&] { frame(3); for (int i = 0; i < 5000 && out.busy(); ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } frame(5); };
        auto inside = [&] { return toString(g.find(hash)->inputValue(0)); }; wait(); CHECK(out.viewable() == 428 && !editor.isModified());
        const float narrow = editor.groupPathSize_.x; editor.openGroup_ = group; editor.selection_.clear(); frame(30); CHECK(editor.groupPathSize_.x > narrow + 200); CHECK(inside() == "0000");
        ImGuiWindow* c = ImGui::FindWindowByName("Canvas"); const float h = editor.groupPathSize_.y, y = c->Pos.y + 12 + h / 2, right = c->Pos.x + 14 + editor.groupPathSize_.x;
        // tìm nút tới bằng cách quét từ phải sang, rồi ô số ngay bên trái nó
        float next = 0; for (float x = right - 10; x > right - 260 && !next; x -= 6) { click(x, y); frame(3); if (out.viewWanted() == 1) next = x; } CHECK(next > 0); wait(); CHECK(inside() == "0001"); CHECK(editor.selection_.empty());
        click(next, y); wait(); CHECK(inside() == "0002");
        float field = 0; for (float x = next - 20; x > next - 120 && !field; x -= 6) { click(x, y); if (ImGui::GetIO().WantTextInput) field = x; } CHECK(field > 0);
        ctrl(ImGuiKey_A); type("428"); key(ImGuiKey_Enter); wait(); std::printf("inside %s, viewed %lld\n", inside().c_str(), (long long)out.viewed().round); CHECK(inside() == "0427" && out.viewed().round == 427);
        click(next, y); wait(); CHECK(inside() == "0427");  // đã là vòng cuối
        for (float x = field - 60; x > field - 130 && out.viewWanted() == 427; x -= 6) click(x, y); wait(); std::printf("back %s\n", inside().c_str()); CHECK(inside() == "0426");
        // không tính là sửa project, không vào undo; kết quả của nhóm không đổi
        CHECK(!editor.isModified() && toString(g.find(pin)->outputValue(0)) == "0427"); editor.undo(); frame(3); CHECK(out.viewable() == 428);
        for (int k = 0; k < 6; ++k) { editor.settings_.theme = static_cast<ThemeId>(k); editor.applyTheme(); frame(2); }
        editor.openGroup_ = 0; frame(5); CHECK(toString(g.find(pin)->outputValue(0)) == "0427");
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
