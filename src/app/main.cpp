#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <GLFW/glfw3.h>

#include "app/render_picture.h"
#include "editor/editor.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "imgui_internal.h"
#include "nodes/nodes.h"

namespace {

// Font mặc định của ImGui thiếu dấu tiếng Việt: bù bằng một font hệ thống nếu có.
void loadFonts()
{
    ImFontAtlas* fonts = ImGui::GetIO().Fonts;
    fonts->AddFontDefaultVector();
    for (const char* path : {"/usr/share/fonts/liberation-mono-fonts/LiberationMono-Regular.ttf",
                             "/usr/share/fonts/truetype/liberation2/LiberationMono-Regular.ttf",
                             "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"}) {
        if (std::filesystem::exists(path)) {
            ImFontConfig config;
            config.MergeMode = true;
            fonts->AddFontFromFileTTF(path, 0.0f, &config);
            break;
        }
    }
}

// Các file cần mở: project hoặc dữ liệu cho node Read File. Không có giá trị thì app thoát ngay.
std::optional<std::vector<std::string>> filesToOpen(const std::vector<std::string>& arguments)
{
    std::vector<std::string> files;
    for (const std::string& argument : arguments) {
        std::error_code ec;
        const std::filesystem::path path = std::filesystem::absolute(argument, ec);
        if (ec || !std::filesystem::exists(path, ec)) {
            std::fprintf(stderr, "File not found: %s\nUsage: xorbench [project.json | file...]\n", argument.c_str());
            return std::nullopt;
        }
        files.push_back(path.lexically_normal().string());
    }
    return files;
}

}  // namespace

int main(int argc, char** argv)
{
    const std::optional<std::vector<std::string>> files = filesToOpen({argv + 1, argv + argc});
    if (!files)
        return 1;

    glfwSetErrorCallback([](int error, const char* description) {
        std::fprintf(stderr, "GLFW error %d: %s\n", error, description);
    });
    if (!glfwInit())
        return 1;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    // Tên này nối cửa sổ với file .desktop, nhờ đó có icon.
#ifdef GLFW_WAYLAND_APP_ID
    glfwWindowHintString(GLFW_WAYLAND_APP_ID, "xorbench");
#endif
    glfwWindowHintString(GLFW_X11_CLASS_NAME, "xorbench");
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "xorbench");

    const float scale = ImGui_ImplGlfw_GetContentScaleForMonitor(glfwGetPrimaryMonitor());
    const Settings stored = loadSettings(settingsPath());
    glfwWindowHint(GLFW_MAXIMIZED, stored.maximized ? GLFW_TRUE : GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(static_cast<int>(std::lround(static_cast<float>(stored.windowWidth) * scale)),
                                          static_cast<int>(std::lround(static_cast<float>(stored.windowHeight) * scale)),
                                          "XorBench", nullptr, nullptr);
    if (window == nullptr) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    applyScale(scale);
    loadFonts();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init();

    {
        Editor editor(builtinNodes(), settingsPath());
        glfwSetWindowUserPointer(window, &editor);
        glfwSetDropCallback(window, [](GLFWwindow* target, int count, const char** paths) {
            static_cast<Editor*>(glfwGetWindowUserPointer(target))->dropFiles({paths, paths + count});
        });

        editor.dropFiles(*files);

        std::string title;
        double lastEvent = 0;
        float applied = scale;
        int windowWidth = 0;  // cỡ gần nhất khi không phóng to
        int windowHeight = 0;
        while (!editor.closed()) {
            // Không có gì thay đổi thì ngủ tới khi có phím, chuột hoặc tới lúc Editor cần. Sau mỗi lần như vậy
            // vẽ liên tục thêm một lúc, vì ImGui cần vài frame và chú thích hiện trễ.
            const double now = glfwGetTime();
            const double wait = now - lastEvent < 0.5 ? 0 : editor.waitTime();
            if (wait > 0)
                glfwWaitEventsTimeout(wait);
            else
                glfwPollEvents();
            if (!ImGui::GetCurrentContext()->InputEventsQueue.empty())
                lastEvent = glfwGetTime();
            if (glfwWindowShouldClose(window)) {
                // Editor hỏi về thay đổi chưa lưu trước khi đóng thật.
                glfwSetWindowShouldClose(window, GLFW_FALSE);
                if (glfwGetWindowAttrib(window, GLFW_ICONIFIED) != 0)
                    glfwRestoreWindow(window);
                editor.requestClose();
            }
            if (glfwGetWindowAttrib(window, GLFW_ICONIFIED) != 0) {
                ImGui_ImplGlfw_Sleep(10);
                continue;
            }
            if (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == 0)
                glfwGetWindowSize(window, &windowWidth, &windowHeight);

            if (const float wanted = scale * editor.interfaceSize(); wanted != applied) {
                applyScale(wanted);
                applied = wanted;
            }
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();

            editor.frame(applied);
            if (editor.windowTitle() != title) {
                title = editor.windowTitle();
                glfwSetWindowTitle(window, title.c_str());
            }

            ImGui::Render();
            int width = 0;
            int height = 0;
            glfwGetFramebufferSize(window, &width, &height);
            if (const std::unique_ptr<Picture> picture = editor.takePicture(); picture && width > 0 && height > 0)
                editor.savePicture(renderPicture(*picture, width, height), picture->width, picture->height);
            glViewport(0, 0, width, height);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            glfwSwapBuffers(window);
        }
        editor.rememberWindow(static_cast<float>(windowWidth) / scale, static_cast<float>(windowHeight) / scale,
                              glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != 0);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
