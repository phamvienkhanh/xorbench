#pragma once

#include "core/graph.h"

// Tính lại những node đã thay đổi và các node phía sau chúng, theo thứ tự phụ thuộc.
void evaluate(Graph& graph);
