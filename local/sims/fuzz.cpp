#include "project/change_type.h"
#include "project/samples.h"
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <random>
#include <csignal>
#include <execinfo.h>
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
        static float applied = 1.0f; if (const float wanted = E->interfaceSize(); wanted != applied) { applyScale(wanted); applied = wanted; }
        ImGui_ImplNullRender_NewFrame();
        ImGui_ImplNullPlatform_NewFrame();
        ImGui::NewFrame();
        E->frame(applied);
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

static void crashed(int sig) { void* f[60]; const int n = backtrace(f, 60); std::fflush(stdout); backtrace_symbols_fd(f, n, 1); std::signal(sig, SIG_DFL); raise(sig); }

int main()
{
    for (int sig : {SIGSEGV, SIGABRT, SIGILL, SIGFPE, SIGTRAP}) std::signal(sig, crashed);
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontDefaultVector();
    ImGui_ImplNullPlatform_Init();
    ImGui_ImplNullRender_Init();
    {
        applyStyle(); Editor editor(builtinNodes(), "cfg/fuzz/settings.json");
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
        // Thao tác ngẫu nhiên. fuzz.bin SEED SECONDS; chạy qua local/tools/fuzz.sh. Không bao giờ gõ '/' hay '.', để không đụng tới file bên ngoài.
        const unsigned seed = std::getenv("SEED") ? std::strtoul(std::getenv("SEED"), nullptr, 10) : 1;
        const double seconds = std::getenv("SECONDS_") ? std::atof(std::getenv("SECONDS_")) : 10;
        std::mt19937 rng(seed);
        const auto r = [&](int n) { return n <= 0 ? 0 : int(rng() % unsigned(n)); };
        auto& io = ImGui::GetIO();
        long long step = 0;
        const auto say = [&](const char* what) { std::printf("%lld %s\n", step, what); };
        const auto screen = [&] { return ImVec2(float(r(1920)), float(r(1080))); };
        const auto anyNode = [&]() -> NodeId { return editor.placed_.empty() ? 0 : editor.placed_[r((int)editor.placed_.size())].id; };
        const auto shownNode = [&]() -> NodeId { std::vector<NodeId> ids; for (auto& p : editor.placed_) if (editor.shown(p)) ids.push_back(p.id); return ids.empty() ? 0 : ids[r((int)ids.size())]; };
        const auto lay = [&](NodeId id) { return layoutNode(editor.viewOf(editor.placedOf(id)), editor.theme_, at(id), editor.worldScale()); };
        // Một điểm đáng bấm: trong node, trên port, hoặc bất kỳ đâu.
        const auto target = [&]() -> ImVec2 {
            const NodeId id = shownNode(); if (id == 0 || r(4) == 0) return screen();
            const auto l = lay(id); const auto v = editor.viewOf(editor.placedOf(id)); const int kind = r(3);
            if (kind < 2) { const bool in = kind == 0; const int n = portCount(v, in); if (n > 0) return portPos(l, in, r(n)); }
            return ImVec2(l.frame.min.x + r(100) / 100.0f * (l.frame.max.x - l.frame.min.x), l.frame.min.y + r(100) / 100.0f * (l.frame.max.y - l.frame.min.y)); };
        const auto text = [&] { static const char* bits[] = {"0", "1", "7", "16", "255", "-1", "ff", "zz", " ", "\n", "a", "size: u16be\nbody: size", "99999999999999999999", "\xC3\xA9", "\xFF", ",", "\"", "true", "password", "3"}; std::string s; for (int i = r(5); i >= 0; --i) s += bits[r(20)]; return s; };
        const auto exported = [&](Project& p) { return exportProject(p, builtinNodes()); };
        const std::vector<ImGuiKey> keys = {ImGuiKey_Delete, ImGuiKey_Backspace, ImGuiKey_Enter, ImGuiKey_Escape, ImGuiKey_Tab, ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_Home, ImGuiKey_End, ImGuiKey_F, ImGuiKey_F2, ImGuiKey_Space, ImGuiKey_PageDown, ImGuiKey_F1};
        const std::vector<ImGuiKey> ctrls = {ImGuiKey_A, ImGuiKey_B, ImGuiKey_B, ImGuiKey_C, ImGuiKey_X, ImGuiKey_V, ImGuiKey_Z, ImGuiKey_Z, ImGuiKey_Y, ImGuiKey_G, ImGuiKey_L, ImGuiKey_P, ImGuiKey_N, ImGuiKey_D};
        const auto press = [&](ImGuiKey k) { io.AddKeyEvent(k, true); frame(1); io.AddKeyEvent(k, false); frame(1); };
        const auto t0 = std::chrono::steady_clock::now();
        const auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
        for (; elapsed() < seconds; ++step) {
            switch (r(51)) {
            case 0: case 1: case 2: { const int t = r((int)builtinNodes().size()); if (editor.placed_.size() > 60 || builtinNodes()[t].group.empty()) break; say(("add " + builtinNodes()[t].name).c_str()); editor.addNode(t, ImVec2(float(r(1200)), float(r(800)))); frame(1); break; }
            case 3: case 4: case 5: { say("wire"); const NodeId a = shownNode(), b = shownNode(); if (!a) break; const auto v = editor.viewOf(editor.placedOf(a)), w = editor.viewOf(editor.placedOf(b)); if (portCount(v, false) == 0 || portCount(w, true) == 0) break; const ImVec2 p = portPos(lay(a), false, r(portCount(v, false))), q = portPos(lay(b), true, r(portCount(w, true))); move(p.x, p.y); down(); move(q.x, q.y); up(); break; }
            case 6: { const auto& n = g.nodes(); if (n.empty()) break; const NodeId a = anyNode(), b = anyNode(); if (g.find(a)->outputs().empty() || g.find(b)->inputs().empty()) break; const int i = r((int)g.find(a)->outputs().size()), j = r((int)g.find(b)->inputs().size()); if (editor.placedOf(boxOf(g, editor.placed_, a, false)).group == editor.placedOf(boxOf(g, editor.placed_, b, true)).group && g.canConnect(a, i, b, j)) { say("connect"); CHECK(g.connect(a, i, b, j)); frame(1); } break; }
            case 7: case 8: { say("click"); const ImVec2 p = target(); move(p.x, p.y); down(); up(); break; }
            case 9: { say("double click"); const ImVec2 p = target(); move(p.x, p.y); for (int i = 0; i < 2; ++i) { io.AddMouseButtonEvent(0, true); frame(1); io.AddMouseButtonEvent(0, false); frame(1); } break; }
            case 10: { say("right click"); const ImVec2 p = target(); move(p.x, p.y); io.AddMouseButtonEvent(1, true); frame(1); io.AddMouseButtonEvent(1, false); frame(3); if (r(3) != 0 && popup()) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack.back().Window; if (w) { move(w->Pos.x + 20 + r(80), w->Pos.y + r(std::max(1, (int)w->Size.y))); down(); up(); frame(2); } } break; }
            case 11: case 12: { say("drag"); const ImVec2 p = target(), q = r(2) ? target() : screen(); const bool shift = r(5) == 0; if (shift) io.AddKeyEvent(ImGuiMod_Shift, true); move(p.x, p.y); down(); move((p.x + q.x) / 2, (p.y + q.y) / 2); if (r(6) == 0) press(keys[r((int)keys.size())]); move(q.x, q.y); up(); if (shift) io.AddKeyEvent(ImGuiMod_Shift, false); break; }
            case 13: { say("wheel"); const ImVec2 p = target(); move(p.x, p.y); io.AddMouseWheelEvent(0, float(r(7) - 3)); frame(1); break; }
            case 14: { const ImGuiKey k = keys[r((int)keys.size())]; say(ImGui::GetKeyName(k)); const bool shift = r(4) == 0; if (shift) io.AddKeyEvent(ImGuiMod_Shift, true); press(k); if (shift) io.AddKeyEvent(ImGuiMod_Shift, false); frame(1); break; }
            case 15: case 16: { const ImGuiKey k = ctrls[r((int)ctrls.size())]; say((std::string("ctrl ") + ImGui::GetKeyName(k)).c_str()); ctrl(k, r(4) == 0); break; }
            case 17: { const std::string s = text(); say("type"); if (s.find('/') == std::string::npos) { io.AddInputCharactersUTF8(s.c_str()); frame(2); } if (r(3) == 0) ImGui::SetClipboardText(s.c_str()); break; }
            case 18: { const NodeId id = anyNode(); if (!id) break; Node& n = *g.find(id); say(("edit " + n.title()).c_str()); const bool writes = n.title() == "Write File"; if (!n.choices().empty()) { const int c = r((int)n.choices().size()); n.setChoice(c, r((int)n.choices()[c].options.size())); } if (!n.toggles().empty() && !writes) { const int t = r((int)n.toggles().size()); n.setToggle(t, r(2)); } if (!n.numbers().empty()) { const int k = r((int)n.numbers().size()); n.setNumber(k, r(3) == 0 ? std::nullopt : std::optional<std::int64_t>(r(6) == 0 ? -r(100) : r(60))); } if (!n.inputs().empty() && !writes) { const int i = r((int)n.inputs().size()); n.setLocal(i, r(6) == 0 ? Bytes(r(5000), std::uint8_t(r(256))) : n.inputs()[i].type == ValueType::Number ? toBytes(std::to_string(r(80) - 5)) : toBytes(text())); } frame(1); break; }
            case 19: { if (popup()) break; say("group"); editor.selection_.clear(); for (auto& p : editor.placed_) if (editor.shown(p) && r(3) == 0) editor.selection_.insert(p.id); if (editor.canGroup() && !editor.selection_.empty()) { if (r(4)) editor.groupSelected(); else editor.ungroupSelected(); } frame(2); break; }
            case 20: { say("panel"); ImGuiWindow* w = ImGui::FindWindowByName(r(3) ? "Properties" : r(2) ? "Library" : "Footer"); if (!w || !w->Active) break; move(w->Pos.x + r(std::max(1, (int)w->Size.x)), w->Pos.y + r(std::max(1, (int)w->Size.y))); down(); if (r(3) == 0) { const ImVec2 q = screen(); move(q.x, q.y); } up(); break; }
            case 21: { if (popup()) { say("in popup"); ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack.back().Window; if (w) { move(w->Pos.x + r(std::max(1, (int)w->Size.x)), w->Pos.y + r(std::max(1, (int)w->Size.y))); down(); if (r(3) == 0) { const ImVec2 q = screen(); move(q.x, q.y); } up(); } if (r(3) == 0) press(ImGuiKey_Escape); } else { const NodeId id = anyNode(); if (!id) break; const Node& n = *g.find(id); say("viewer"); const int kind = r(3); if (kind == 0 && n.groupRole() == GroupRole::Shell) editor.openViewer({Editor::ViewerKind::Rounds, id}); else if (kind == 1 && n.comparesInputs()) editor.openViewer({Editor::ViewerKind::Diff, id}); else if (!n.outputs().empty() && n.groupRole() != GroupRole::Shell) editor.openViewer({Editor::ViewerKind::Bytes, id, false, r((int)n.outputs().size())}, Editor::BytesPage(r(3))); frame(4); } break; }
            case 22: { if (popup()) break; say("history"); if (r(2)) editor.undo(); else editor.redo(); frame(1); break; }
            case 23: {  // Lưu, mở lại rồi lưu nữa phải cho cùng một file; file hỏng thì hoặc mở được hoặc báo lỗi.
                say("round trip");
                for (const auto& [id, n] : g.nodes()) {
                    const auto good = [&](const char* what, const std::string& t) { if (!isUtf8(toBytes(t))) { std::printf("BROKEN TEXT %s of %s, status '%s', error '%s'\n", what, n->title().c_str(), n->status().c_str(), n->error().c_str()); CHECK(false); } };
                    good("name", n->name());
                    for (const auto& i : n->inputs()) good("input", i.label);
                    for (const auto& o : n->outputs()) good("output", o.label);
                    for (const auto& c : n->choices()) good("choice", c.value());
                }
                const std::string one = editor.projectText(); std::string two, three;
                try { Project p = importProject(one, builtinNodes()); two = exported(p); Project q = importProject(two, builtinNodes()); three = exported(q); CHECK(two == three); }
                catch (const std::exception& e) { std::printf("  cannot open own project: %s\n", e.what()); ++failures; std::ofstream("own.json") << one; }
                std::string bad = one; for (int i = r(4); i >= 0 && !bad.empty(); --i) { const int at0 = r((int)bad.size()); switch (r(4)) { case 0: bad[at0] = char('0' + r(10)); break; case 1: bad.erase(at0, r(40)); break; case 2: { const int from = r((int)bad.size()); bad.insert(at0, bad.substr(from, r(200))); break; } default: { const std::size_t d = bad.find_first_of("0123456789", at0); if (d != std::string::npos) bad.replace(d, 1, r(2) ? "-1" : "99999"); } } }
                try { Project p = importProject(bad, builtinNodes()); if (r(4) == 0) { std::ofstream("bad.json") << bad; say("  open damaged"); editor.applyProject(std::move(p)); frame(3); } } catch (const std::exception&) {}
                break; }
            case 24: { if (r(3) || popup()) break; say("sample or new"); if (r(3) == 0) editor.applyProject(Project{}); else editor.openSample(r((int)samples().size())); frame(2); if (editor.pending_) { if (r(3)) editor.finishPending(); else editor.cancelPending(); } frame(2); break; }
            case 26: case 27: { if (popup()) break; std::vector<Link> seen; for (const Link& l : g.links()) if (editor.shown(editor.placedOf(boxOf(g, editor.placed_, l.from, false)))) seen.push_back(l); if (seen.empty()) break;
                const Link l = seen[r((int)seen.size())]; const ImVec2 a = portPos(lay(boxOf(g, editor.placed_, l.from, false)), false, l.fromPort), b = portPos(lay(boxOf(g, editor.placed_, l.to, true)), true, l.toPort); const ImVec2 m(b.x - 14, b.y); (void)a;
                say("wire menu"); move(m.x, m.y); frame(1); io.AddMouseButtonEvent(1, true); frame(1); io.AddMouseButtonEvent(1, false); frame(3); if (editor.menuWire_) say("  opened");
                if (popup()) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack.back().Window; const int row = r(6); if (w) { move(w->Pos.x + 30, w->Pos.y + 10 + (r(2) ? 8 : row * 22)); down(); up(); frame(2); } if (editor.addInto_ && r(4)) { static const char* names[] = {"encode", "hash", "text", "hex", "slice", "find", "concat"}; io.AddInputCharactersUTF8(names[r(7)]); frame(2); press(ImGuiKey_Enter); frame(2); say("  inserted"); } }
                break; }
            case 28: { const NodeId id = shownNode(); if (popup() || !id) break; std::vector<int> fit; for (int i = 0; i < (int)builtinNodes().size(); ++i) if (!builtinNodes()[i].group.empty() && canChangeType(g, id, builtinNodes()[i].make())) fit.push_back(i); if (fit.empty()) break; const int t = fit[r((int)fit.size())]; say(("change " + g.find(id)->title() + " to " + builtinNodes()[t].name).c_str()); editor.changing_ = id; editor.addFromMenu(t); editor.changing_ = 0; frame(2); break; }
            case 29: { const NodeId id = anyNode(); if (popup() || !id || g.find(id)->outputs().empty()) break; say("inspect"); editor.openViewer({Editor::ViewerKind::Bytes, id, false, r((int)g.find(id)->outputs().size())}, Editor::BytesPage(r(7))); frame(2); editor.bytes_.pictureWidth = 8 + r(600); editor.bytes_.pictureDot = 3 + r(10); editor.bytes_.pictureByKind = r(2); editor.bytes_.columnWidth = 1 + r(300); frame(2); break; }
            case 30: { if (r(4)) break; say("size"); editor.settings_.size = interfaceSizes[r(8)]; frame(2); break; }
            case 34: { const NodeId id = shownNode(); if (popup() || !id || g.find(id)->outputs().empty()) break; const int o = r((int)g.find(id)->outputs().size()); if (r(2)) { if (g.find(id)->sharedOutput(o)) editor.remembered_[{id, o}] = g.find(id)->sharedOutput(o); } else if (editor.remembered_.contains({id, o})) { say("changes"); editor.openViewer({Editor::ViewerKind::Changes, id, false, o}); frame(3); } break; }
            case 33: { if (popup()) break; say("panel edge"); const bool lib = r(2); ImGuiWindow* w = ImGui::FindWindowByName(lib ? "Left edge" : "Right edge"); if (!w || !w->WasActive) break; const float x0 = w->Pos.x + 2, y0 = 200.0f + r(600); drag(x0, y0, float(r(1920)), y0); break; }
            case 32: { const NodeId id = shownNode(); if (popup() || !id) break; const NodeView v = editor.viewOf(editor.placedOf(id)); const bool input = r(2); const int n = portCount(v, input); if (n == 0) break; say("port menu");
                editor.menuPort_ = Editor::PortHover{id, input, r(n), 0}; editor.compareWith_ = r(2) ? editor.compareWith_ : std::optional<Editor::PortRef>(Editor::PortRef{shownNode(), 0});
                const ImVec2 p = portPos(layoutNode(v, editor.theme_, at(id), editor.worldScale()), input, editor.menuPort_->port); move(p.x, p.y); ImGui::GetIO().AddMouseButtonEvent(1, true); frame(2); ImGui::GetIO().AddMouseButtonEvent(1, false); frame(3);
                if (popup() && r(3)) { ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack.back().Window; if (w) { move(w->Pos.x + 30, w->Pos.y + r(std::max(1, (int)w->Size.y))); down(); up(); } }
                if (r(3) == 0) { const NodeId other = shownNode(); if (editor.comparable({id, 0}, {other, 0}) && !popup()) editor.comparePorts({id, 0}, {other, 0}); frame(2); } break; }
            case 35: { if (popup()) break; say("jump in history"); if (r(2)) { editor.goToStep(r((int)editor.history_.size() + 1)); frame(1); } else { editor.openHistory_ = true; frame(3); } break; }
            case 36: { if (!editor.viewer_ || editor.viewer_->kind != Editor::ViewerKind::Bytes || editor.viewer_->node == 0) break; const Bytes data = editor.portData(editor.viewer_->node, editor.viewer_->input, editor.viewer_->port); if (data.empty()) break;
                const std::size_t begin = r((int)std::min<std::size_t>(data.size(), 5000)), size = 1 + r((int)std::min<std::size_t>(data.size() - begin, 40));
                if (r(4)) { say("mark"); editor.viewedMarks(true)->push_back({begin, size, text(), r(markColors)}); frame(2); break; }
                if (!editor.viewedOutput()) break; say("cut"); if (r(2)) editor.sliceSelection(begin, size); else if (auto* m = editor.viewedMarks(false); m && !m->empty()) editor.unpackMarks(layoutOf(*m, data.size()).text); frame(3); break; }
            case 37: { if (popup()) break; say("picture"); editor.wantPicture_ = true; frame(1); if (const auto made = editor.takePicture()) { CHECK(made->width > 0 && made->width <= 16001 && made->height > 0 && made->height <= 16001); } frame(1); break; }
            case 40: { if (popup()) break; say("find data"); editor.findText_ = r(2) ? "a" : text(); editor.openFind_ = true; frame(3); if (r(2)) { io.AddKeyEvent(ImGuiKey_Enter, true); frame(1); io.AddKeyEvent(ImGuiKey_Enter, false); frame(3); } break; }
            case 41: { const NodeId id = shownNode(); if (popup() || !id) break; editor.selection_ = {id}; if (r(2)) { say("select connected"); editor.selectConnected(r(2)); } if (r(3) == 0 && editor.canGroup()) { say("delete and reconnect"); editor.removeSelected(true); } frame(2); break; }
            case 43: say("report"); editor.copyReport(); break;
            case 46: { say("walk"); static constexpr ImGuiKey ways[] = {ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_UpArrow, ImGuiKey_DownArrow}; if (editor.selection_.size() != 1 && !popup()) if (const NodeId id = shownNode()) editor.selection_ = {id}; for (int n = r(5); n >= 0; --n) { const ImGuiKey way = ways[r(4)]; io.AddKeyEvent(ImGuiMod_Ctrl, true); io.AddKeyEvent(way, true); frame(1); io.AddKeyEvent(way, false); io.AddKeyEvent(ImGuiMod_Ctrl, false); frame(1); } for (const NodeId id : editor.selection_) CHECK(editor.shown(editor.placedOf(id)) || popup()); break; }
            case 47: { if (popup() || editor.placed_.empty()) break; say("compare table"); for (int n = 1 + r(6); n > 0; --n) if (const NodeId id = shownNode()) editor.selection_.insert(id); editor.openCompare(); frame(3); if (editor.viewer_ && r(2)) if (ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack.back().Window) { move(w->Pos.x + r(std::max(1, (int)w->Size.x)), w->Pos.y + r(200)); down(); up(); frame(3); } break; }
            case 48: { if (popup()) break; say("save report"); editor.askPicture(r(3)); frame(1); if (const auto made = editor.takePicture()) editor.savePicture(Bytes(12, 0), 2, 2); if (!editor.report_.empty()) { editor.dialogPurpose_ = Editor::DialogPurpose::SaveReport; editor.finishDialog(r(4) ? "report.md" : "missing/report.md"); CHECK(editor.report_.empty() && editor.exported_.empty()); } frame(1); break; }
            case 49: { if (popup() || editor.placed_.size() > 60) break; say("crib"); NodeId id = 0; for (auto& p : editor.placed_) if (editor.shown(p) && g.find(p.id)->keepsGuesses()) id = p.id; if (!id) { editor.addNode(editor.typeNamed("Crib Drag"), ImVec2(r(900), r(700))); id = editor.placed_.back().id; }
                for (int i = 0; i < 2 && i < (int)g.find(id)->inputs().size(); ++i) if (!g.linkTo(id, i) && r(2)) { Bytes data((size_t)r(200)); for (auto& b : data) b = std::uint8_t(r(256)); g.find(id)->setLocal(i, data); } frame(2);
                editor.openViewer({Editor::ViewerKind::Crib, id}); frame(3); static constexpr ImGuiKey keys[] = {ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_Tab, ImGuiKey_Backspace, ImGuiKey_Delete, ImGuiKey_Home, ImGuiKey_End};
                for (int n = r(20); n > 0; --n) { if (r(2)) io.AddInputCharacter(r(9) ? 32 + (unsigned)r(95) : 0xE9); else { const ImGuiKey k = keys[r(9)]; io.AddKeyEvent(k, true); frame(1); io.AddKeyEvent(k, false); } if (r(8) == 0 && ImGui::GetCurrentContext()->OpenPopupStack.Size) if (ImGuiWindow* w = ImGui::GetCurrentContext()->OpenPopupStack.back().Window) { move(w->Pos.x + r(std::max(1, (int)w->Size.x)), w->Pos.y + 40 + r(std::max(1, (int)w->Size.y - 40))); down(); up(); } frame(1); } break; }
            case 50: { if (!editor.viewer_ || (editor.viewer_->kind != Editor::ViewerKind::Diff && editor.viewer_->kind != Editor::ViewerKind::Changes)) { if (popup()) break; NodeId id = 0; for (auto& p : editor.placed_) if (editor.shown(p) && g.find(p.id)->comparesInputs()) id = p.id; if (!id) break; editor.openViewer({Editor::ViewerKind::Diff, id}); frame(3); }
                say("byte counts"); for (int i = 0; i < ImGui::GetCurrentContext()->TabBars.GetMapSize(); ++i) if (auto* t = ImGui::GetCurrentContext()->TabBars.TryGetMapData(i); t && t->Tabs.Size == 2) t->NextSelectedTabId = t->Tabs[r(2)].ID; frame(2); move((float)r(1900), (float)r(1000)); break; }
            case 44: if (!editor.selection_.empty()) { say("same type"); editor.selectSameType(); } break;
            case 45: { if (editor.placed_.empty()) break; const NodeId id = editor.placed_[(size_t)r((int)editor.placed_.size())].id; if (!g.find(id) || editor.isNote(id) || g.find(id)->outputs().empty() || g.find(id)->groupRole() != GroupRole::None || !editor.shown(editor.placedOf(id)) || popup()) break; const Bytes value = g.find(id)->outputValue(0); if (value.empty()) break; say("patch"); editor.openViewer({Editor::ViewerKind::Bytes, id, false, 0}, Editor::BytesPage::Bytes); frame(3); if (editor.viewer_ && editor.viewedOutput()) editor.patchSelection((size_t)r((int)std::min<size_t>(value.size(), 1000)), Bytes((size_t)r(5), 7)); frame(3); break; }
            case 42: { const NodeId id = shownNode(); if (popup() || !id || editor.placed_.size() > 60) break; const NodeView v = editor.viewOf(editor.placedOf(id)); const int n = portCount(v, false); if (!n) break; const int o = r(n); const ValueType t = portType(v, false, o); if (v.out.outputValue(o).empty() || (t != ValueType::Bytes && t != ValueType::Text)) break; say("keep value"); editor.keepValue({id, o}); frame(2); break; }
            case 38: { say("wire values"); editor.settings_.wireValues = !editor.settings_.wireValues; frame(1); break; }
            case 39: { const std::string file = "watched" + std::to_string(r(3)) + ".bin"; if (r(3) == 0) { std::error_code ec; std::filesystem::remove(file, ec); } else std::ofstream(file) << text(); if (r(3)) break; say("read"); if (popup() || editor.placed_.size() > 60) break;
                editor.addNode(editor.typeNamed("Read File"), ImVec2(r(900), r(700))); Node& n = *g.find(editor.placed_.back().id); n.setLocal(0, toBytes(file)); n.setToggle(0, r(2)); frame(1); break; }
            case 31: { if (popup()) break; say("slow nodes"); editor.openSlowNodes_ = true; frame(3); break; }
            default: { if (r(3) == 0) { say("settings"); editor.settings_.wire = WireStyle(r(4)); editor.settings_.flow = FlowMode(r(3)); editor.settings_.snapNodes = r(2); editor.settings_.insertOnWire = r(2); } else if (const NodeId id = shownNode()) { say("watch"); editor.watched_.push_back({id, r(3)}); if (editor.watched_.size() > 6) editor.watched_.erase(editor.watched_.begin()); editor.selection_ = {id}; if (r(4) == 0) editor.collapseSelected(); } frame(1); break; }
            }
            if (editor.closed()) { say("closed"); break; }
            if (failures > 5) break;
            // Mọi thứ phải khớp nhau: vị trí và graph có cùng các node, dây trỏ tới port có thật.
            CHECK(editor.placed_.size() == g.nodes().size()); for (auto& p : editor.placed_) CHECK(g.find(p.id) != nullptr); for (NodeId id : editor.selection_) CHECK(g.find(id) != nullptr);
            for (const Link& l : g.links()) CHECK(g.find(l.from) && g.find(l.to) && l.fromPort < (int)g.find(l.from)->outputs().size() && l.toPort < (int)g.find(l.to)->inputs().size());
        }
        std::printf("%lld steps, %zu nodes at the end\n", step, g.nodes().size());
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
    std::printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
    return failures != 0;
}
