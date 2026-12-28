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
#include "core/inspect.h"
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact57/settings.json");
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
        const NodeId a = make("Text", 60, 100); g.find(a)->setLocal(0, toBytes("foobar and more")); frame(2);
        editor.openViewer({Editor::ViewerKind::Bytes, a, false, 0}); frame(5); CHECK(popup());
        editor.bytes_.anchor = 0; editor.bytes_.caret = 5; frame(2);
        ctrl(ImGuiKey_C); CHECK(std::string(ImGui::GetClipboardText()) == "666f6f626172");
        editor.copyFormat_ = (int)CopyFormat::Base64; frame(1); ctrl(ImGuiKey_C); CHECK(std::string(ImGui::GetClipboardText()) == "Zm9vYmFy");
        ImGuiWindow* side = nullptr; for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) if (std::strstr(w->Name, "/selection_")) side = w; CHECK(side != nullptr);
        const int depth = ImGui::GetCurrentContext()->OpenPopupStack.Size;
        const auto open = [&] { for (float y = side->Pos.y + 100; y < side->Pos.y + side->Size.y && ImGui::GetCurrentContext()->OpenPopupStack.Size == depth; y += 8) click(side->Pos.x + side->Size.x * 0.75f, y);
            // Combo nằm trên nút Save cũng mở popup: đóng nó rồi đi tiếp.
            return ImGui::GetCurrentContext()->OpenPopupStack.Size > depth; };
        const auto name = [&] { return std::string(ImGui::GetCurrentContext()->OpenPopupStack.back().Window->Name); };
        float from = side->Pos.y + 100; bool found = false;
        for (float y = from; y < side->Pos.y + side->Size.y && !found; y += 8) { click(side->Pos.x + side->Size.x * 0.75f, y); frame(2);
            if (ImGui::GetCurrentContext()->OpenPopupStack.Size > depth) { if (name().find("Combo") != std::string::npos) { ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false); frame(2); if (!popup()) { editor.openViewer({Editor::ViewerKind::Bytes, a, false, 0}); frame(4); editor.bytes_.anchor = 0; editor.bytes_.caret = 5; frame(1); } } else found = true; } }
        (void)open; CHECK(found);
        for (int row : {0, 1}) {
            if (ImGui::GetCurrentContext()->OpenPopupStack.Size == depth) { const ImVec2 m = ImGui::GetIO().MousePos; (void)m; click(from, 0); }
            ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack.back().Window; click(w->Pos.x + 20, w->Pos.y + 8 + (row + 0.5f) * ImGui::GetTextLineHeightWithSpacing()); frame(3);
            CHECK(row == 0 ? editor.exported_ == "foobar" : editor.exported_ == "foobar and more"); CHECK(editor.viewer_.has_value());
            if (row == 0) break;
        }
        // Ghi ra file như khi hộp thoại trả về đường dẫn.
        editor.dialogPurpose_ = Editor::DialogPurpose::SaveBytes; editor.exported_ = std::string("a\0b", 3); editor.finishDialog("saved.bin"); frame(1);
        std::ifstream in("saved.bin", std::ios::binary); const std::string got((std::istreambuf_iterator<char>(in)), {}); CHECK(got == std::string("a\0b", 3) && editor.exported_.empty());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
