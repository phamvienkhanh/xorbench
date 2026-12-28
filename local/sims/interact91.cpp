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
#include <portable-file-dialogs.h>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact91/settings.json");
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
        namespace fs = std::filesystem; const fs::path dir = "cfg/interact91/reports"; fs::remove_all(dir); fs::create_directories(dir);
        const auto text = [](const fs::path& path) { std::ifstream in(path, std::ios::binary); return std::string((std::istreambuf_iterator<char>(in)), {}); };
        const NodeId t = make("Text", 40, 40), h = make("Hash", 400, 40); g.find(t)->setLocal(0, toBytes("ab")); g.connect(t, 0, h, 0); editor.selection_.clear(); frame(5);
        editor.projectFile_ = "demo.json";
        // Như main.cpp: vẽ ảnh ở frame kế tiếp rồi đưa lại cho editor.
        const auto draw = [&] { frame(1); if (const auto picture = editor.takePicture()) editor.savePicture(Bytes(12, 0), 2, 2); };
        editor.askPicture(true); draw(); CHECK(editor.report_.rfind("# demo", 0) == 0 && editor.exported_.substr(1, 3) == "PNG");
        const std::string plain = editor.reportText(); const std::string png = editor.exported_;
        editor.dialogPurpose_ = Editor::DialogPurpose::SaveReport; editor.finishDialog((dir / "my notes.md").string());
        const std::string saved = text(dir / "my notes.md"); const std::string link = "\n![Diagram](<my notes-diagram.png>)\n";
        CHECK(saved.size() == plain.size() + link.size() && saved.substr(plain.find('\n') + 1, link.size()) == link && saved.find("SHA-256") != std::string::npos);
        CHECK(text(dir / "my notes-diagram.png") == png && editor.report_.empty() && editor.exported_.empty());
        // Sau báo cáo, Export image vẫn là ảnh.
        editor.askPicture(false); draw(); CHECK(editor.report_.empty() && !editor.exported_.empty());
        editor.dialogPurpose_ = Editor::DialogPurpose::SavePicture; editor.finishDialog((dir / "a.png").string()); CHECK(text(dir / "a.png") == png);
        // Chỉ ghi node đang chọn.
        editor.selection_ = {t}; editor.askPicture(true); draw(); CHECK(editor.report_.size() < plain.size()); editor.selection_.clear();
        // Không vẽ được ảnh: vẫn lưu phần chữ.
        for (auto& p : editor.placed_) if (p.id == h) p.pos = ImVec2(9e6f, 9e6f);
        editor.askPicture(true); draw(); CHECK(editor.exported_.empty() && !editor.report_.empty());
        editor.dialogPurpose_ = Editor::DialogPurpose::SaveReport; editor.finishDialog((dir / "far.md").string()); CHECK(text(dir / "far.md").rfind("# demo\n", 0) == 0 && !fs::exists(dir / "far-diagram.png") && editor.notice_.find("without the diagram") != std::string::npos);
        // Không ghi được.
        for (auto& p : editor.placed_) if (p.id == h) p.pos = ImVec2(400, 40);
        editor.askPicture(true); draw(); editor.dialogPurpose_ = Editor::DialogPurpose::SaveReport; editor.finishDialog((dir / "missing" / "x.md").string()); CHECK(editor.notice_.find("Cannot write") == 0);
        // Hộp thoại lưu đang mở giữ dữ liệu của nó.
        editor.saveFile_ = std::make_unique<pfd::save_file>("x", "x"); editor.exported_ = "a,b"; editor.dialogPurpose_ = Editor::DialogPurpose::SaveCsv;
        editor.saveExport(Editor::DialogPurpose::SaveBytes, "other"); CHECK(editor.exported_ == "a,b" && editor.dialogPurpose_ == Editor::DialogPurpose::SaveCsv && editor.report_.empty());
        editor.saveFile_->kill(); editor.saveFile_.reset(); fs::remove_all(dir);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
