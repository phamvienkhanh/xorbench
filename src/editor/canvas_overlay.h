#pragma once

#include "editor/node_view.h"

// Những thứ nằm yên trên canvas, không theo zoom. scale là scale của giao diện.

Box minimapBox(const Theme& theme, ImVec2 canvasMin, ImVec2 size, float scale);

// Thanh zoom phía trên minimap: thu nhỏ, phần trăm (click để về 100%), phóng to.
// Nằm trên minimap, hoặc ở góc dưới khi minimap ẩn.
Box zoomBarBox(const Theme& theme, ImVec2 canvasMin, ImVec2 size, float scale, bool minimap);

// 0 = thu nhỏ, 1 = phần trăm, 2 = phóng to.
int zoomBarPart(const Box& box, ImVec2 mouse);
void drawZoomBar(ImDrawList* draw, const Theme& theme, const Box& box, float zoom, float scale);

// Nút đóng/mở panel, dính vào mép trái hoặc phải canvas.
Box panelButtonBox(ImVec2 canvasMin, ImVec2 size, bool leftSide, float scale);
void drawPanelButton(ImDrawList* draw, const Theme& theme, const Box& box, bool leftSide, bool open,
                     float scale);
