#include "app/render_picture.h"

#include <algorithm>
#include <cstddef>

#include <GLFW/glfw3.h>

#include "imgui_impl_opengl3.h"

Bytes renderPicture(const Picture& picture, int width, int height)
{
    const auto row = static_cast<std::size_t>(picture.width) * 3;
    Bytes rgb(row * static_cast<std::size_t>(picture.height));
    Bytes tile(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3);
    const ImVec4 background = ImGui::ColorConvertU32ToFloat4(picture.background);
    glClearColor(background.x, background.y, background.z, 1.0f);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    for (int top = 0; top < picture.height; top += height) {
        for (int left = 0; left < picture.width; left += width) {
            ImDrawData data;
            data.Valid = true;
            data.DisplayPos = ImVec2(static_cast<float>(left), static_cast<float>(top));
            data.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
            data.FramebufferScale = ImVec2(1, 1);
            data.Textures = &ImGui::GetPlatformIO().Textures;
            for (const auto& list : picture.lists)
                data.AddDrawList(list.get());
            glViewport(0, 0, width, height);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(&data);
            glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, tile.data());

            // Hàng đầu tiên của OpenGL nằm ở dưới cùng.
            const auto columns = static_cast<std::size_t>(std::min(width, picture.width - left)) * 3;
            for (int y = 0; y < std::min(height, picture.height - top); ++y) {
                const auto from = tile.begin() + static_cast<std::ptrdiff_t>(height - 1 - y) * width * 3;
                std::copy(from, from + static_cast<std::ptrdiff_t>(columns),
                          rgb.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(top + y) * row) + left * 3);
            }
        }
    }
    glClearColor(0, 0, 0, 0);
    return rgb;
}
