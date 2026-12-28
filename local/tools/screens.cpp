// Vẽ cả cửa sổ app ở vài trạng thái ra PNG, không mở cửa sổ nào. Chạy qua screens.sh.
#include "imgui.h"
#include "imgui_internal.h"
#include "portable-file-dialogs.h"
#include <bits/stdc++.h>
#define private public
#include "editor/editor.h"
#undef private
#include "core/png.h"
#include "imgui_impl_null.h"
#include "imgui_impl_opengl3.h"
#include "nodes/nodes.h"
#include "project/samples.h"
#include "project/group.h"
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <GL/glext.h>

int main()
{
    constexpr int W = 1280, H = 800;
    float scale = 1; ImVec2 window(W, H);
    const EGLDisplay display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (!eglInitialize(display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API)) return 1;
    const EGLContext context = eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, nullptr);
    if (!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) return 1;
    unsigned buffer = 0, color = 0;
    glGenFramebuffers(1, &buffer); glBindFramebuffer(GL_FRAMEBUFFER, buffer);
    glGenRenderbuffers(1, &color); glBindRenderbuffer(GL_RENDERBUFFER, color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    ImGui::CreateContext(); ImGui::GetIO().IniFilename = nullptr; ImGui::StyleColorsDark();
    applyStyle();
    ImGui::GetIO().Fonts->AddFontDefaultVector();
    ImFontConfig merge; merge.MergeMode = true;
    ImGui::GetIO().Fonts->AddFontFromFileTTF("/usr/share/fonts/liberation-mono-fonts/LiberationMono-Regular.ttf", 0.0f, &merge);
    ImGui_ImplNullPlatform_Init(); ImGui_ImplOpenGL3_Init();
    {
        std::filesystem::create_directories("cfg");
        Editor editor(builtinNodes(), "cfg/settings.json");
        Graph& g = editor.graph_;
        const auto frame = [&](int n) { for (; n > 0; --n) { ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplNullPlatform_NewFrame(); ImGui::GetIO().DisplaySize = window; ImGui::NewFrame(); editor.frame(scale); ImGui::Render();
            glViewport(0, H - (int)window.y, (int)window.x, (int)window.y); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); } };
        const auto shot = [&](const std::string& name) {
            Bytes up(std::size_t(W) * H * 3), rgb(up.size()); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, up.data());
            for (int y = 0; y < H; ++y) std::copy_n(up.begin() + std::ptrdiff_t(H - 1 - y) * W * 3, W * 3, rgb.begin() + std::ptrdiff_t(y) * W * 3);
            const Bytes png = encodePng(rgb, W, H); std::ofstream(name + ".png", std::ios::binary).write(reinterpret_cast<const char*>(png.data()), (std::streamsize)png.size()); std::printf("%s\n", name.c_str()); };
        const auto make = [&](const char* name, float x, float y) { editor.addNode(editor.typeNamed(name), ImVec2(x, y)); return editor.placed_.back().id; };
        const auto closePopup = [&] { ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); frame(2); ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false); frame(3); };
#include "screens_list.h"
    }
    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplNullPlatform_Shutdown(); ImGui::DestroyContext();
}
