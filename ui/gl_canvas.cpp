// =============================================================================
//  gl_canvas.cpp — drawing the interface with OpenGL 1.1 (see gl_canvas.h)
// =============================================================================
#include "gl_canvas.h"

#include "png.h"

#include <GLFW/glfw3.h>

#include <cstring>
#include <fstream>

// Two words that are newer than Windows' own list of OpenGL words
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D
#endif

// -----------------------------------------------------------------------------
// clear: one color everywhere, and remember how big the window is
// -----------------------------------------------------------------------------
void UiGlCanvas::clear(GLFWwindow* window, uint32_t color) {
    width_ = widthOf(window);
    height_ = heightOf(window);
    glViewport(0, 0, width_, height_);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(float(color & 255) / 255, float(color >> 8 & 255) / 255, float(color >> 16 & 255) / 255, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

// -----------------------------------------------------------------------------
// save: the picture as a PNG file
//
// Why upside down: OpenGL counts the rows from the bottom, and a PNG from the top.
// -----------------------------------------------------------------------------
bool UiGlCanvas::save(const std::string& path) const {
    const size_t row = size_t(width_) * 4;
    std::vector<uint8_t> up(row * size_t(height_)), down(up.size());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, up.data());
    for (int y = 0; y < height_; ++y) std::memcpy(&down[size_t(y) * row], &up[size_t(height_ - 1 - y) * row], row);
    for (size_t i = 3; i < down.size(); i += 4) down[i] = 255;
    const std::vector<uint8_t> file = uipng::encodePng(width_, height_, down.data());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    return bool(out);
}

// -----------------------------------------------------------------------------
// createTexture, updateTexture: hand a picture to the graphics card
//
// GL_TEXTURE_MAX_LEVEL says how many smaller copies there are. Without it, OpenGL would
// wait for copies all the way down to a single pixel, and show nothing.
// -----------------------------------------------------------------------------
int UiGlCanvas::createTexture(int w, int h, const std::vector<std::vector<uint32_t>>& mips, bool pixelArt) {
    Texture t;
    t.pixelArt = pixelArt;
    glGenTextures(1, &t.name);
    textures_.push_back(t);
    const int number = int(textures_.size()) - 1;
    updateTexture(number, w, h, mips);
    return number;
}

void UiGlCanvas::updateTexture(int texture, int w, int h, const std::vector<std::vector<uint32_t>>& mips) {
    if (texture < 0 || texture >= int(textures_.size()) || mips.empty()) return;
    Texture& t = textures_[size_t(texture)];
    t.small = mips.size() > 1;
    glBindTexture(GL_TEXTURE_2D, t.name);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    const GLint edge = t.pixelArt ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, edge);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, edge);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, GLint(mips.size()) - 1);
    for (size_t i = 0; i < mips.size(); ++i)
        glTexImage2D(GL_TEXTURE_2D, GLint(i), GL_RGBA, std::max(1, w >> i), std::max(1, h >> i), 0, GL_RGBA, GL_UNSIGNED_BYTE, mips[i].data());
}

// -----------------------------------------------------------------------------
// begin: sets OpenGL up for flat triangles with the top left corner at 0, 0
//
// Why all of it every time: the program may have drawn something else in between, with
// other settings.
// -----------------------------------------------------------------------------
void UiGlCanvas::begin() {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, width_, height_, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
}

// -----------------------------------------------------------------------------
// draw: triangles with one texture
// -----------------------------------------------------------------------------
void UiGlCanvas::draw(int texture, const UiCorner* corners, uint32_t count, UiPixels pixels) {
    if (texture < 0 || texture >= int(textures_.size()) || !count) return;
    const Texture& t = textures_[size_t(texture)];
    const bool smooth = pixels == UiPixels::Smooth || (pixels == UiPixels::AsMade && !t.pixelArt);
    glBindTexture(GL_TEXTURE_2D, t.name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    t.small ? (smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST) : smooth ? GL_LINEAR : GL_NEAREST);
    glVertexPointer(2, GL_FLOAT, sizeof(UiCorner), &corners->x);
    glTexCoordPointer(2, GL_FLOAT, sizeof(UiCorner), &corners->u);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(UiCorner), &corners->color);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(count));
}

// -----------------------------------------------------------------------------
// widthOf, heightOf: the size of the picture (at least 1: a minimized window has none)
// -----------------------------------------------------------------------------
int UiGlCanvas::widthOf(GLFWwindow* window) const {
    int w = 0, h = 0;
    glfwGetFramebufferSize(window, &w, &h);
    return std::max(1, w);
}
int UiGlCanvas::heightOf(GLFWwindow* window) const {
    int w = 0, h = 0;
    glfwGetFramebufferSize(window, &w, &h);
    return std::max(1, h);
}
