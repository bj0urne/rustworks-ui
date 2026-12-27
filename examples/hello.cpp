// =============================================================================
//  hello.cpp — the smallest program with the interface in it
// =============================================================================
//
//  A good place to begin: copy it, and put your own controls between beginFrame and
//  endFrame. Every control there is can be seen in the other example (demo.cpp).
// =============================================================================
#include "ui/gl_canvas.h"
#include "ui/ui.h"

#include <GLFW/glfw3.h>

#include <cstdio>
#include <string>

// -----------------------------------------------------------------------------
// main: opens a window, and draws a panel in it until it's closed
// -----------------------------------------------------------------------------
int main() {
    if (!glfwInit()) return 1;
    GLFWwindow* window = glfwCreateWindow(960, 600, "Hello", nullptr, nullptr);
    if (!window) return 1;
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);  // as many pictures per second as the screen shows

    UiGlCanvas canvas;
    Ui ui;
    std::string error;
    if (!ui.init(canvas, window, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    ui.listen();  // the mouse and the keyboard

    std::string name = "world";
    int clicks = 0;
    double last = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        const double now = glfwGetTime();
        ui.beginFrame(float(now - last));
        last = now;

        ui.painter().fill({0, 0, ui.width(), ui.height()}, uiColor(0.45f, 0.55f, 0.5f, 1));
        ui.beginPanel("Hello", {20, 20, 220, 110});
        ui.row({50, 0});  // two columns: 50 wide, and the rest
        ui.label("Name");
        ui.textField("name", name);
        ui.row({0});
        if (ui.button("Click me")) ++clicks;
        ui.row({0});
        ui.label("Hello " + name + "! Clicks: " + std::to_string(clicks));
        ui.endPanel();

        ui.endFrame();
        canvas.clear(window);
        ui.draw();
        glfwSwapBuffers(window);
    }
    ui.shutdown();
    glfwTerminate();
    return 0;
}
