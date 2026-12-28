#include <cstring>
#include <cmath>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact13/settings.json");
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

        const Theme theme = themes[0].make();

        auto keyenter = [&] { key(ImGuiKey_Enter); };
        // gõ ngay khi menu mở, Enter thêm kết quả đầu tiên đúng chỗ click
        rclick(ox + 300, 200); CHECK(popup()); type("sel"); CHECK(editor.addSearch_ == "sel"); keyenter(); frame(3);
        CHECK(!popup() && g.nodes().size() == 1 && g.find(1)->title() == "Select" && pos(1).x == 300 && pos(1).y == 200);
        // mở lại thì ô tìm trống; không khớp thì Enter không làm gì; Esc đóng menu
        rclick(ox + 800, 700); CHECK(popup() && editor.addSearch_.empty()); type("zzz"); keyenter(); CHECK(g.nodes().size() == 1 && popup()); 
        key(ImGuiKey_Escape); frame(2); CHECK(!popup() && g.nodes().size() == 1);
        rclick(ox + 800, 700); CHECK(popup()); type("aes"); key(ImGuiKey_Escape); frame(2); CHECK(!popup() && g.nodes().size() == 1);
        // Enter khi chưa gõ gì: không thêm; Delete trong ô tìm không xóa node
        editor.selection_ = {1}; rclick(ox + 800, 700); keyenter(); CHECK(g.nodes().size() == 1); key(ImGuiKey_Delete); CHECK(g.nodes().size() == 1); key(ImGuiKey_Escape); frame(2);
        // click vào kết quả thứ hai: AES Decrypt, chỉ thêm một node
        rclick(ox + 600, 500); type("AES"); { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 80, w->Pos.y + 14 + ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing()); }
        CHECK(!popup() && g.nodes().size() == 2 && g.find(2)->title() == "AES Decrypt");
        const auto at = editor.history_.current_; frame(3); CHECK(editor.history_.current_ == 2 && at <= 2);
        // sửa giá trị rồi mở menu và bấm Undo: hoàn tác đúng thay đổi vừa rồi
        g.find(2)->setLocal(1, {1}); rclick(ox + 1000, 900); { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 30, w->Pos.y + w->Size.y - 14 - 2 * ImGui::GetTextLineHeightWithSpacing()); }
        CHECK(!popup() && g.nodes().size() == 2 && g.find(2)->inputs()[1].local.empty());

        // độ sáng của dây: đếm đỉnh theo alpha trong draw list của canvas
        editor.selection_ = {1, 2}; editor.removeSelected(); frame(3);
        editor.addNode(2, ImVec2(50, 50)); const int a = editor.placed_.back().id; editor.addNode(2, ImVec2(500, 50)); const int b = editor.placed_.back().id; editor.addNode(2, ImVec2(50, 500)); const int c = editor.placed_.back().id; editor.addNode(2, ImVec2(500, 500)); const int d = editor.placed_.back().id;
        CHECK(g.connect(a, 0, b, 0) && g.connect(c, 0, d, 0)); editor.settings_.flow = FlowMode::Off; editor.settings_.wire = WireStyle::Straight;
        const ImU32 base = theme.portBytes;
        auto has = [&](float y, int alpha) { for (auto& v : ImGui::FindWindowByName("Canvas")->DrawList->VtxBuffer) if (v.pos.x > ox + 240 && v.pos.x < ox + 505 && std::abs(v.pos.y - y) < 6.0f && (v.col & 0xFFFFFF) == (base & 0xFFFFFF) && (int)(v.col >> 24) == alpha) return true; return false; };
        auto widest = [&](float y) { float w = 0; for (auto& v : ImGui::FindWindowByName("Canvas")->DrawList->VtxBuffer) if (std::abs(v.pos.x - (ox + 250)) < 1.0f && std::abs(v.pos.y - y) < 8.0f && (v.col >> 24) == 60) w = std::max(w, std::abs(v.pos.y - y)); return w; };
        editor.selection_.clear(); frame(3); CHECK(!has(99, 60) && !has(549, 60) && has(99, 255) && has(549, 255));   // không chọn gì: như cũ
        editor.selection_ = {a}; frame(3); CHECK(has(549, 60)); CHECK(widest(99) > 3.0f && widest(549) < 2.0f);           // dây của a có quầng sáng, dây kia mờ
        editor.selection_ = {d}; frame(3); CHECK(widest(549) > 3.0f && widest(99) < 2.0f && has(99, 60));               // tính cả dây đi vào node
        editor.selection_ = {a, c}; frame(3); CHECK(widest(99) > 3.0f && widest(549) > 3.0f);
        for (FlowMode m : {FlowMode::OnChange, FlowMode::Always}) for (auto sel : {std::set<NodeId>{}, std::set<NodeId>{a}, std::set<NodeId>{b, c}}) { editor.settings_.flow = m; editor.selection_ = sel; g.find(a)->setLocal(0, {(unsigned char)sel.size()}); frame(30); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
