#pragma once

#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "editor/editor.h"
#include "editor/widgets.h"

// Cách sắp xếp và vẽ một node trên canvas. scale tính cả zoom.

inline constexpr int nodeHexRows = 3;  // node chỉ hiện một ít byte đầu

struct Box {
    ImVec2 min;
    ImVec2 max;

    bool contains(ImVec2 p) const { return p.x >= min.x && p.x < max.x && p.y >= min.y && p.y < max.y; }
    bool touches(const Box& b, float margin) const
    {
        return b.min.x < max.x + margin && b.max.x > min.x - margin && b.min.y < max.y + margin && b.max.y > min.y - margin;
    }
};

// Vị trí các phần của một node trên màn hình. Box rỗng = không có phần đó.
struct NodeLayout {
    Box frame{};
    std::vector<float> inputY;  // tâm từng port; port ẩn không chiếm hàng
    std::vector<float> outputY;
    float kindTop = 0;   // dòng nhỏ ghi loại node
    float countTop = 0;  // nhãn số byte, phía trên lưới hex hoặc preview
    Box body{};          // nút đường dẫn, lưới hex, ô text hoặc preview
    Box action{};
    Box toggle{};        // mũi tên thu gọn ở cuối thanh tiêu đề
    Box edge{};          // mép phải, kéo để đổi độ rộng
    Box message{};       // lỗi, đang chờ hoặc trạng thái
};

struct NodeState {
    ImU32 accent;
    NodeIcon icon;
    bool selected;
    bool editingText;
    bool hovered;
    const HexCursor* hex;  // nullptr nếu không ô nào của node đang được nhập
};

inline ImVec2 offset(ImVec2 p, float x, float y)
{
    return ImVec2(p.x + x, p.y + y);
}

inline float distance(ImVec2 a, ImVec2 b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

int pathInput(const Node& node);

// Bỏ bớt phần cuối cho vừa bề ngang.
std::string ellipsizeEnd(const std::string& text, float fontSize, float width);

// Chuột có đang ở phần nhận click của node không. Phần còn lại của ghi chú là nền canvas.
bool grabbable(const Node& node, const NodeLayout& layout, ImVec2 mouse);
ImU32 noteColor(const Theme& theme, const Node& note);
void drawNote(ImDrawList* draw, const Theme& theme, const Node& note, const NodeLayout& layout, bool selected, float scale);
// Lưới của node State, nullopt nếu node chưa có giá trị.
struct StateBody {
    StateShape shape;
    StateGrid grid;
    int rows;  // số hàng hiện trên node
};
std::optional<StateBody> stateBody(const Node& node, const Theme& theme, const Box& body, float scale);
NodeLayout layoutNode(const NodeView& view, const Theme& theme, ImVec2 min, float scale);
ImVec2 portPos(const NodeLayout& layout, bool isInput, int index);
int portCount(const NodeView& view, bool isInput);
ValueType portType(const NodeView& view, bool isInput, int index);

// Chỉ số port nằm dưới chuột, -1 nếu không có.
int portAt(const NodeView& view, const NodeLayout& layout, const Theme& theme, float scale, bool isInput, ImVec2 mouse);

// strength: 0..1
void drawPortGlow(ImDrawList* draw, const Theme& theme, ImVec2 c, ValueType type, float strength, float scale);
void drawNode(ImDrawList* draw, const Theme& theme, const Graph& graph, const NodeView& view, const NodeLayout& layout,
              const NodeState& state, float scale);
