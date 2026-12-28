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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact76/settings.json");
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
        CHECK(editor.makePicture() == nullptr); editor.wantPicture_ = true; frame(2); CHECK(!editor.takePicture() && editor.noticeFailed_);
        const NodeId text = make("Text", 0, 100), hash = make("Hash", 420, 300); make("Note", -200, -100);
        g.find(text)->setLocal(0, toBytes("hello")); CHECK(g.connect(text, 0, hash, 0)); frame(3);
        editor.setZoom(0.4f, ImVec2(300, 300)); frame(2);
        editor.settings_.wireValues = true;
        const auto picture = [&] { editor.wantPicture_ = true; CHECK(editor.waitTime() == 0); frame(1); return editor.takePicture(); };
        const auto first = picture();
        // Ghi chú, dây, chữ trên dây, hai node.
        CHECK(first && first->lists.size() == 5 && first->width > 1200 && first->height > 800);
        for (const auto& list : first->lists) { CHECK(!list->VtxBuffer.empty()); for (const ImDrawVert& v : list->VtxBuffer) CHECK(v.pos.x >= 0 && v.pos.y >= 0 && v.pos.x <= first->width && v.pos.y <= first->height); }
        editor.setZoom(2.0f, ImVec2(300, 300)); frame(2);
        const auto second = picture(); CHECK(second && second->width == first->width && second->height == first->height);
        // Rất xa nhau: ảnh nhỏ lại, không quá giới hạn.
        make("Hex", 60000, 30000); frame(2);
        const auto far = picture(); CHECK(far && far->width <= 16001 && far->height <= 16001 && double(far->width) * far->height < 41e6 && far->width > 5000);
        // Quá xa nhau thì báo lỗi, không vẽ.
        for (float x : {4e6f, 1e9f}) { make("Hex", x, 0); frame(2); CHECK(picture() == nullptr && editor.notice_ == "The nodes are too far apart for one image"); editor.removeSelected(); frame(2); }
        // Bên trong một nhóm.
        editor.selection_ = {hash}; editor.groupSelected(); frame(3); editor.showGroup(*editor.selection_.begin()); frame(3);
        const auto inside = picture(); CHECK(inside && inside->lists.size() >= 3);
        // Không có hộp thoại (PATH trống): báo lỗi chứ không treo.
        editor.savePicture(Bytes(12, 0), 2, 2); frame(2);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
