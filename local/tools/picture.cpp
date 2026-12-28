// Vẽ các project ra file PNG mà không mở cửa sổ nào: OpenGL chạy trong bộ nhớ (EGL không có cửa sổ).
//   picture.bin thư-mục-ra cỡ-ô [project.json...]     không nêu file thì vẽ các project mẫu
#include "imgui.h"
#include "imgui_internal.h"
#include "portable-file-dialogs.h"
#include <bits/stdc++.h>
#define private public
#include "editor/editor.h"
#undef private
#include "app/render_picture.h"
#include "core/png.h"
#include "imgui_impl_null.h"
#include "imgui_impl_opengl3.h"
#include "nodes/nodes.h"
#include "project/samples.h"
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <GL/glext.h>

int main(int argc, char** argv)
{
    const std::string out = argv[1];
    const int size = std::atoi(argv[2]);
    const EGLDisplay display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (!eglInitialize(display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API)) { std::printf("no EGL\n"); return 1; }
    const EGLContext context = eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, nullptr);
    if (!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) { std::printf("no context\n"); return 1; }
    std::printf("GL %s\n", glGetString(GL_VERSION));
    unsigned buffer = 0, color = 0;
    glGenFramebuffers(1, &buffer); glBindFramebuffer(GL_FRAMEBUFFER, buffer);
    glGenRenderbuffers(1, &color); glBindRenderbuffer(GL_RENDERBUFFER, color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size, size);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 1;
    ImGui::CreateContext(); ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontDefaultVector();
    ImFontConfig merge; merge.MergeMode = true;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("/usr/share/fonts/liberation-mono-fonts/LiberationMono-Regular.ttf", 0.0f, &merge);
    ImGui_ImplNullPlatform_Init(); ImGui_ImplOpenGL3_Init();
    {
        std::filesystem::create_directories(out + "/cfg");
        Editor editor(builtinNodes(), out + "/cfg/settings.json");
        const auto frame = [&] { ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplNullPlatform_NewFrame(); ImGui::GetIO().DisplaySize = ImVec2(1400, 900); ImGui::NewFrame(); editor.frame(1); ImGui::Render(); };
        frame();
        const int count = argc > 3 ? argc - 3 : (int)samples().size();
        for (int i = 0; i < count; ++i) {
            if (argc > 3) editor.openFrom(argv[3 + i]); else editor.openSample(i);
            for (int k = 0; k < 40; ++k) { frame(); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
            editor.settings_.wireValues = i % 2 == 0;
            editor.wantPicture_ = true; frame();
            const std::unique_ptr<Picture> picture = editor.takePicture();
            if (!picture) { std::printf("no picture\n"); return 1; }
            const auto start = std::chrono::steady_clock::now();
            const Bytes rgb = renderPicture(*picture, size, size);
            const auto drawn = std::chrono::steady_clock::now();
            const Bytes png = encodePng(rgb, picture->width, picture->height);
            const auto done = std::chrono::steady_clock::now();
            const std::string name = out + "/" + std::to_string(i);
            std::ofstream(name + ".png", std::ios::binary).write(reinterpret_cast<const char*>(png.data()), (std::streamsize)png.size());
            std::ofstream(name + ".rgb", std::ios::binary).write(reinterpret_cast<const char*>(rgb.data()), (std::streamsize)rgb.size());
            std::printf("%s.png %dx%d, %zu KB, draw %.0f ms, png %.0f ms, gl error %u\n", name.c_str(), picture->width, picture->height, png.size() / 1024,
                        std::chrono::duration<double, std::milli>(drawn - start).count(), std::chrono::duration<double, std::milli>(done - drawn).count(), glGetError());
        }
    }
    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplNullPlatform_Shutdown(); ImGui::DestroyContext();
}
