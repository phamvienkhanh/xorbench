#pragma once

#include <algorithm>
#include <array>
#include <iterator>

#include "core/value.h"
#include "imgui.h"
#include "project/settings.h"

// Toàn bộ màu và kích thước của giao diện. Thêm theme mới = thêm một hàm trả về Theme,
// một dòng trong `themes` và một giá trị cuối ThemeId.
struct Theme {
    ImU32 panelBg;
    ImU32 canvasBg;
    ImU32 gridLine;

    ImU32 nodeBg;
    ImU32 headerBg;
    ImU32 border;
    ImU32 borderSelected;
    ImU32 glowSelected;
    ImU32 shadow;  // một lớp bóng; vẽ chồng nhiều lớp

    ImU32 titleText;
    ImU32 labelText;
    ImU32 previewBg;
    ImU32 previewText;

    ImU32 error;  // viền và dấu "!"
    ImU32 errorBg;
    ImU32 errorText;

    ImU32 portBytes;
    ImU32 portText;
    ImU32 portBool;
    ImU32 portNumber;
    ImU32 portState;

    ImU32 valueTrue;
    ImU32 valueFalse;

    std::array<ImU32, 69> accents;  // màu riêng của từng loại node, theo thứ tự trong thư viện

    // Kích thước tính bằng pixel ở scale 1.
    float nodeWidth;
    float rounding;
    float headerHeight;
    float rowHeight;
    float padding;
    float portRadius;
    float borderThickness;
    float selectedThickness;
    float wireThickness;
    float gridSpacing;
    float titleSize;
    float textSize;
    float buttonHeight;
    float hexCellWidth;
    float hexCellHeight;
    float snapRadius;  // dây đang kéo tự hút vào port trong khoảng này
    float glowRadius;  // port nhận được dây bắt đầu phát sáng
    float minimapWidth;
    float minimapHeight;
    float footerHeight;

    ImU32 portColor(ValueType type) const
    {
        switch (type) {
        case ValueType::Text:
            return portText;
        case ValueType::Bool:
            return portBool;
        case ValueType::Number:
            return portNumber;
        case ValueType::State:
            return portState;
        case ValueType::None:
            return previewText;
        default:
            return portBytes;
        }
    }
    ImU32 accent(int type) const { return accents[static_cast<std::size_t>(type) % accents.size()]; }
};

// Theo thứ tự của ThemeId.
struct ThemeEntry {
    const char* name;
    Theme (*make)();
};
extern const std::array<ThemeEntry, static_cast<std::size_t>(ThemeId::Light) + 1> themes;

inline ImU32 withAlpha(ImU32 color, int alpha)
{
    return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
}

// Kích thước của các widget ImGui. Gọi một lần, trước ScaleAllSizes().
void applyStyle();

// Cỡ chữ và mọi khoảng cách của widget ImGui. Gọi giữa hai frame; màu giữ nguyên.
void applyScale(float scale);

// Màu của các widget ImGui. Gọi lại mỗi khi đổi theme.
void applyColors(const Theme& theme);
