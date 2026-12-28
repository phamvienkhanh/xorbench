// Các trạng thái cần xem, chạy trong main() của screens.cpp.
const auto wait = [&](int n) { for (int i = 0; i < n; ++i) { frame(1); std::this_thread::sleep_for(std::chrono::milliseconds(8)); } };
const auto click = [&](float x, float y) { auto& io = ImGui::GetIO(); io.AddMousePosEvent(x, y); frame(2); io.AddMouseButtonEvent(0, true); frame(2); io.AddMouseButtonEvent(0, false); frame(3); };
wait(3); editor.openSample(2); wait(30);
{ std::set<NodeId> all; for (const auto& p : editor.placed_) if (editor.shown(p)) all.insert(p.id); editor.selection_ = all; }
std::string plain; while (plain.size() < 1500) plain += "Attack the north gate at dawn, then wait for the signal. ";
Bytes xored = toBytes(plain); for (std::size_t i = 0; i < xored.size(); ++i) xored[i] ^= std::uint8_t(0x5A);
for (const int theme : {0, 1, 2, 3, 4, 5}) {
    if (theme >= int(std::size(themes))) break;
    editor.settings_.theme = ThemeId(theme); editor.applyTheme(); const std::string name = themes[theme].name;
    if (theme == 0) { editor.openCompare(); wait(5); shot("compare_" + name); closePopup(); }
    if (theme == 0) { const NodeId a = make("Text", 40, 900), b = make("Hex", 40, 1200), c = make("Compare", 400, 900); g.find(a)->setLocal(0, toBytes(plain)); g.find(b)->setLocal(0, xored); g.connect(a, 0, c, 0); g.connect(b, 0, c, 1); }
    editor.openViewer({Editor::ViewerKind::Diff, editor.placed_.back().id}); wait(5);
    ImGuiTabBar* bar = nullptr; for (int i = 0; i < ImGui::GetCurrentContext()->TabBars.GetMapSize(); ++i) if (auto* t = ImGui::GetCurrentContext()->TabBars.TryGetMapData(i); t && t->Tabs.Size == 2) bar = t;
    click(bar->BarRect.Min.x + bar->Tabs[1].Offset + 10, bar->BarRect.GetCenter().y);
    if (theme == 0) { ImGui::GetIO().AddMousePosEvent(520, 450); }
    wait(5); shot("shares_" + name); closePopup(); wait(2);
}
