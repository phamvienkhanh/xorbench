#pragma once

#include <array>

#include "core/value.h"
#include "imgui.h"

// Toàn bộ màu và kích thước của giao diện. Thêm theme mới = thêm một hàm trả về Theme.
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

    ImU32 valueTrue;
    ImU32 valueFalse;

    std::array<ImU32, 31> accents;  // màu riêng của từng loại node, theo thứ tự trong thư viện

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
    float libraryWidth;
    float propertiesWidth;
    float snapRadius;  // dây đang kéo tự hút vào port trong khoảng này
    float glowRadius;  // port nhận được dây bắt đầu phát sáng
    float minimapWidth;
    float minimapHeight;

    ImU32 portColor(ValueType type) const
    {
        switch (type) {
        case ValueType::Text:
            return portText;
        case ValueType::Bool:
            return portBool;
        default:
            return portBytes;
        }
    }
    ImU32 accent(int type) const { return accents[static_cast<std::size_t>(type) % accents.size()]; }
};

inline Theme darkTheme()
{
    return Theme{
        .panelBg = IM_COL32(29, 30, 36, 255),
        .canvasBg = IM_COL32(22, 23, 27, 255),
        .gridLine = IM_COL32(255, 255, 255, 10),

        .nodeBg = IM_COL32(37, 39, 46, 255),
        .headerBg = IM_COL32(48, 51, 61, 255),
        .border = IM_COL32(70, 74, 87, 255),
        .borderSelected = IM_COL32(110, 160, 255, 255),
        .glowSelected = IM_COL32(110, 160, 255, 60),
        .shadow = IM_COL32(0, 0, 0, 28),

        .titleText = IM_COL32(236, 238, 243, 255),
        .labelText = IM_COL32(170, 175, 188, 255),
        .previewBg = IM_COL32(26, 27, 32, 255),
        .previewText = IM_COL32(140, 146, 160, 255),

        .error = IM_COL32(240, 90, 90, 255),
        .errorBg = IM_COL32(240, 90, 90, 36),
        .errorText = IM_COL32(255, 160, 160, 255),

        .portBytes = IM_COL32(80, 200, 180, 255),
        .portText = IM_COL32(240, 185, 80, 255),
        .portBool = IM_COL32(195, 140, 250, 255),

        .valueTrue = IM_COL32(110, 210, 130, 255),
        .valueFalse = IM_COL32(240, 110, 110, 255),

        .accents = {IM_COL32(105, 200, 125, 255), IM_COL32(240, 140, 85, 255), IM_COL32(170, 130, 250, 255),
                    IM_COL32(75, 180, 225, 255), IM_COL32(235, 120, 175, 255), IM_COL32(190, 205, 90, 255),
                    IM_COL32(125, 135, 240, 255), IM_COL32(200, 160, 130, 255),
                    IM_COL32(240, 100, 110, 255), IM_COL32(90, 215, 195, 255),
                    // RSA
                    IM_COL32(255, 200, 90, 255), IM_COL32(255, 160, 70, 255), IM_COL32(230, 180, 60, 255),
                    IM_COL32(250, 215, 130, 255), IM_COL32(215, 165, 90, 255),
                    // ECC
                    IM_COL32(130, 200, 255, 255), IM_COL32(100, 165, 255, 255), IM_COL32(150, 180, 250, 255),
                    IM_COL32(110, 205, 235, 255),
                    // Curve25519
                    IM_COL32(200, 150, 255, 255), IM_COL32(225, 130, 245, 255), IM_COL32(180, 165, 255, 255),
                    IM_COL32(240, 150, 225, 255), IM_COL32(205, 175, 240, 255),
                    // Compare
                    IM_COL32(160, 215, 160, 255),
                    // Branch, Select, Check, Logic
                    IM_COL32(245, 125, 150, 255), IM_COL32(120, 190, 200, 255), IM_COL32(215, 200, 120, 255),
                    IM_COL32(175, 155, 235, 255),
                    // Concat, Slice
                    IM_COL32(130, 210, 170, 255), IM_COL32(235, 165, 140, 255)},

        .nodeWidth = 200.0f,
        .rounding = 8.0f,
        .headerHeight = 30.0f,
        .rowHeight = 22.0f,
        .padding = 8.0f,
        .portRadius = 6.0f,
        .borderThickness = 1.0f,
        .selectedThickness = 2.0f,
        .wireThickness = 2.5f,
        .gridSpacing = 24.0f,
        .titleSize = 15.0f,
        .textSize = 13.0f,
        .buttonHeight = 24.0f,
        .hexCellWidth = 23.0f,
        .hexCellHeight = 18.0f,
        .libraryWidth = 230.0f,
        .propertiesWidth = 330.0f,
        .snapRadius = 18.0f,
        .glowRadius = 80.0f,
        .minimapWidth = 180.0f,
        .minimapHeight = 120.0f,
    };
}

inline ImU32 withAlpha(ImU32 color, int alpha)
{
    return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
}

// Áp theme cho các widget của ImGui. Gọi một lần, trước ScaleAllSizes().
inline void applyStyle(const Theme& theme)
{
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(14, 14);
    style.FramePadding = ImVec2(10, 6);
    style.ItemSpacing = ImVec2(8, 8);
    style.FrameRounding = 6.0f;
    style.ChildRounding = 6.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 5.0f;
    style.ScrollbarSize = 10.0f;
    style.FrameBorderSize = 1.0f;

    const auto set = [&](ImGuiCol slot, ImU32 color) { style.Colors[slot] = ImGui::ColorConvertU32ToFloat4(color); };
    set(ImGuiCol_Text, theme.titleText);
    set(ImGuiCol_TextDisabled, theme.previewText);
    set(ImGuiCol_WindowBg, theme.panelBg);
    set(ImGuiCol_PopupBg, theme.nodeBg);
    set(ImGuiCol_Border, theme.border);
    set(ImGuiCol_FrameBg, theme.previewBg);
    set(ImGuiCol_FrameBgHovered, theme.previewBg);
    set(ImGuiCol_FrameBgActive, theme.previewBg);
    set(ImGuiCol_Button, theme.headerBg);
    set(ImGuiCol_ButtonHovered, theme.border);
    set(ImGuiCol_ButtonActive, theme.nodeBg);
    set(ImGuiCol_Header, theme.headerBg);
    set(ImGuiCol_HeaderHovered, theme.headerBg);
    set(ImGuiCol_HeaderActive, theme.border);
    set(ImGuiCol_TitleBgActive, theme.headerBg);
    set(ImGuiCol_CheckMark, theme.borderSelected);
    set(ImGuiCol_TextSelectedBg, withAlpha(theme.borderSelected, 90));
    set(ImGuiCol_DragDropTarget, theme.borderSelected);
    set(ImGuiCol_ScrollbarBg, withAlpha(theme.panelBg, 0));
    set(ImGuiCol_ScrollbarGrab, theme.border);
    set(ImGuiCol_ScrollbarGrabHovered, theme.previewText);
    set(ImGuiCol_ScrollbarGrabActive, theme.labelText);
}
