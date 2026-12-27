#pragma once

#include "core/value.h"
#include "editor/picture.h"

// Vẽ ảnh bằng OpenGL rồi đọc lại: RGB, từ trên xuống. Ảnh có thể lớn hơn cửa sổ nên được vẽ từng ô cỡ width x height
// vào phần chưa hiện ra của cửa sổ. Gọi sau ImGui::Render() và trước khi vẽ frame.
Bytes renderPicture(const Picture& picture, int width, int height);
