// =============================================================================
//  canvas.h — the only thing that the interface wants from the program around it
// =============================================================================
//
//  The interface works out where every button and letter goes, but it doesn't know how to
//  get triangles onto the screen. Programs do that in many ways: OpenGL, Vulkan, Direct3D,
//  a game engine. So here is a list of what it needs, and somebody else does it.
//
//  - Have no graphics of your own yet? Take UiGlCanvas in gl_canvas.h. It's ready to use.
//  - Have some? Write a class that inherits from UiCanvas. It's about 40 lines.
// =============================================================================
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

struct GLFWwindow;

// -----------------------------------------------------------------------------
// uiColor: squeezes a color into one 32-bit number, 8 bits for each part
//
// How: the parts go from 0 to 1. Red ends up in the lowest byte, and alpha (how solid it
// is) in the highest.
// -----------------------------------------------------------------------------
inline uint32_t uiColor(float r, float g, float b, float a) {
    const auto c = [](float v) { return uint32_t(std::max(0.0f, std::min(1.0f, v)) * 255.0f + 0.5f); };
    return c(r) | (c(g) << 8) | (c(b) << 16) | (c(a) << 24);
}

// -----------------------------------------------------------------------------
// UiCorner: one corner of a triangle
//
// x, y is the place in the window, in real pixels from its top left corner. u, v is the
// place in the texture, from 0 to 1. The texture's color is multiplied by `color`.
// -----------------------------------------------------------------------------
struct UiCorner {
    float x = 0, y = 0;
    float u = 0, v = 0;
    uint32_t color = 0xFFFFFFFFu;
};

// -----------------------------------------------------------------------------
// UiPixels: how a texture looks when it's drawn bigger than it is
//
// Hard shows its pixels as squares, Smooth blurs them into each other, and AsMade leaves it
// to what was said when the texture was made.
// -----------------------------------------------------------------------------
enum class UiPixels { AsMade, Hard, Smooth };

// -----------------------------------------------------------------------------
// UiCanvas: what the interface draws on
//
// Pictures are lists of colors as uiColor() makes them, row after row from the top. `mips`
// holds the picture itself, and maybe smaller copies of it, each half as big as the one
// before.
// -----------------------------------------------------------------------------
class UiCanvas {
public:
    virtual ~UiCanvas() = default;

    // Makes a texture, and returns its number (0 or more). `pixelArt`: always with hard
    // pixels, and nothing of its other side may shine through at the edges.
    virtual int createTexture(int w, int h, const std::vector<std::vector<uint32_t>>& mips, bool pixelArt) = 0;
    // Gives it other pixels, and maybe another size. It keeps its number.
    virtual void updateTexture(int texture, int w, int h, const std::vector<std::vector<uint32_t>>& mips) = 0;

    // Comes before draw(): from now on, places are pixels of the window.
    virtual void begin() = 0;
    // Draws triangles, three corners for each, over what's already there. Where the alpha
    // is below 1, what's below shines through.
    virtual void draw(int texture, const UiCorner* corners, uint32_t count, UiPixels pixels) = 0;

    // How big the picture in this window is, in real pixels.
    virtual int widthOf(GLFWwindow* window) const = 0;
    virtual int heightOf(GLFWwindow* window) const = 0;
};
