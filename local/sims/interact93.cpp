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
#include "core/python.h"
#include "core/code_trust.h"
#include <thread>
#include <chrono>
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact93/settings.json");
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
        // Panel của node Function: gõ code, chạy, lỗi, print, thêm bớt port, undo.
        setPythonPath("/usr/bin/python3");
        const NodeId a = make("Hex", 40, 40), f = make("Function", 400, 40); g.find(a)->setLocal(0, Bytes(16)); CHECK(g.connect(a, 0, f, 0));
        const auto settle = [&] { for (int i = 0; i < 500; ++i) { frame(2); if (!g.find(f)->busy()) break; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } frame(4); };
        editor.selection_ = {f}; frame(3); settle(); CHECK(g.find(f)->error().empty() && !g.find(f)->outputValue(0).empty());
        ImGuiWindow* pw = ImGui::FindWindowByName("Properties"); CHECK(pw != nullptr);
        const auto id = [&](std::initializer_list<const char*> path) { ImGuiID v = ImHashData(&f, sizeof f, pw->ID); for (const char* s : path) v = ImHashStr(s, 0, v); return v; };
        const ImGuiID box = id({"##code"});
        const auto child = [&] { char n[256]; std::snprintf(n, sizeof n, "%s/##code_%08X", pw->Name, box); return ImGui::FindWindowByName(n); };
        CHECK(child() != nullptr);
        const auto inCode = [&] { return ImVec2(child()->Pos.x + 60, child()->Pos.y + 40); };
        const auto code = [&] { return readFunction(g.find(f)->stored())->code; };
        const auto clear = [&] { const ImVec2 at0 = inCode(); click(at0.x, at0.y); ctrl(ImGuiKey_A); key(ImGuiKey_Delete); };
        clear(); CHECK(ImGui::GetActiveID() == box && editor.draftCode_ && editor.draftCode_->second.empty() && !code().empty());
        // Tự thụt dòng, Tab thành 4 dấu cách; node chưa đổi khi đang gõ.
        const std::string before = code();
        type("def transform(data):"); key(ImGuiKey_Enter); type("data = b'\\7' + data[1:]"); key(ImGuiKey_Enter); type("print('hi')"); key(ImGuiKey_Enter); type("return {'out': data}");
        CHECK(editor.draftCode_->second == "def transform(data):\n    data = b'\\7' + data[1:]\n    print('hi')\n    return {'out': data}" && code() == before);
        ctrl(ImGuiKey_Enter); CHECK(!editor.draftCode_ && code() != before); settle();
        CHECK(g.find(f)->error().empty() && g.find(f)->outputValue(0)[0] == 7 && g.find(f)->codeRun()->printed == "hi\n");
        CHECK(ImGui::GetActiveID() == box);  // gõ tiếp được ngay
        // Lỗi: click vào thì tới dòng đó.
        clear(); type("x = 1"); key(ImGuiKey_Enter); key(ImGuiKey_Enter); type("def transform(data):"); key(ImGuiKey_Enter); key(ImGuiKey_Tab); type("return 1 / 0"); ctrl(ImGuiKey_Enter); settle();
        if (g.find(f)->error() != "Line 4: ZeroDivisionError: division by zero") std::printf("%s\n[%s]\n", g.find(f)->error().c_str(), code().c_str());
        CHECK(g.find(f)->codeRun()->line == 4 && code().find('\t') == std::string::npos);
        ImGui::ClearActiveID(); frame(3); editor.codeLine_ = 4; frame(4);
        { ImGuiInputTextState* st = ImGui::GetInputTextState(box); CHECK(st != nullptr && editor.codeLine_ == 0 && ImGui::GetActiveID() == box); if (st) CHECK(st->GetSelectionStart() == 28); }
        // Bỏ chọn node khi đang gõ dở: code vẫn được dùng.
        clear(); type("def transform(data): return {'out': data[:]}"); editor.selection_ = {a}; frame(3); CHECK(!editor.draftCode_ && code() == "def transform(data): return {'out': data[:]}"); settle(); CHECK(g.find(f)->error().empty());
        frame(40); ctrl(ImGuiKey_Z); settle(); CHECK(code().find("1 / 0") != std::string::npos); ctrl(ImGuiKey_Y); settle(); CHECK(code().find("data[:]") != std::string::npos);
        // Port: thêm, đổi kiểu, xóa.
        editor.selection_ = {f}; frame(5);
        FunctionSetup setup = *readFunction(g.find(f)->stored());
        addPort(setup.inputs, "k"); setup.code = "def transform(data, k): return {'out': data, 'n': len(k)}"; addPort(setup.outputs, "n"); setup.outputs[1].type = ValueType::Number; editor.setFunction(*g.find(f), setup); trustCode(g.find(f)->codeKey()); settle();
        CHECK(g.find(f)->error().empty() && g.find(f)->outputValue(1) == toBytes("0") && g.linkTo(f, 0) != nullptr);
        g.find(f)->setLocal(1, {1, 2, 3}); settle(); CHECK(g.find(f)->outputValue(1) == toBytes("3"));
        setup.inputs[1].type = ValueType::Text; editor.setFunction(*g.find(f), setup); trustCode(g.find(f)->codeKey()); settle(); CHECK(g.find(f)->inputs()[1].local.empty() && g.find(f)->outputValue(1) == toBytes("0"));
        for (const auto type : {ValueType::Number, ValueType::Bool, ValueType::Bytes}) { setup.inputs[1].type = type; for (auto& o : setup.outputs) o.type = type; editor.setFunction(*g.find(f), setup); trustCode(g.find(f)->codeKey()); settle(); }
        // Đủ 16 port mỗi bên vẫn vẽ được, cuộn được.
        for (int i = 0; i < 20; ++i) { addPort(setup.inputs, "x"); addPort(setup.outputs, "y"); } CHECK(setup.inputs.size() == 16 && setup.outputs.size() == 16);
        editor.setFunction(*g.find(f), setup); trustCode(g.find(f)->codeKey()); settle(); pw->ScrollTarget.y = 1e6f; frame(5); pw->ScrollTarget.y = 0; frame(5);
        // Vòng lặp vô hạn: giao diện vẫn chạy, Stop được.
        clear(); type("def transform(**a):"); key(ImGuiKey_Enter); type("while True: pass"); ctrl(ImGuiKey_Enter); frame(5); CHECK(g.find(f)->busy()); g.find(f)->runAction(); settle(); CHECK(g.find(f)->status() == "Stopped");
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
