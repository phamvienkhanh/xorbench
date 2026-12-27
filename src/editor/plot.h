#pragma once

#include "editor/theme.h"
#include "imgui.h"
#include "imgui_internal.h"

// Khung biểu đồ: tên ở trên, mức cao nhất và thấp nhất ghi ở bên trái, chú thích trục ngang ở dưới.
struct Plot {
    ImRect area;
    bool hovered;
};

Plot drawPlotFrame(const Theme& theme, const char* id, const char* title, const char* top, const char* left, const char* right, float height,
                   const char* bottom = "0");
