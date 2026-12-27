// =============================================================================
//  gl_canvas.h — a ready-made canvas for the interface, with OpenGL
// =============================================================================
//
//  For programs without graphics of their own. It only uses what OpenGL could do in 1997
//  (version 1.1), so it works nearly everywhere and needs no other library.
//
//      glfwMakeContextCurrent(window);
//      UiGlCanvas canvas;
//      ui.init(canvas, window, error);
//      ...
//      canvas.clear(window);       // every frame
//      ui.draw();
//      glfwSwapBuffers(window);
//
//  The window's OpenGL has to be "current" whenever it's used.
// =============================================================================
#pragma once

#include "canvas.h"

#include <string>

// -----------------------------------------------------------------------------
// UiGlCanvas: see above, and canvas.h for what the functions mean
// -----------------------------------------------------------------------------
class UiGlCanvas : public UiCanvas {
public:
    // Begins a new picture that fills the whole window.
    void clear(GLFWwindow* window, uint32_t color = 0xFF000000u);
    // Saves the picture as a PNG, before it's shown with glfwSwapBuffers.
    bool save(const std::string& path) const;

    int createTexture(int w, int h, const std::vector<std::vector<uint32_t>>& mips, bool pixelArt) override;
    void updateTexture(int texture, int w, int h, const std::vector<std::vector<uint32_t>>& mips) override;
    void begin() override;
    void draw(int texture, const UiCorner* corners, uint32_t count, UiPixels pixels) override;
    int widthOf(GLFWwindow* window) const override;
    int heightOf(GLFWwindow* window) const override;

private:
    struct Texture {
        unsigned name = 0;  // OpenGL's own number for it
        bool pixelArt = false, small = false;  // small: it has smaller copies
    };
    std::vector<Texture> textures_;
    int width_ = 1, height_ = 1;
};
