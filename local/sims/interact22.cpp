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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact22/settings.json");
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
        const std::filesystem::path cfg = std::filesystem::absolute("cfg/interact22"); const auto folder = cfg / "drafts"; const std::string file = (cfg / "work.json").string();
        auto drafts = [&] { int n = 0; std::error_code ec; for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; ++it) ++n; return n; };
        auto button = [&](int i) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; click(w->Pos.x + 14 + 70 + i * 148, w->Pos.y + w->Size.y - 24); frame(3); };
        editor.settings_.recent.clear();
        frame(700); CHECK(drafts() == 0 && !editor.drafted_);
        // có thay đổi: ghi bản nháp; không đổi nữa thì không ghi lại; kéo dở thì chờ
        const NodeId a = make("Hex", 0, 0); g.find(a)->setLocal(0, {1, 2, 3}); frame(3); CHECK(drafts() == 1 && editor.drafted_);
        const double first = editor.draftTime_; frame(700); CHECK(editor.draftTime_ == first); g.find(a)->setLocal(0, {1, 2, 3, 4}); frame(3); CHECK(editor.draftTime_ > first);
        const double second = editor.draftTime_; g.find(a)->setLocal(0, {1, 2, 3, 4, 5}); frame(3); CHECK(editor.draftTime_ == second); frame(650); CHECK(editor.draftTime_ > second && readDraft(editor.draftFile_)->project.find("0102030405") != std::string::npos);
        // lưu xong thì xóa bản nháp; project vào danh sách gần đây
        CHECK(editor.saveTo(file)); frame(3); CHECK(drafts() == 0 && editor.settings_.recent.size() == 1 && loadSettings(editor.settingsFile_).recent[0] == file);
        g.find(a)->setLocal(0, {9}); frame(700); CHECK(drafts() == 1);
        // giả như app bị tắt: bản nháp mang pid đã chết, mở app khác
        std::filesystem::copy_file(editor.draftFile_, folder / "draft-999999999.json", std::filesystem::copy_options::overwrite_existing);
        auto open = [&](auto check) { Editor other(builtinNodes(), editor.settingsFile_); E = &other; frame(4); check(other); E = &editor; frame(2); };
        open([&](Editor& o) { CHECK(o.leftDrafts_.size() == 2 || o.leftDrafts_.size() == 1); key(ImGuiKey_Escape); frame(2); CHECK(o.leftDrafts_.empty() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && o.graph_.nodes().empty()); });
        CHECK(std::filesystem::exists(folder / "draft-999999999.json"));
        editor.undo(); frame(3); CHECK(drafts() == 1 && !editor.drafted_);   // về đúng trạng thái đã lưu: chỉ còn file của app đã chết
        open([&](Editor& o) { CHECK(o.leftDrafts_.size() == 1 && o.leftDrafts_[0].name == "work"); button(0); CHECK(!o.noticeFailed_ && o.graph_.nodes().size() == 1 && o.projectFile_ == file && o.isModified() && (o.graph_.nodes().begin()->second->inputs()[0].local == Bytes{9}));
            CHECK(!std::filesystem::exists(folder / "draft-999999999.json") && o.drafted_ && drafts() == 1 && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)); });
        CHECK(drafts() == 0);   // đóng đàng hoàng thì không còn gì
        CHECK(importProject([&] { std::ifstream in(file); return std::string(std::istreambuf_iterator<char>(in), {}); }(), builtinNodes()).graph.nodes().begin()->second->inputs()[0].local == Bytes({1, 2, 3, 4, 5}));  // file project không bị đụng tới
        // bản nháp hỏng: báo lỗi và giữ file; Discard thì xóa
        { std::ofstream(folder / "draft-999999998.json") << "\nbroken"; }
        open([&](Editor& o) { button(0); CHECK(o.noticeFailed_ && o.graph_.nodes().empty() && drafts() == 1); });
        open([&](Editor& o) { CHECK(o.leftDrafts_.size() == 1); button(2); CHECK(o.leftDrafts_.empty() && drafts() == 0); });
        // mở lại từ danh sách gần đây; file đã mất thì báo lỗi và bỏ khỏi danh sách
        frame(3); CHECK(!editor.isModified()); make("XOR", 300, 0); frame(3); CHECK(editor.saveTo((cfg / "two.json").string())); CHECK(editor.settings_.recent.size() == 2);
        editor.recentPath_ = file; editor.command_ = Editor::ProjectCommand::OpenRecent; frame(4); CHECK(g.nodes().size() == 1 && editor.projectFile_ == file && editor.settings_.recent[0] == file);
        std::filesystem::remove(cfg / "two.json"); editor.recentPath_ = cfg / "two.json"; editor.command_ = Editor::ProjectCommand::OpenRecent; frame(4); CHECK(editor.noticeFailed_ && editor.settings_.recent.size() == 1 && g.nodes().size() == 1);
        // menu project và menu con
        click(80, 1070); CHECK(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)); { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack[0].Window; const float h = ImGui::GetTextLineHeightWithSpacing(); const float x = w->Pos.x + 40, y = w->Pos.y + 14 + 2 * h; move(x, y); frame(40); CHECK(ImGui::GetCurrentContext()->OpenPopupStack.Size == 2);
            g.find(1); editor.selection_.clear(); if (ImGui::GetCurrentContext()->OpenPopupStack.Size == 2) { ImGuiWindow* sub = ImGui::GetCurrentContext()->OpenPopupStack[1].Window; const double t = editor.noticeUntil_; move(sub->Pos.x + 30, y); click(sub->Pos.x + 30, sub->Pos.y + 14); frame(4); (void)t; CHECK(editor.notice_.starts_with("Opened") && !editor.noticeFailed_ && editor.projectFile_ == file); } }
        // dữ liệu lớn: ghi bản nháp không làm khựng
        { Node& n = *g.find(g.nodes().begin()->first); n.setLocal(0, Bytes(1 << 20, 0x5a)); frame(1); const auto t = std::chrono::steady_clock::now(); CHECK(editor.saveDraft()); std::printf("draft 1MB: %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count()); }
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
