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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact18/settings.json");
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
        const NodeId text = make("Text", 50, 100), hash = make("Hash", 350, 100), hmac = make("HMAC", 350, 400), hex = make("Hex", 800, 100);
        g.find(text)->setLocal(0, toBytes("abc")); CHECK(g.connect(text, 0, hash, 0) && g.connect(text, 0, hmac, 0) && g.connect(hash, 0, hmac, 1) && g.connect(hmac, 0, hex, 0)); editor.selection_.clear(); frame(4);
        const Bytes want = g.find(hex)->outputValue(0); CHECK(want.size() == 32);
        // gom bằng Ctrl+G, node nhóm vẽ được, dữ liệu không đổi
        editor.selection_ = {hash, hmac}; frame(2); ctrl(ImGuiKey_G); CHECK(editor.selection_.size() == 1); const NodeId group = *editor.selection_.begin(); CHECK(g.find(group)->groupRole() == GroupRole::Shell && g.find(hex)->outputValue(0) == want && g.nodes().size() == 7);
        frame(4); ImGuiWindow* pw = ImGui::FindWindowByName("Properties");
        // đổi tên nhóm trong panel
        bool found = false; for (float y = 30; y < 300 && !found; y += 6) { click(1700, y); if (ImGui::GetIO().WantTextInput) { type("My tag"); found = g.find(group)->name() == "My tag"; } } CHECK(found && g.find(group)->label() == "My tag");
        click(ox + 700, 900); CHECK(editor.selection_.empty()); frame(3);
        // kéo dây ra khỏi port của khung rồi nối lại
        const NodeId in = endOf(g, editor.placed_, group, GroupRole::Inputs), out = endOf(g, editor.placed_, group, GroupRole::Outputs);
        CHECK(g.linkTo(in, 0) && g.linkTo(hex, 0) && g.linkTo(hex, 0)->from == out);
        { ImVec2 p = at(group); drag(p.x, p.y + 49, p.x - 60, p.y + 300); CHECK(!g.linkTo(in, 0)); CHECK(g.find(hex)->waiting()); ImVec2 q = at(text); drag(q.x + 200, q.y + 49, p.x + 3, p.y + 52); CHECK(g.linkTo(in, 0) && g.linkTo(in, 0)->from == text); frame(3); CHECK(g.find(hex)->outputValue(0) == want); }
        // kéo khung
        { ImVec2 p = at(group); drag(p.x + 100, p.y + 12, p.x + 130, p.y + 62); ImVec2 q = at(group); CHECK(std::abs(q.x - p.x - 30) < 2 && std::abs(q.y - p.y - 50) < 2 && editor.view_ == 0); }
        // double-click mở nhóm; chỉ thấy node bên trong; mọi node nằm trong tầm nhìn
        { editor.selection_.clear(); frame(60); ImVec2 p = at(group); move(p.x + 100, p.y + 12); down(); up(); down(); up(); frame(4); CHECK(editor.view_ == group); }
        for (NodeId id : {in, out, hash, hmac}) { ImVec2 p = at(id); CHECK(p.x > ox && p.x < 1900 && p.y > 0 && p.y < 1040); }
        // thêm port, đổi tên, xóa trong panel của Inputs
        editor.selection_ = {in}; frame(4); const auto ports = g.find(in)->stored().size();
        found = false; for (float y = 100; y < 700 && !found; y += 6) { click(1750, y); found = g.find(in)->stored().size() == ports + 1; } CHECK(found && g.find(in)->inputs()[ports].type == ValueType::None);
        found = false; for (float y = 100; y < 700 && !found; y += 6) { click(1700, y); if (ImGui::GetIO().WantTextInput) { type("Z"); found = g.find(in)->inputs()[0].label.find('Z') != std::string::npos; } } CHECK(found && g.find(in)->outputs()[0].label == g.find(in)->inputs()[0].label);
        click(ox + 700, 1000); editor.selection_ = {in}; frame(4);
        found = false; for (float y = 700; y > 100 && !found; y -= 6) { click(1893, y); found = g.find(in)->stored().size() == ports; } CHECK(found && !g.find(in)->inputs()[ports].visible);
        // không xóa, nhân bản hay gom được node Inputs
        editor.selection_ = {in}; frame(2); key(ImGuiKey_Delete); CHECK(g.find(in)); ctrl(ImGuiKey_G); CHECK(g.nodes().size() == 7);
        // thêm node bên trong; nhóm lồng nhau; đường dẫn quay ra
        make("Random Bytes", 0, 600); const NodeId extra = editor.placed_.back().id; CHECK(editor.placedOf(extra).group == group); editor.selection_ = {extra, hash}; frame(2); ctrl(ImGuiKey_G); const NodeId nested = *editor.selection_.begin(); CHECK(nested != group && editor.placedOf(nested).group == group && g.find(hex)->outputValue(0) == want);
        editor.openGroup_ = nested; frame(4); CHECK(editor.view_ == nested && editor.groupPath().size() == 2);
        { ImGuiWindow* c = ImGui::FindWindowByName("Canvas"); click(c->Pos.x + 30, 24); frame(4); CHECK(editor.view_ == 0 && editor.groupPath().empty()); }
        // lưu và nạp khi đang ở trong nhóm
        editor.openGroup_ = nested; frame(4); const ImVec2 rootPan = editor.places_.at(0).pan; const std::string file = "cfg/group.json"; CHECK(editor.saveTo(file) && !editor.isModified());
        editor.openFrom(file); frame(4); CHECK(editor.view_ == 0 && g.nodes().size() == 11 && std::abs(editor.pan_.x - rootPan.x) < 1); int same = 0; for (auto& [id, n] : g.nodes()) same += n->outputs().size() && n->outputValue(0) == want; CHECK(same >= 3);
        // lỗi bên trong hiện ở khung; undo khi nhóm đang mở biến mất
        NodeId shell = 0; for (auto& p : editor.placed_) if (p.group == 0 && g.find(p.id)->groupRole() == GroupRole::Shell) shell = p.id; CHECK(shell);
        editor.view_ = shell; make("Bytes to Number", 0, 900); const NodeId bad = editor.placed_.back().id; g.find(bad)->setLocal(0, {1}); editor.showGroup(0); frame(4); CHECK(editor.viewOf(editor.placedOf(shell)).failed);
        editor.selection_ = {shell}; frame(4); CHECK(pw->ScrollMax.y >= 0); editor.duplicateSelected(); frame(4); CHECK(g.nodes().size() == 22 && !editor.selection_.contains(shell)); editor.removeSelected(); frame(4); CHECK(g.nodes().size() == 12);
        editor.selection_.clear(); const NodeId a = make("XOR", 0, 700), b = make("XOR", 0, 900); editor.selection_ = {a, b}; frame(4); ctrl(ImGuiKey_G); const NodeId late = *editor.selection_.begin(); editor.openGroup_ = late; frame(4); CHECK(editor.view_ == late); ctrl(ImGuiKey_Z); CHECK(editor.view_ == 0 && !g.find(late) && g.find(a)); ctrl(ImGuiKey_Z, true); CHECK(g.find(late));
        editor.selection_ = {late}; frame(2); ctrl(ImGuiKey_G, true); CHECK(!g.find(late) && editor.selection_ == std::set<NodeId>({a, b}));
        // menu click phải
        editor.selection_ = {shell}; editor.fitView(); frame(3); { ImVec2 p = at(shell); rclick(p.x + 60, p.y + 8); CHECK(popup()); key(ImGuiKey_Escape); frame(3); }
        for (int id = 0; id < 6; ++id) { editor.settings_.theme = (ThemeId)id; editor.applyTheme(); frame(3); }
        CHECK(!editor.openFile_ && !editor.saveFile_);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
