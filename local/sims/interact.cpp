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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact/settings.json");
        E = &editor;
        frame(3);
        const float ox = 230;  // canvas bắt đầu sau panel trái

        // kéo thả "Read File" (mục đầu) từ thư viện vào canvas
        drag(60, 130, ox + 300, 600);
        CHECK(editor.graph_.nodes().size() == 1);
        CHECK(!editor.graph_.nodes().empty() && editor.graph_.nodes().begin()->second->title() == "Read File");
        editor.selection_={1}; editor.removeSelected();

        editor.addNode(3, ImVec2(40, 40));    // Text  id 2
        editor.addNode(2, ImVec2(340, 40));   // Hex   id 3
        editor.addNode(29, ImVec2(340, 300));  // XOR   id 4
        frame(3);

        // nhập text ngay trên node
        click(ox + 40 + 60, 40 + 75);
        CHECK(editor.textEdit_ == 2);
        type("AB");
        CHECK(toString(editor.graph_.find(2)->inputs()[0].local) == "AB");
        click(ox + 700, 700);
        CHECK(editor.textEdit_ == 0);

        // nhập hex trên lưới của node
        click(ox + 340 + 8 + 11, 40 + 77 + 9);
        CHECK(editor.hex_.node == 3);
        type("0fA1");
        CHECK((editor.graph_.find(3)->inputs()[0].local == Bytes{0x0f, 0xa1}));
        key(ImGuiKey_Backspace);
        CHECK((editor.graph_.find(3)->inputs()[0].local == Bytes{0x0f}));
        key(ImGuiKey_Delete);  // đang ở ô hex: không xóa node
        CHECK(editor.graph_.find(3) != nullptr);

        // di chuyển node bằng title
        drag(ox + 340 + 50, 300 + 10, ox + 390 + 50, 330 + 10);
        CHECK(editor.placed_.back().id == 4);
        CHECK(editor.placed_.back().pos.x == 390 && editor.placed_.back().pos.y == 330);

        // nối Text -> XOR.a (input 0) và XOR.b
        drag(ox + 240, 40 + 49, ox + 390, 330 + 49);
        CHECK(editor.graph_.linkTo(4, 0) != nullptr);
        drag(ox + 390, 330 + 71, ox + 240, 40 + 49);  // kéo ngược từ input
        CHECK(editor.graph_.linkTo(4, 1) != nullptr);
        CHECK(toString(editor.graph_.find(4)->inputValue(0)) == "AB");
        CHECK((editor.graph_.find(4)->outputValue(0) == Bytes{0, 0}));
        // Bytes nối được vào Text, rồi rút ra
        drag(ox + 540, 40 + 49, ox + 40, 40 + 49);
        CHECK(editor.graph_.linkTo(2, 0) != nullptr);
        CHECK((editor.graph_.find(2)->outputValue(0) == Bytes{0x0f}));
        drag(ox + 40, 40 + 49, ox + 700, 700);
        CHECK(editor.graph_.linkTo(2, 0) == nullptr);
        // rút dây khỏi input
        drag(ox + 390, 330 + 49, ox + 700, 700);
        CHECK(editor.graph_.linkTo(4, 0) == nullptr);

        // XOR: lỗi khác độ dài hiện ra, gạt công tắc thì hết
        CHECK(!editor.graph_.find(4)->error().empty());
        editor.selection_ = {4}; frame(3);
        editor.graph_.find(4)->setToggle(0, true); frame(3);
        CHECK(editor.graph_.find(4)->error().empty());

        // panel: ô đường dẫn chỉ áp dụng khi nhập xong
        editor.addNode(0, ImVec2(700, 40));  // Read File id 5
        frame(3);
        float pathY = 0;
        for (float y = 60; y < 340; y += 4) {
            move(1920 - 330 + 60, y); if (ImGui::GetMouseCursor() != ImGuiMouseCursor_TextInput) continue;
            click(1920 - 330 + 60, y);
            if (ImGui::GetIO().WantTextInput) { pathY = y; break; }
        }
        CHECK(pathY > 0);
        type("/no/such/file");
        CHECK(editor.graph_.find(5)->inputs()[0].local.empty());
        click(ox + 900, 700);  // click ra canvas, bỏ chọn node
        CHECK(editor.selection_.empty());
        CHECK(toString(editor.graph_.find(5)->inputs()[0].local) == "/no/such/file");
        CHECK(!editor.graph_.find(5)->error().empty());

        // panel text của node Text
        editor.selection_ = {2}; frame(3);
        click(1920 - 330 + 60, 220);
        type("z");
        CHECK(toString(editor.graph_.find(2)->inputs()[0].local).find('z') != std::string::npos);

        // Delete xóa node đang chọn
        click(ox + 700 + 50, 40 + 10);
        CHECK((editor.selection_ == std::set<NodeId>{5}));
        key(ImGuiKey_Delete);
        CHECK(editor.graph_.find(5) == nullptr);

        // hex lớn trong panel: cuộn theo con trỏ, không lỗi
        editor.graph_.find(3)->setLocal(0, Bytes(100000, 7));
        editor.selection_ = {3}; frame(3);
        editor.hex_ = {3, 0, {99999, -1}, true}; frame(3);
        type("12");
        CHECK(editor.graph_.find(3)->inputs()[0].local.size() == 100000);
        CHECK(editor.graph_.find(3)->inputs()[0].local.back() == 0x12);

        // panel lấp đầy: không tràn, không thừa nhiều
        for (int id : {2, 3, 4}) {
            editor.selection_ = {id}; frame(4);
            ImGuiWindow* w = ImGui::FindWindowByName("Properties");
            std::printf("node %d: content bottom %.0f / %.0f scrollmax %.0f\n", id, w->DC.CursorMaxPos.y, w->Pos.y + w->Size.y, w->ScrollMax.y);
            CHECK(w->ScrollMax.y <= 1);
            CHECK(w->Pos.y + w->Size.y - w->DC.CursorMaxPos.y < 30);
        }
        // khoanh vùng: nodes 2 (40,40) 3 (340,40) 4 (390,330)
        drag(ox + 20, 20, ox + 400, 100);
        CHECK((editor.selection_ == std::set<NodeId>{2, 3}));
        auto pos = [&](int id) { for (auto& p : editor.placed_) if (p.id == id) return p.pos; return ImVec2(-1, -1); };
        drag(ox + 340 + 60, 50, ox + 340 + 160, 100);  // kéo node 3: cả nhóm đi
        CHECK(pos(2).x == 140 && pos(2).y == 90 && pos(3).x == 440 && pos(3).y == 90 && pos(4).x == 390);
        CHECK(editor.selection_.size() == 2);
        click(ox + 440 + 60, 100);  // click không kéo: chỉ còn một node
        CHECK((editor.selection_ == std::set<NodeId>{3}));
        drag(ox + 900, 900, ox + 5, 5);  // khoanh ngược chiều
        CHECK(editor.selection_.size() == 3);
        CHECK(!editor.marquee_);
        key(ImGuiKey_Delete);
        CHECK(editor.graph_.nodes().empty() && editor.graph_.links().empty() && editor.placed_.empty());

        // bytes lớn, không phải UTF-8, vào Text và vào đường dẫn
        editor.addNode(2, ImVec2(40, 40)); int h = editor.placed_.back().id;
        editor.addNode(0, ImVec2(300, 40)); int rd = editor.placed_.back().id;
        editor.addNode(3, ImVec2(600, 40)); int t = editor.placed_.back().id;
        editor.graph_.connect(h, 0, rd, 0); editor.graph_.connect(h, 0, t, 0);
        Bytes big(1000000); for (size_t k = 0; k < big.size(); ++k) big[k] = (k * 7919) >> 3;
        editor.graph_.find(h)->setLocal(0, big);
        for (int id : {h, rd, t}) { editor.selection_ = {id}; frame(2);
            double t0 = clock(); frame(10); std::printf("1MB, node %d: %.1f ms/frame\n", id, (clock() - t0) / CLOCKS_PER_SEC * 100); }
        CHECK(editor.graph_.find(t)->outputValue(0) == big);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
