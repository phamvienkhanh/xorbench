#pragma once

#include <string>
#include <vector>

#include "core/value.h"
#include "editor/theme.h"
#include "editor/wire.h"
#include "imgui.h"

void drawWire(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, ImU32 color, float scale, bool glow = false);

void drawWireWarning(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, float scale);
// Một chấm sáng tại vị trí t (0 = output, 1 = input) trên dây.
void drawFlowDot(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, float t, ImU32 color, float scale, bool faded);

// Phần đầu của dữ liệu, ghi ở giữa dây. Vẽ sau mọi dây, để không dây nào cắt ngang chữ.
struct WireLabel {
    ImVec2 min;  // khung chữ
    ImVec2 max;
    std::string text;
    ImU32 color;
    int alpha;
};
// Thêm chữ cho một dây, lệch khỏi giữa dây nếu chỗ đó đã có chữ khác. Dây ngắn thì chữ ngắn theo; ngắn quá hoặc zoom nhỏ
// quá thì không thêm.
void addWireLabel(std::vector<WireLabel>& labels, const Theme& theme, const std::vector<WirePoint>& path, const Bytes& data, ValueType type,
                  float scale, bool faded);
void drawWireLabel(ImDrawList* draw, const Theme& theme, const WireLabel& label, float scale);
