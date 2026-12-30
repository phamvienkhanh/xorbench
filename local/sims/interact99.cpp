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
#include <chrono>
#include <thread>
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
#include "editor/picture.h"
#include "project/sequence.h"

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
        applyStyle(); Editor editor(builtinNodes(), "cfg/interact99/settings.json");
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
        // Alice và Bob trao đổi khóa X25519, rồi Alice gửi dữ liệu ChaCha20-Poly1305.
        const auto join = [&](NodeId a, const char* out, NodeId b, const char* in) {
            int o = -1, i = -1;
            for (int n = 0; n < (int)g.find(a)->outputs().size(); ++n) if (g.find(a)->outputs()[n].name == out) o = n;
            for (int n = 0; n < (int)g.find(b)->inputs().size(); ++n) if (g.find(b)->inputs()[n].name == in) i = n;
            if (o < 0 || i < 0 || !g.connect(a, o, b, i)) { std::printf("cannot join %s -> %s\n", out, in); ++failures; }
        };
        const auto settle = [&] { for (int i = 0; i < 300; ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } };
        const NodeId alice = make("Party", 0, 0), bob = make("Party", 2000, 0);
        CHECK(g.find(alice)->name() == "Alice" && g.find(bob)->name() == "Bob" && g.find(alice)->choices()[0].selected != g.find(bob)->choices()[0].selected);
        CHECK(editor.titleOf(alice) == "Alice");
        for (NodeId id : {alice, bob}) { g.find(id)->setNumber(0, 1700); g.find(id)->setNumber(1, 1200); }
        const NodeId ka = make("X25519 Keygen", 40, 60), kb = make("X25519 Keygen", 2040, 60);
        const NodeId sa = make("Send", 1300, 60), sb = make("Send", 2040, 400);
        const NodeId ra = make("Receive", 40, 400), rb = make("Receive", 2300, 60);
        const NodeId da = make("X25519 Derive", 340, 400), db = make("X25519 Derive", 2600, 60);
        const NodeId ha = make("KDF", 640, 400), hb = make("KDF", 2900, 60);
        const NodeId text = make("Text", 40, 800), nonce = make("Hex", 340, 800);
        const NodeId enc = make("ChaCha20 Encrypt", 640, 800), pack = make("Concat", 1000, 800), sc = make("Send", 1300, 800);
        const NodeId rc = make("Receive", 2040, 800), cut = make("Slice", 2300, 700), dec = make("ChaCha20 Decrypt", 2900, 700);
        const Bytes hello = toBytes("hello Bob");
        g.find(text)->setLocal(0, hello); g.find(nonce)->setLocal(0, Bytes(12, 7));
        g.find(cut)->setChoice(0, 1);
        const int cuts[] = {0, 9, 9, 16, 25, 12};
        for (int n = 0; n < 4; ++n) g.find(cut)->setNumber(n, cuts[n]);
        join(ka, "public key", sa, "data"); join(sa, "message", rb, "message"); join(rb, "data", db, "peer public"); join(kb, "private key", db, "private key");
        join(kb, "public key", sb, "data"); join(sb, "message", ra, "message"); join(ra, "data", da, "peer public"); join(ka, "private key", da, "private key");
        join(da, "secret", ha, "secret"); join(db, "secret", hb, "secret");
        join(text, g.find(text)->outputs()[0].name.c_str(), enc, "plaintext"); join(ha, "key", enc, "key"); join(nonce, g.find(nonce)->outputs()[0].name.c_str(), enc, "nonce");
        join(enc, "ciphertext", pack, "a"); join(enc, "tag", pack, "b"); join(pack, "result", sc, "data"); join(sc, "message", rc, "message");
        join(rc, "data", cut, "data"); join(cut, "result", dec, "ciphertext"); join(cut, "result 2", dec, "tag"); join(hb, "key", dec, "key");
        // Hai bên tạo khóa: bí mật chung phải có thật, giống nhau, và mã hóa bằng khóa rút ra từ nó.
        g.find(ka)->runAction(); g.find(kb)->runAction(); settle();
        CHECK(g.find(ra)->outputValue(0).size() == 32 && g.find(rb)->outputValue(0).size() == 32 && g.find(ra)->outputValue(0) != g.find(rb)->outputValue(0));
        CHECK(g.find(da)->outputValue(0).size() == 32 && g.find(da)->outputValue(0) == g.find(db)->outputValue(0) && g.find(ha)->outputValue(0).size() == 32);
        CHECK(editor.protocol_.warnings.empty());
        // Quên gửi nonce: nối thẳng thì Bob vẫn giải mã được, nhưng có đúng một cảnh báo.
        join(nonce, g.find(nonce)->outputs()[0].name.c_str(), dec, "nonce"); settle();
        for (const NodeId id : editor.failingNodes()) std::printf("%s: %s\n", editor.titleOf(id).c_str(), g.find(id)->error().c_str());
        CHECK(g.find(dec)->outputValue(0) == hello && editor.protocol_.warnings.size() == 1);
        CHECK(editor.protocol_.warnings[0].node == dec && editor.protocol_.warnings[0].text == "Alice's data reaches Bob without Send");
        CHECK(!editor.viewOf(editor.placedOf(dec)).failed && editor.failingNodes().empty() && editor.makePicture() != nullptr);
        CHECK(editor.viewOf(editor.placedOf(sc)).message.starts_with("To Bob") && editor.viewOf(editor.placedOf(rc)).message.starts_with("From Alice"));
        CHECK(editor.reportText().find("- Warning: Alice's data reaches Bob without Send") != std::string::npos && editor.reportText().find("- Party: Bob") != std::string::npos);
        editor.selection_ = {text}; editor.goToNextWarning(); frame(3); CHECK(editor.selection_ == std::set<NodeId>{dec});
        // Bấm vào số cảnh báo ở footbar.
        { editor.selection_ = {text}; frame(30); ImGuiWindow* f = nullptr; float x = 0, y = 0;
          for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) { if (f || !w->WasActive) continue;
              for (float px = w->Pos.x + 4; px < w->Pos.x + w->Size.x && w->Size.y < 60; px += 8) { move(px, w->Pos.y + w->Size.y / 2); if (ImGui::GetCurrentContext()->HoveredId == ImHashStr("##warnings", 0, w->ID)) { f = w; x = px; y = w->Pos.y + w->Size.y / 2; break; } } }
          CHECK(f != nullptr); if (f) { click(x, y); CHECK(editor.selection_ == std::set<NodeId>{dec}); } }
        // Ghép nonce vào dữ liệu gửi: hết cảnh báo, Bob vẫn giải mã đúng.
        g.find(pack)->setChoice(0, 1); g.find(cut)->setChoice(0, 2); g.find(cut)->setNumber(4, cuts[4]); g.find(cut)->setNumber(5, cuts[5]); join(nonce, g.find(nonce)->outputs()[0].name.c_str(), pack, "c"); join(cut, "result 3", dec, "nonce"); settle();
        CHECK(editor.protocol_.warnings.empty() && g.find(dec)->outputValue(0) == hello && g.find(dec)->error().empty());

        // Sơ đồ trình tự: ba tin nhắn, khóa công khai trước, dữ liệu mã hóa sau cùng.
        const auto seq = [&] { return makeSequence(g, editor.projectNodes(), editor.protocol_, editor.view_); };
        CHECK(seq().columns == (std::vector<std::string>{"Alice", "Bob"}) && seq().arrows.size() == 3);
        CHECK(seq().arrows[0].node == sa && seq().arrows[1].node == sb && seq().arrows[2].node == sc && seq().arrows[2].number == 3 && seq().arrows[0].name == "public key");
        // Mở bằng nút trong panel.
        const auto find = [&](ImGuiWindow* w, const char* name, ImGuiID seed) { for (float y = 8; y < w->Size.y; y += 6) for (float x = 20; x < w->Size.x; x += 60) { move(w->Pos.x + x, w->Pos.y + y); if (ImGui::GetCurrentContext()->HoveredId == ImHashStr(name, 0, seed)) return ImVec2(w->Pos.x + x, w->Pos.y + y); } std::printf("no %s\n", name); ++failures; return ImVec2(-1, -1); };
        editor.selection_ = {sa}; frame(60); ImGuiWindow* panel = ImGui::FindWindowByName("Properties");
        { const ImVec2 p = find(panel, "Sequence diagram", ImHashData(&sa, sizeof sa, panel->ID)); click(p.x, p.y); frame(5); }
        CHECK(editor.viewer_ && editor.viewer_->kind == Editor::ViewerKind::Sequence && editor.viewerTitle() == "Sequence diagram");
        const auto child = [&]() -> ImGuiWindow* { for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) if (w->WasActive && std::strstr(w->Name, "/sequence_")) return w; return nullptr; };
        CHECK(child() != nullptr);
        // Quên gửi nonce thì có thêm mũi tên đỏ. Ảnh vẽ được khi cửa sổ đang mở.
        join(nonce, g.find(nonce)->outputs()[0].name.c_str(), dec, "nonce"); settle();
        CHECK(seq().arrows.size() == 4); for (const auto& arrow : seq().arrows) CHECK((arrow.number == 0) == (arrow.name == "nonce" && arrow.fault == "without Send"));
        editor.askPicture(false, true); frame(1);
        CHECK(editor.picture_ && editor.picture_->width > 600 && editor.picture_->height > 400 && editor.picture_->lists.size() == 1 && editor.picture_->lists[0]->VtxBuffer.Size > 100);
        editor.takePicture();
        // Click từng mũi tên: đóng cửa sổ và tới node của nó.
        for (int row = 0; row < 4; ++row) {
            const NodeId go = seq().arrows[row].node; editor.selection_ = {}; editor.openSequence(); frame(5);
            ImGuiWindow* w = child(); CHECK(w != nullptr); if (w == nullptr) break;
            click(w->Pos.x + 200, w->Pos.y + (24 + 34 + 52 * row + 30) * editor.scale_); frame(3);
            CHECK(!editor.viewer_ && editor.selection_ == std::set<NodeId>{go});
        }
        // Đổi thứ tự hai khóa công khai bằng cách dời Send.
        for (auto& p : editor.placed_) if (p.id == sb) p.pos.y = 30;
        frame(3); CHECK(seq().arrows[0].node == sb || seq().arrows[0].number == 0);
        // Xóa hết khung khi cửa sổ đang mở thì cửa sổ đóng; không còn Party thì không mở được.
        editor.openSequence(); frame(5); editor.selection_ = {alice, bob}; editor.removeSelected(); frame(5);
        CHECK(!editor.viewer_ && editor.sequenceNode() == 0);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
