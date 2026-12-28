#include <unistd.h>
#include <algorithm>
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
#include "core/function_examples.h"
#include "core/code_trust.h"
#include "core/python.h"
#include "project/repeat.h"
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
        applyStyle(); Editor editor(builtinNodes(), "cfg/make_samples/settings.json");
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
        // Dựng các project mẫu bằng chính app rồi ghi thành src/project/samples.cpp. Chạy tay, không nằm trong check.sh.
        std::string code = "#include \"project/samples.h\"\n\n// Tạo bởi local/sims/make_samples.cpp: mỗi mẫu là một file project.\nconst std::vector<Sample>& samples()\n{\n    static const std::vector<Sample> all = {\n";
        const auto emit = [&](const char* name, const char* about) {
            editor.view_ = 0; editor.selection_.clear(); frame(3);
            for (int i = 0; i < 100 && std::any_of(g.nodes().begin(), g.nodes().end(), [](auto& n) { return n.second->busy(); }); ++i) { usleep(20000); frame(2); }
            CHECK(editor.failingNodes().empty());
            Project project; project.graph = std::move(editor.graph_); project.nodes = editor.projectNodes();
            code += std::string("        {\"") + name + "\", \"" + about + "\", R\"json(" + exportProject(project, builtinNodes()) + ")json\"},\n";
            editor.graph_ = std::move(project.graph);
        };
        const auto fresh = [&] { editor.applyProject(Project{}); frame(3); };
        const auto load = [&](const char* file) { auto p = editor.readProject(std::string("../../../local/examples/") + file); CHECK(p.has_value()); editor.applyProject(std::move(*p)); frame(5); };
        const auto noteAt = [&](float x, float y, int w, int h, const char* text) { const NodeId id = make("Note", x, y); Node& n = *g.find(id); n.setName(text); n.setChoice(0, 1); n.setNumber(0, w); n.setNumber(1, h); return id; };
        const auto rename = [&](NodeId id, const char* name) { g.find(id)->setName(name); };

        load("find-pin.json");
        for (auto& p : editor.placed_) if (editor.isNote(p.id)) rename(p.id, p.group != 0 ? "Each round tries one PIN: 0000, 0001, 0002...\nWhen its hash equals \"hash\" from outside, \"found\" is true and the group stops." : "Find a 4-digit PIN from its SHA-256.\nChange the PIN in the Text node on the left and the group searches again. The group only sees the hash, not the PIN.\nDouble-click the group to look inside.");
        emit("Find a PIN", "Try every 4-digit PIN until the hash matches");
        load("find-password.json");
        for (auto& p : editor.placed_) if (editor.isNote(p.id)) rename(p.id, p.group != 0 ? "Each round gets one line of \"passwords\".\nWhen its hash equals \"hash\", \"found\" is true and the group stops." : "Find a password with a word list.\nThe list is in the upper Text node, one word per line. Change the password in the lower one; the group only sees its hash.\nDouble-click the group to look inside.");
        emit("Try a password list", "Hash each word of a list until one matches");

        fresh();
        { const NodeId msg = make("Text", 0, 100), k = make("Hex", 0, 340), iv = make("Hex", 0, 560), ecb = make("AES Encrypt", 340, 60), cbc = make("AES Encrypt", 340, 420), a = make("Byte Statistics", 700, 60), b = make("Byte Statistics", 700, 420);
          std::string text; for (int i = 0; i < 24; ++i) text += "ATTACK AT DAWN! "; g.find(msg)->setLocal(0, toBytes(text)); rename(msg, "Repeated message");
          Bytes key, start; for (int i = 0; i < 16; ++i) { key.push_back(std::uint8_t(i * 17)); start.push_back(std::uint8_t(0xA0 + i)); } g.find(k)->setLocal(0, key); g.find(iv)->setLocal(0, start); rename(k, "Key"); rename(iv, "IV");
          const auto mode = [&](NodeId id, const char* want) { const auto& c = g.find(id)->choices()[0]; for (int i = 0; i < (int)c.options.size(); ++i) if (c.options[i] == want) { g.find(id)->setChoice(0, i); return; } std::printf("no mode %s, first is %s\n", want, c.options[0].c_str()); ++failures; };
          mode(ecb, "ECB"); mode(cbc, "CBC");
          CHECK(g.connect(msg, 0, ecb, 0) && g.connect(msg, 0, cbc, 0) && g.connect(k, 0, ecb, 1) && g.connect(k, 0, cbc, 1) && g.connect(iv, 0, cbc, 2) && g.connect(ecb, 0, a, 0) && g.connect(cbc, 0, b, 0)); rename(a, "ECB ciphertext"); rename(b, "CBC ciphertext"); frame(5);
          editor.arrangeNodes(); frame(3); float right = 0, bottom = 0, left = 1e9f, top = 1e9f; for (auto& p : editor.placed_) { const auto l = layoutNode(editor.viewOf(p), editor.theme_, p.pos, 1.0f).frame; left = std::min(left, l.min.x); top = std::min(top, l.min.y); right = std::max(right, l.max.x); bottom = std::max(bottom, l.max.y); }
          noteAt(left - 40, top - 130, int(right - left + 80), int(bottom - top + 170), "Why ECB is not safe.\nThe same message is encrypted twice. ECB turns equal blocks into equal blocks, so the pattern stays; CBC hides it.\nSelect \"ECB ciphertext\", click Inspect in its panel and open Blocks: equal blocks have the same color."); frame(3); CHECK(toString(g.find(a)->outputValue(1)) == "23" && toString(g.find(b)->outputValue(1)) == "0"); }
        emit("See patterns in ECB", "The same message with AES-ECB and AES-CBC");

        fresh();
        { const NodeId msg = make("Text", 0, 100), k = make("Text", 0, 340), x = make("XOR", 340, 100), crack = make("XOR Crack", 680, 100), out = make("Text", 1020, 60), key = make("Text", 1020, 340);
          g.find(msg)->setLocal(0, toBytes("The old lighthouse stood at the end of the narrow road. Every evening the keeper climbed the stairs, lit the lamp and wrote a few lines in a thick notebook. He noted the wind, the ships that passed and the birds that rested on the rail. When the storm came in October the light never went out, and in the morning three small boats were safe in the harbour.")); rename(msg, "Secret message");
          { std::string many; while (many.size() < 400) many += "tiger"; g.find(k)->setLocal(0, toBytes(many)); } rename(k, "Key, repeated"); g.find(x)->setToggle(0, true);
          CHECK(g.connect(msg, 0, x, 0) && g.connect(k, 0, x, 1)); frame(3); CHECK(g.connect(x, 0, crack, 0) && g.connect(crack, 0, out, 0) && g.connect(crack, 1, key, 0)); rename(out, "Recovered message"); rename(key, "Recovered key"); frame(5); for (int i = 0; i < 100 && g.find(crack)->busy(); ++i) { usleep(20000); frame(2); } frame(3);
          std::printf("key %s\n", toString(g.find(key)->outputValue(0)).c_str()); CHECK(toString(g.find(key)->outputValue(0)) == "tiger" && g.find(out)->outputValue(0) == g.find(msg)->outputValue(0));
          editor.arrangeNodes(); frame(3); float right = 0, bottom = 0, left = 1e9f, top = 1e9f; for (auto& p : editor.placed_) { const auto l = layoutNode(editor.viewOf(p), editor.theme_, p.pos, 1.0f).frame; left = std::min(left, l.min.x); top = std::min(top, l.min.y); right = std::max(right, l.max.x); bottom = std::max(bottom, l.max.y); }
          noteAt(left - 40, top - 130, int(right - left + 80), int(bottom - top + 170), "Break a repeating XOR key.\nThe message is hidden with a short key that repeats. XOR Crack finds the key from the ciphertext alone, by looking for text that reads like English.\nTry another key, repeated to be as long as the message, or a shorter message, and see when it stops working."); frame(3); }
        emit("Crack repeating XOR", "Recover the key and message from the ciphertext");
        // Sắp xếp rồi đặt một khung ghi chú quanh mọi node.
        const auto framed = [&](const char* text) { editor.selection_.clear(); editor.arrangeNodes(); frame(3); float right = 0, bottom = 0, left = 1e9f, top = 1e9f; for (auto& p : editor.placed_) { const auto l = layoutNode(editor.viewOf(p), editor.theme_, p.pos, 1.0f).frame; left = std::min(left, l.min.x); top = std::min(top, l.min.y); right = std::max(right, l.max.x); bottom = std::max(bottom, l.max.y); } noteAt(left - 40, top - 130, int(right - left + 80), int(bottom - top + 170), text); frame(3); };
        const auto option = [&](NodeId id, const char* want) { const auto& c = g.find(id)->choices()[0]; for (int i = 0; i < (int)c.options.size(); ++i) if (c.options[i] == want) { g.find(id)->setChoice(0, i); return; } std::printf("no option %s\n", want); ++failures; };
        const auto put = [&](NodeId id, const std::string& s) { g.find(id)->setLocal(0, toBytes(s)); };
        const auto hex16 = [&](NodeId id, int from, int step) { Bytes b; for (int i = 0; i < 16; ++i) b.push_back(std::uint8_t(from + i * step)); g.find(id)->setLocal(0, b); };
        const auto out = [&](NodeId id) { return toString(g.find(id)->outputValue(0)); };

        fresh();
        { const NodeId msg = make("Text", 0, 100), flip = make("Flip Bits", 340, 300), h1 = make("Hash", 680, 60), h2 = make("Hash", 680, 300), cmp = make("Compare", 1020, 100);
          put(msg, "Change one bit and look at the hash."); rename(msg, "Message"); rename(flip, "One bit changed"); rename(h1, "Hash of the message"); rename(h2, "Hash after the change"); rename(cmp, "How many bits differ");
          CHECK(g.connect(msg, 0, h1, 0) && g.connect(msg, 0, flip, 0) && g.connect(flip, 0, h2, 0) && g.connect(h1, 0, cmp, 0) && g.connect(h2, 0, cmp, 1)); frame(5); std::printf("avalanche: %s\n", g.find(cmp)->status().c_str());
          framed("One bit changes everything.\nFlip Bits changes a single bit of the message, and about half of the bits of the hash change.\nPick another byte or bit in Flip Bits, or another algorithm in both Hash nodes. The last node shows how many bits differ."); }
        emit("Avalanche effect", "One changed bit changes half of the hash");

        fresh();
        { const NodeId m1 = make("Text", 0, 0), m2 = make("Text", 0, 700), k = make("Hex", 0, 240), iv = make("Hex", 0, 460), c1 = make("AES Encrypt", 340, 60), c2 = make("AES Encrypt", 340, 500), x = make("XOR", 680, 300), x2 = make("XOR", 1020, 200), t = make("Text", 1360, 200);
          put(m1, "Meet me at the old bridge at noon."); put(m2, "The password is open sesame, John."); hex16(k, 0x10, 7); hex16(iv, 0xA0, 1); rename(m1, "Message the attacker knows"); rename(m2, "Secret message"); rename(k, "Key"); rename(iv, "Nonce, used twice"); rename(x, "XOR of both ciphertexts"); rename(x2, "XOR with the known message"); rename(t, "What the attacker reads");
          for (const NodeId c : {c1, c2}) { option(c, "CTR"); CHECK(g.connect(c == c1 ? m1 : m2, 0, c, 0) && g.connect(k, 0, c, 1) && g.connect(iv, 0, c, 2)); }
          frame(3); CHECK(g.connect(c1, 0, x, 0) && g.connect(c2, 0, x, 1) && g.connect(x, 0, x2, 0) && g.connect(m1, 0, x2, 1)); frame(3); CHECK(g.connect(x2, 0, t, 0)); frame(5); std::printf("nonce: %s\n", out(t).c_str()); CHECK(out(t) == out(m2));
          framed("Never use a nonce twice.\nTwo messages are encrypted with AES-CTR, the same key and the same nonce. XOR of the two ciphertexts removes the key, so knowing one message gives away the other.\nPut a different nonce on one of the AES nodes and the last text turns into noise."); }
        emit("Reuse a nonce", "Two AES-CTR messages with one nonce give each other away");

        fresh();
        { const NodeId msg = make("Text", 0, 0), k = make("Hex", 0, 240), iv = make("Hex", 0, 460), enc = make("AES Encrypt", 340, 60), flip = make("Flip Bits", 340, 460), dec = make("AES Decrypt", 680, 200), t = make("Text", 1020, 200);
          put(msg, "Pay 100 coins to Bob."); hex16(k, 0x21, 11); hex16(iv, 0x50, 5); rename(msg, "Order"); rename(k, "Key"); rename(iv, "IV"); rename(flip, "IV changed on the way"); rename(t, "Order as received"); option(enc, "CBC"); option(dec, "CBC"); frame(2);
          for (int i = 1; i <= 2; ++i) { Node& n = *g.find(flip); if (n.inputs()[i].name == "byte") n.setLocal(i, toBytes("4")); else n.setLocal(i, toBytes("3")); }
          CHECK(g.connect(msg, 0, enc, 0) && g.connect(k, 0, enc, 1) && g.connect(iv, 0, enc, 2) && g.connect(iv, 0, flip, 0) && g.connect(enc, 0, dec, 0) && g.connect(k, 0, dec, 1) && g.connect(flip, 0, dec, 2)); frame(3); CHECK(g.connect(dec, 0, t, 0)); frame(5); std::printf("cbc: %s\n", out(t).c_str()); CHECK(out(t) == "Pay 900 coins to Bob.");
          framed("CBC does not protect against changes.\nSomeone flips one bit of the IV on the way. Decryption still works, and 100 coins become 900, without knowing the key.\nSwitch both AES nodes to GCM and connect the tag: the change is found and decryption fails."); }
        emit("Change a CBC message", "Flip one bit of the IV to change the plaintext");
        { NodeId enc = 0, dec = 0; for (auto& [id, n] : g.nodes()) { if (n->title() == "AES Encrypt") enc = id; if (n->title() == "AES Decrypt") dec = id; } option(enc, "GCM"); option(dec, "GCM"); frame(3); CHECK(g.connect(enc, 1, dec, 4)); frame(3); std::printf("gcm: %s\n", g.find(dec)->error().c_str()); CHECK(g.find(enc)->error().empty() && !g.find(dec)->error().empty()); }
        fresh();
        { const NodeId m1 = make("Text", 0, 0), m2 = make("Text", 0, 700), k = make("Hex", 0, 240), iv = make("Hex", 0, 460), c1 = make("ChaCha20 Encrypt", 340, 60), c2 = make("ChaCha20 Encrypt", 340, 500), x = make("XOR", 680, 300), crib = make("Crib Drag", 1020, 220), t = make("Text", 1360, 220);
          put(m1, "Bring the documents to the north gate before midnight."); put(m2, "Nobody knows that the password is still swordfish2024."); { Bytes b; for (int i = 0; i < 32; ++i) b.push_back(std::uint8_t(0x31 + i * 5)); g.find(k)->setLocal(0, b); } { Bytes b; for (int i = 0; i < 12; ++i) b.push_back(std::uint8_t(0x70 + i)); g.find(iv)->setLocal(0, b); }
          rename(m1, "First secret message"); rename(m2, "Second secret message"); rename(k, "Key"); rename(iv, "Nonce, used twice"); rename(x, "XOR of both ciphertexts"); rename(crib, "Try a word everywhere"); rename(t, "Part of the other message");
          for (const NodeId c : {c1, c2}) CHECK(g.connect(c == c1 ? m1 : m2, 0, c, 0) && g.connect(k, 0, c, 1) && g.connect(iv, 0, c, 2));
          g.find(crib)->setLocal(1, toBytes(" password is "));
          frame(3); CHECK(g.connect(c1, 0, x, 0) && g.connect(c2, 0, x, 1) && g.connect(x, 0, crib, 0)); frame(3); CHECK(g.connect(crib, 1, t, 0)); frame(20); std::printf("crib: '%s' %s\n", out(t).c_str(), g.find(crib)->status().c_str());
          framed("Read two secrets by guessing words.\nBoth messages use the same nonce, so XOR of the ciphertexts is XOR of the messages. Crib Drag tries the guess at every position and lists the places where the other message becomes readable.\nMake the guess longer with what you read, such as north gate, and more of both messages appears."); }
        emit("Guess words in two messages", "Crib dragging on two texts with one nonce");
        fresh();
        // AES-128 dựng từ State, Function và nhóm lặp, so với node AES Encrypt.
        setPythonPath("/usr/bin/python3");
        { Project p; const auto& types = builtinNodes();
          const auto add = [&](const char* type, const char* name) { const int t = editor.typeNamed(type); const NodeId id = p.graph.add(types[t].make()); p.nodes.push_back({id, t, 0, 0}); p.graph.find(id)->setName(name); return id; };
          const auto pick = [&](NodeId id, const char* want) { const auto& c = p.graph.find(id)->choices()[0]; for (int i = 0; i < (int)c.options.size(); ++i) if (c.options[i] == want) { p.graph.find(id)->setChoice(0, i); return; } ++failures; };
          const auto layer = [&](const char* example, const char* name) { const NodeId id = add("Function", name); for (const auto& e : functionExamples()) if (std::string(e.name) == example) { p.graph.find(id)->setStored(writeFunction(e.setup)); trustCode(p.graph.find(id)->codeKey()); return id; } ++failures; return id; };
          const NodeId text = add("Hex", "Plaintext, 16 bytes"), k = add("Hex", "Key, 16 bytes"), start = add("State", "Fill the state by columns"); p.graph.find(start)->setChoice(3, 1);
          p.graph.find(text)->setLocal(0, *parseHex("3243f6a8885a308d313198a2e0370734")); p.graph.find(k)->setLocal(0, *parseHex("2b7e151628aed2a6abf7158809cf4f3c"));
          const NodeId k0 = layer("AES-128 key schedule", "Round key 0"), k10 = layer("AES-128 key schedule", "Round key 10"), kn = layer("AES-128 key schedule", "Round key of this round"); p.graph.find(k0)->setLocal(1, toBytes("0")); p.graph.find(k10)->setLocal(1, toBytes("10"));
          const NodeId x0 = add("XOR", "AddRoundKey"), sub = layer("S-box", "SubBytes"), shift = layer("ShiftRows", "ShiftRows"), mix = layer("MixColumns", "MixColumns"), xn = add("XOR", "AddRoundKey"), sub10 = layer("S-box", "SubBytes"), shift10 = layer("ShiftRows", "ShiftRows"), x10 = add("XOR", "AddRoundKey"), result = add("Hex", "Ciphertext");
          const NodeId real = add("AES Encrypt", "The built-in AES"), same = add("Compare", "Are they the same?"); pick(real, "ECB"); p.graph.find(real)->setToggle(0, false);
          const auto wire = [&](NodeId a, NodeId b, int port) { const bool ok = p.graph.connect(a, 0, b, port); if (!ok) std::printf("no wire %d -> %d port %d\n", a, b, port); CHECK(ok); };
          wire(text, start, 0); wire(start, x0, 0); wire(k, k0, 0); wire(k, k10, 0); wire(k, kn, 0); wire(k0, x0, 1); wire(x0, sub, 0); wire(sub, shift, 0); wire(shift, mix, 0); wire(mix, xn, 0); wire(kn, xn, 1);
          wire(xn, sub10, 0); wire(sub10, shift10, 0); wire(shift10, x10, 0); wire(k10, x10, 1); wire(x10, result, 0); wire(text, real, 0); wire(k, real, 1); wire(result, same, 0); wire(real, same, 1);
          const NodeId group = makeGroup(p.graph, p.nodes, {sub, shift, mix, kn, xn}, types).id; p.graph.find(group)->setName("Rounds 1 to 9");
          const auto inside = [&](NodeId id) { for (auto& n : p.nodes) if (n.id == id) n.group = group; return id; };
          const NodeId prev = inside(add("Previous Round", "State from the round before")), count = inside(add("Round Number", "Counts from 0")), one = inside(add("Math", "Round keys count from 1")); pick(prev, "State"); p.graph.find(one)->setLocal(1, toBytes("1"));
          const Link into = *p.graph.linkTo(sub, 0); p.graph.disconnect(sub, 0); CHECK(p.graph.connect(into.from, into.fromPort, prev, 0)); wire(prev, sub, 0); wire(xn, prev, 1); wire(count, one, 0); wire(one, kn, 1);
          const NodeId inEnd = endOf(p.graph, p.nodes, group, GroupRole::Inputs), outEnd = endOf(p.graph, p.nodes, group, GroupRole::Outputs); p.graph.find(outEnd)->setChoice(0, 1); p.graph.find(outEnd)->setNumber(0, 9);
          p.graph.find(inEnd)->setInputLabel(into.fromPort, "state"); p.graph.find(inEnd)->setInputLabel(p.graph.linkTo(kn, 0)->fromPort, "key"); p.graph.find(outEnd)->setInputLabel(p.graph.linkTo(outEnd, 0) ? 0 : 1, "state");
          editor.applyProject(std::move(p)); frame(5);
          const auto settle = [&] { for (int i = 0; i < 300; ++i) { frame(2); if (std::none_of(g.nodes().begin(), g.nodes().end(), [](auto& n) { return n.second->busy(); })) break; usleep(10000); } frame(3); };
          const auto frameView = [&](const char* note) { editor.selection_.clear(); editor.arrangeNodes(); frame(3); float right = -1e9f, bottom = -1e9f, left = 1e9f, top = 1e9f; for (auto& q : editor.placed_) { if (!editor.shown(q)) continue; const auto l = layoutNode(editor.viewOf(q), editor.theme_, q.pos, 1.0f).frame; left = std::min(left, l.min.x); top = std::min(top, l.min.y); right = std::max(right, l.max.x); bottom = std::max(bottom, l.max.y); } noteAt(left - 40, top - 130, int(right - left + 80), int(bottom - top + 170), note); frame(3); };
          settle(); editor.showGroup(group); frame(3); frameView("One round of AES. The group runs it nine times, and Previous Round carries the state over.\nSelect a Function node to read or change its code: edit the S-box or drop MixColumns to design your own cipher.");
          editor.showGroup(0); frame(3); settle(); frameView("AES-128 built from its layers.\nThe state is a 4x4 matrix of bytes. The first key is added here, nine full rounds run in the group, and the last round has no MixColumns.\nThe last node compares the result with the built-in AES. Double-click the group to look inside."); settle();
          for (auto& [id, n] : g.nodes()) if (!n->error().empty()) std::printf("%s: %s\n", n->name().c_str(), n->error().c_str());
          std::printf("compare: %s\n", g.find(same)->status().c_str()); CHECK(g.find(same)->outputValue(0) == boolBytes(true) && g.find(result)->outputValue(0) == *parseHex("3925841d02dc09fbdc118597196a0b32")); }
        emit("Build AES from its layers", "State, Function and Repeat nodes against the built-in AES");
        // Mẫu nonce: đổi nonce của một bên thì không còn đọc được.

        code += "    };\n    return all;\n}\n"; if (failures == 0) std::ofstream("samples.cpp") << code; std::printf("%zu bytes\n", code.size());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
