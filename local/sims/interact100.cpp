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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact100/settings.json");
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
        // Bob ở bên phải: Receive nhận từ trái, các node sau nó chạy ngược về bên trái.
        const NodeId text = make("Text", 0, 0), send = make("Send", 300, 0);
        const NodeId get = make("Receive", 1100, 0), hash = make("Hash", 800, 0), view = make("Hex", 500, 200);
        g.find(text)->setLocal(0, toBytes("hello"));
        CHECK(g.connect(text, 0, send, 0) && g.connect(send, 0, get, 0) && g.connect(get, 0, hash, 0));
        editor.zoom_ = 0.8f; editor.pan_ = ImVec2(360, 100); editor.selection_ = {}; frame(60);
        const auto shape = [&](NodeId id) { return editor.placedOf(id).shape; };
        const auto spot = [&](NodeId id, bool input, int row) {
            const auto& p = editor.placedOf(id); ImGuiWindow* c = ImGui::FindWindowByName("Canvas"); const float z = editor.worldScale();
            const ImVec2 at0(c->Pos.x + (editor.pan_.x + p.pos.x) * z, c->Pos.y + (editor.pan_.y + p.pos.y) * z);
            return portPos(layoutNode(editor.viewOf(p), editor.theme_, at0, z), input, row); };
        // Phím Ctrl+R: lật, rồi lật lại; undo và redo.
        editor.selection_ = {get, hash, view}; frame(60); ctrl(ImGuiKey_R); frame(60);
        CHECK(shape(get).flipped && shape(hash).flipped && shape(view).flipped && !shape(send).flipped && editor.allFlipped());
        CHECK(spot(hash, true, 0).x > spot(hash, false, 0).x && spot(send, true, 0).x < spot(send, false, 0).x);
        ctrl(ImGuiKey_R); frame(60); CHECK(!shape(get).flipped && !shape(hash).flipped);
        editor.undo(); frame(3); CHECK(shape(get).flipped && shape(hash).flipped); editor.redo(); frame(3); CHECK(!shape(get).flipped); editor.undo(); frame(60);
        // Receive nhận từ trái nên không lật: lật riêng nó về bằng menu click phải.
        editor.selection_ = {}; frame(30); { const ImVec2 h = at(get); rclick(h.x + 60, h.y + 12); }
        CHECK(popup() && editor.selection_ == std::set<NodeId>{get}); bool pressed = false;
        if (popup()) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; for (float y = 8; y < w->Size.y && !pressed; y += 5) { move(w->Pos.x + 30, w->Pos.y + y); if (ImGui::GetCurrentContext()->HoveredId == w->GetID("Flip ports")) { click(w->Pos.x + 30, w->Pos.y + y); pressed = true; } } }
        CHECK(pressed && !shape(get).flipped && shape(hash).flipped);
        // Nối bằng chuột giữa hai node đã lật: output bên trái Hash tới input bên phải Hex. Rồi rút dây ở input.
        { const ImVec2 a = spot(hash, false, 0), b = spot(view, true, 0); CHECK(a.x > b.x); drag(a.x, a.y, b.x, b.y); frame(3); }
        CHECK(g.linkTo(view, 0) && g.linkTo(view, 0)->from == hash && g.find(view)->outputValue(0) == g.find(hash)->outputValue(0));
        for (int k = 0; k < 4; ++k) { editor.settings_.wire = static_cast<decltype(editor.settings_.wire)>(k); frame(2); }
        editor.settings_.wire = WireStyle::Stepped;
        editor.askPicture(false); frame(1); CHECK(editor.takePicture() != nullptr);
        // PICTURE
        // Kéo mép phải vẫn đổi độ rộng của node đã lật.
        { editor.selection_ = {}; frame(30); const auto& p = editor.placedOf(hash); const ImVec2 o = at(hash); const auto l = layoutNode(editor.viewOf(p), editor.theme_, o, editor.worldScale()); const float y = l.frame.max.y - 6; drag(l.frame.max.x - 2, y, l.frame.max.x + 60, y); frame(3); CHECK(shape(hash).width > 200 && shape(hash).flipped); editor.undo(); frame(3); CHECK(shape(hash).width == 0); }
        // Kéo dây từ node đã lật ra chỗ trống: node mới cũng lật, port nằm ở đầu dây. Từ node thường thì không.
        for (const NodeId from : {view, send}) {
            editor.selection_ = {}; frame(30); const ImVec2 a = spot(from, false, 0); const float way = from == view ? -1.0f : 1.0f; const ImVec2 b(a.x + way * 60, from == view ? a.y + 190 : a.y - 60);
            drag(a.x, a.y, b.x, b.y); frame(5); CHECK(popup()); type("Length"); key(ImGuiKey_Enter); frame(5);
            const NodeId added = editor.placed_.back().id; CHECK(added != from && g.linkTo(added, 0) && g.linkTo(added, 0)->from == from && shape(added).flipped == (from == view));
            const ImVec2 port = spot(added, true, 0); CHECK(std::fabs(port.x - b.x) < 2 && std::fabs(port.y - b.y) < 2);
            editor.selection_ = {added}; editor.removeSelected(); frame(3);
        }
        // Ctrl+trái đi theo phía trên màn hình.
        editor.selection_ = {hash}; editor.walk(ImGuiDir_Left); CHECK(editor.selection_ == std::set<NodeId>{view}); editor.walk(ImGuiDir_Right); CHECK(editor.selection_ == std::set<NodeId>{hash});
        // Ctrl+L: các node đã lật xếp từ phải sang trái, node thường từ trái sang phải.
        editor.selection_ = {hash, view}; frame(30); ctrl(ImGuiKey_L); frame(3); CHECK(pos(view).x + 200 < pos(hash).x);
        editor.selection_ = {hash, view}; editor.flipSelected(); CHECK(!shape(hash).flipped); editor.arrangeNodes(); frame(3); CHECK(pos(hash).x + 200 < pos(view).x);
        // Chép và dán giữ trạng thái lật; ghi chú và khung không lật; node thu gọn và nhóm lật được.
        editor.flipSelected(); editor.duplicateSelected(); frame(5); CHECK(editor.selection_.size() == 2 && !editor.selection_.contains(hash)); for (NodeId id : editor.selection_) CHECK(shape(id).flipped);
        const NodeId note = make("Party", 0, 900); editor.selection_ = {note, send}; editor.flipSelected(); CHECK(shape(send).flipped && !shape(note).flipped); editor.flipSelected(); CHECK(!shape(send).flipped);
        editor.selection_ = {hash}; editor.collapseSelected(); frame(3); CHECK(shape(hash).collapsed && shape(hash).flipped && spot(hash, true, 0).x > spot(hash, false, 0).x); editor.collapseSelected();
        editor.selection_ = {hash, view}; editor.groupSelected(); frame(5); editor.flipSelected(); frame(5); { const NodeId shell = *editor.selection_.begin(); CHECK(g.find(shell)->groupRole() == GroupRole::Shell && shape(shell).flipped && spot(shell, true, 0).x > spot(shell, false, 0).x); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
