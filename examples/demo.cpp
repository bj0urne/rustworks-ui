// =============================================================================
//  demo.cpp — shows the page with every control on it (ui/testpage.cpp)
// =============================================================================
//
//      rustworks_ui_demo [--size 1600x960] [--script "..."]
//
//  A script works the page instead of a person, see ui/testpage.h.
// =============================================================================
#include "ui/gl_canvas.h"
#include "ui/testpage.h"

#include <GLFW/glfw3.h>

#include <cstdio>
#include <cstring>
#include <string>

// -----------------------------------------------------------------------------
// main: opens a window with OpenGL, and hands it over to the page
// -----------------------------------------------------------------------------
int main(int argc, char** argv) {
    int w = 1600, h = 960;
    std::string script;
    for (int i = 1; i + 1 < argc; ++i) {
        if (!std::strcmp(argv[i], "--size")) std::sscanf(argv[++i], "%dx%d", &w, &h);
        else if (!std::strcmp(argv[i], "--script")) script = argv[++i];
    }
    if (!glfwInit()) return 1;
    GLFWwindow* window = glfwCreateWindow(w, h, "Rustworks UI", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "can't open a window with OpenGL\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    UiGlCanvas canvas;
    const int code = runUiTestPage(window, canvas, script, DEMO_PICTURES, [&](const std::function<void()>& draw, const std::string& shot) {
        canvas.clear(window);
        draw();
        if (!shot.empty() && !canvas.save(shot)) std::fprintf(stderr, "can't save %s\n", shot.c_str());
        glfwSwapBuffers(window);
    });
    glfwTerminate();
    return code;
}
