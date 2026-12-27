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

    std::array<ImU32, 65> accents;  // màu riêng của từng loại node, theo thứ tự trong thư viện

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
        .portNumber = IM_COL32(120, 175, 255, 255),
        .portState = IM_COL32(245, 125, 175, 255),

        .valueTrue = IM_COL32(110, 210, 130, 255),
        .valueFalse = IM_COL32(240, 110, 110, 255),

        .accents = {IM_COL32(105, 200, 125, 255), IM_COL32(240, 140, 85, 255),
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
                    // Branch, Select, Check
                    IM_COL32(245, 125, 150, 255), IM_COL32(120, 190, 200, 255), IM_COL32(215, 200, 120, 255),
                    // AND, OR, XOR, NOT
                    IM_COL32(175, 155, 235, 255), IM_COL32(110, 195, 235, 255), IM_COL32(170, 130, 250, 255),
                    IM_COL32(240, 135, 165, 255),
                    // Concat, Slice
                    IM_COL32(130, 210, 170, 255), IM_COL32(235, 165, 140, 255),
                    // Number to Bytes, Bytes to Number
                    IM_COL32(125, 170, 235, 255), IM_COL32(165, 195, 250, 255),
                    // Unpack
                    IM_COL32(240, 185, 120, 255),
                    // Group, Group Inputs, Group Outputs
                    IM_COL32(150, 160, 185, 255), IM_COL32(150, 160, 185, 255), IM_COL32(150, 160, 185, 255),
                    // Encode, Decode
                    IM_COL32(110, 200, 190, 255), IM_COL32(150, 220, 150, 255),
                    // KDF
                    IM_COL32(220, 140, 200, 255),
                    // ChaCha20 Encrypt, ChaCha20 Decrypt
                    IM_COL32(245, 130, 95, 255), IM_COL32(100, 205, 220, 255),
                    // Length
                    IM_COL32(185, 205, 125, 255),
                    // Pack
                    IM_COL32(225, 170, 100, 255),
                    // Pad, Unpad
                    IM_COL32(170, 185, 235, 255), IM_COL32(215, 160, 200, 255),
                    // Note
                    IM_COL32(235, 205, 110, 255),
                    // Analyze
                    IM_COL32(90, 200, 220, 255),
                    // XOR Crack
                    IM_COL32(245, 120, 150, 255),
                    // Flip Bits
                    IM_COL32(200, 185, 95, 255),
                    // Previous Round
                    IM_COL32(150, 170, 250, 255),
                    // Round Number
                    IM_COL32(120, 205, 175, 255),
                    // Math
                    IM_COL32(240, 160, 90, 255),
                    // Shift
                    IM_COL32(225, 190, 110, 255),
                    // Number to Text
                    IM_COL32(175, 195, 220, 255),
                    // Find, Strings
                    IM_COL32(255, 185, 110, 255), IM_COL32(145, 215, 215, 255),
                    // Detect, Randomness
                    IM_COL32(215, 165, 235, 255), IM_COL32(165, 220, 150, 255),
                    IM_COL32(105, 200, 125, 255), IM_COL32(240, 140, 85, 255),
                    // State, Function
                    IM_COL32(245, 125, 175, 255), IM_COL32(250, 215, 100, 255)},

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
        .snapRadius = 18.0f,
        .glowRadius = 80.0f,
        .minimapWidth = 180.0f,
        .minimapHeight = 120.0f,
        .footerHeight = 28.0f,
    };
}

inline Theme midnightTheme()
{
    Theme t = darkTheme();
    t.panelBg = IM_COL32(17, 20, 32, 255);
    t.canvasBg = IM_COL32(11, 13, 22, 255);
    t.nodeBg = IM_COL32(24, 28, 44, 255);
    t.headerBg = IM_COL32(34, 40, 62, 255);
    t.border = IM_COL32(58, 67, 98, 255);
    t.borderSelected = IM_COL32(90, 200, 250, 255);
    t.glowSelected = IM_COL32(90, 200, 250, 60);
    t.titleText = IM_COL32(230, 235, 248, 255);
    t.labelText = IM_COL32(160, 170, 198, 255);
    t.previewBg = IM_COL32(15, 18, 29, 255);
    t.previewText = IM_COL32(128, 139, 170, 255);
    return t;
}

inline Theme nordTheme()
{
    Theme t = darkTheme();
    t.panelBg = IM_COL32(46, 52, 64, 255);
    t.canvasBg = IM_COL32(39, 44, 54, 255);
    t.nodeBg = IM_COL32(59, 66, 82, 255);
    t.headerBg = IM_COL32(67, 76, 94, 255);
    t.border = IM_COL32(90, 101, 124, 255);
    t.borderSelected = IM_COL32(136, 192, 208, 255);
    t.glowSelected = IM_COL32(136, 192, 208, 60);
    t.titleText = IM_COL32(236, 239, 244, 255);
    t.labelText = IM_COL32(200, 207, 220, 255);
    t.previewBg = IM_COL32(46, 52, 64, 255);
    t.previewText = IM_COL32(170, 180, 200, 255);
    t.error = IM_COL32(224, 120, 130, 255);
    t.errorBg = IM_COL32(224, 120, 130, 36);
    t.errorText = IM_COL32(245, 175, 180, 255);
    t.portBytes = IM_COL32(143, 188, 187, 255);
    t.portText = IM_COL32(235, 203, 139, 255);
    t.portBool = IM_COL32(200, 160, 195, 255);
    t.portNumber = IM_COL32(143, 175, 215, 255);
    t.portState = IM_COL32(222, 150, 125, 255);
    t.valueTrue = IM_COL32(163, 190, 140, 255);
    t.valueFalse = IM_COL32(230, 135, 145, 255);
    return t;
}

inline Theme draculaTheme()
{
    Theme t = darkTheme();
    t.panelBg = IM_COL32(40, 42, 54, 255);
    t.canvasBg = IM_COL32(30, 31, 41, 255);
    t.nodeBg = IM_COL32(52, 55, 70, 255);
    t.headerBg = IM_COL32(68, 71, 90, 255);
    t.border = IM_COL32(88, 94, 126, 255);
    t.borderSelected = IM_COL32(189, 147, 249, 255);
    t.glowSelected = IM_COL32(189, 147, 249, 60);
    t.titleText = IM_COL32(248, 248, 242, 255);
    t.labelText = IM_COL32(200, 202, 216, 255);
    t.previewBg = IM_COL32(36, 38, 49, 255);
    t.previewText = IM_COL32(154, 162, 194, 255);
    t.error = IM_COL32(255, 95, 95, 255);
    t.errorBg = IM_COL32(255, 95, 95, 36);
    t.errorText = IM_COL32(255, 165, 165, 255);
    t.portBytes = IM_COL32(139, 233, 253, 255);
    t.portText = IM_COL32(255, 184, 108, 255);
    t.portBool = IM_COL32(255, 121, 198, 255);
    t.portNumber = IM_COL32(150, 175, 255, 255);
    t.portState = IM_COL32(241, 250, 140, 255);
    t.valueTrue = IM_COL32(80, 250, 123, 255);
    t.valueFalse = IM_COL32(255, 120, 120, 255);
    return t;
}

inline Theme gruvboxTheme()
{
    Theme t = darkTheme();
    t.panelBg = IM_COL32(40, 40, 40, 255);
    t.canvasBg = IM_COL32(29, 32, 33, 255);
    t.nodeBg = IM_COL32(60, 56, 54, 255);
    t.headerBg = IM_COL32(80, 73, 69, 255);
    t.border = IM_COL32(102, 92, 84, 255);
    t.borderSelected = IM_COL32(250, 189, 47, 255);
    t.glowSelected = IM_COL32(250, 189, 47, 60);
    t.titleText = IM_COL32(235, 219, 178, 255);
    t.labelText = IM_COL32(213, 196, 161, 255);
    t.previewBg = IM_COL32(40, 40, 40, 255);
    t.previewText = IM_COL32(180, 165, 144, 255);
    t.error = IM_COL32(251, 90, 70, 255);
    t.errorBg = IM_COL32(251, 90, 70, 36);
    t.errorText = IM_COL32(255, 165, 145, 255);
    t.portBytes = IM_COL32(142, 192, 124, 255);
    t.portText = IM_COL32(254, 140, 50, 255);
    t.portBool = IM_COL32(211, 134, 155, 255);
    t.portNumber = IM_COL32(145, 180, 190, 255);
    t.portState = IM_COL32(250, 200, 60, 255);
    t.valueTrue = IM_COL32(184, 187, 38, 255);
    t.valueFalse = IM_COL32(251, 115, 95, 255);
    return t;
}

inline Theme lightTheme()
{
    Theme t = darkTheme();
    t.panelBg = IM_COL32(244, 245, 248, 255);
    t.canvasBg = IM_COL32(232, 234, 239, 255);
    t.gridLine = IM_COL32(0, 0, 0, 16);
    t.nodeBg = IM_COL32(255, 255, 255, 255);
    t.headerBg = IM_COL32(224, 228, 237, 255);
    t.border = IM_COL32(186, 192, 205, 255);
    t.borderSelected = IM_COL32(45, 110, 230, 255);
    t.glowSelected = IM_COL32(45, 110, 230, 60);
    t.shadow = IM_COL32(0, 0, 0, 12);
    t.titleText = IM_COL32(30, 33, 41, 255);
    t.labelText = IM_COL32(78, 85, 100, 255);
    t.previewBg = IM_COL32(238, 240, 245, 255);
    t.previewText = IM_COL32(94, 101, 116, 255);
    t.error = IM_COL32(215, 50, 50, 255);
    t.errorBg = IM_COL32(215, 50, 50, 28);
    t.errorText = IM_COL32(165, 30, 30, 255);
    t.portBytes = IM_COL32(10, 140, 122, 255);
    t.portText = IM_COL32(180, 110, 0, 255);
    t.portBool = IM_COL32(138, 70, 215, 255);
    t.portNumber = IM_COL32(30, 95, 205, 255);
    t.portState = IM_COL32(200, 35, 110, 255);
    t.valueTrue = IM_COL32(20, 125, 55, 255);
    t.valueFalse = IM_COL32(200, 45, 45, 255);
    // Màu node vốn chọn cho nền tối, nên làm đậm lại để nổi trên nền sáng.
    for (ImU32& color : t.accents) {
        ImVec4 c = ImGui::ColorConvertU32ToFloat4(color);
        c.x *= 0.6f;
        c.y *= 0.6f;
        c.z *= 0.6f;
        color = ImGui::ColorConvertFloat4ToU32(c);
    }
    return t;
}

// Theo thứ tự của ThemeId.
struct ThemeEntry {
    const char* name;
    Theme (*make)();
};
inline constexpr ThemeEntry themes[] = {{"Dark", darkTheme},       {"Midnight", midnightTheme}, {"Nord", nordTheme},
                                        {"Dracula", draculaTheme}, {"Gruvbox", gruvboxTheme},   {"Light", lightTheme}};
static_assert(std::size(themes) == static_cast<std::size_t>(ThemeId::Light) + 1);

inline ImU32 withAlpha(ImU32 color, int alpha)
{
    return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
}

// Kích thước của các widget ImGui. Gọi một lần, trước ScaleAllSizes().
inline void applyStyle()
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
}

// Cỡ chữ và mọi khoảng cách của widget ImGui. Gọi giữa hai frame; màu giữ nguyên.
inline void applyScale(float scale)
{
    ImGuiStyle fresh;
    std::copy(std::begin(ImGui::GetStyle().Colors), std::end(ImGui::GetStyle().Colors), std::begin(fresh.Colors));
    ImGui::GetStyle() = fresh;
    applyStyle();
    ImGui::GetStyle().ScaleAllSizes(scale);
    ImGui::GetStyle().FontScaleDpi = scale;
}

// Màu của các widget ImGui. Gọi lại mỗi khi đổi theme.
inline void applyColors(const Theme& theme)
{
    ImGuiStyle& style = ImGui::GetStyle();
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
    set(ImGuiCol_TitleBg, theme.headerBg);
    set(ImGuiCol_TitleBgActive, theme.headerBg);
    set(ImGuiCol_Separator, theme.border);
    set(ImGuiCol_InputTextCursor, theme.titleText);
    set(ImGuiCol_NavCursor, theme.borderSelected);
    set(ImGuiCol_Tab, theme.nodeBg);
    set(ImGuiCol_TabHovered, theme.headerBg);
    set(ImGuiCol_TabSelected, theme.headerBg);
    set(ImGuiCol_TabSelectedOverline, theme.borderSelected);
    set(ImGuiCol_TableHeaderBg, theme.headerBg);
    set(ImGuiCol_TableBorderStrong, theme.border);
    set(ImGuiCol_TableBorderLight, theme.border);
    set(ImGuiCol_TableRowBgAlt, withAlpha(theme.previewBg, 130));
    set(ImGuiCol_SliderGrab, theme.borderSelected);
    set(ImGuiCol_SliderGrabActive, theme.borderSelected);
    set(ImGuiCol_TextLink, theme.borderSelected);
    set(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 110));
    set(ImGuiCol_CheckMark, theme.borderSelected);
    set(ImGuiCol_CheckboxSelectedBg, theme.previewBg);
    set(ImGuiCol_TextSelectedBg, withAlpha(theme.borderSelected, 90));
    set(ImGuiCol_DragDropTarget, theme.borderSelected);
    set(ImGuiCol_ScrollbarBg, withAlpha(theme.panelBg, 0));
    set(ImGuiCol_ScrollbarGrab, theme.border);
    set(ImGuiCol_ScrollbarGrabHovered, theme.previewText);
    set(ImGuiCol_ScrollbarGrabActive, theme.labelText);
}
