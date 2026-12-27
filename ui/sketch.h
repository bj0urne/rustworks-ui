// =============================================================================
//  sketch.h — lines and simple shapes over the 3D view
// =============================================================================
//
//  The rest of our interface (skin.h) is made of big pixels: every button lies on a
//  coarse grid. A line that follows the edge of a wall can't do that. It has to go
//  anywhere, and at any angle. So there's a second, much smaller painter for those,
//  which works in real pixels and has smooth edges.
//
//  It's used for the arrows of the Move tool, the outlines of walls, the wires of
//  signals, and for the picture on the canvas of the texture editor.
// =============================================================================
#pragma once

#include "engine/renderer.h"

#include <cstdint>
#include <vector>

// -----------------------------------------------------------------------------
// Point: a place on the screen
//
// rgba: a color, from four numbers between 0 and 255. The last one says how solid it
// is: with 0 you see nothing of it.
// -----------------------------------------------------------------------------
struct Point {
    float x = 0, y = 0;
    Point() = default;
    Point(float px, float py) : x(px), y(py) {}
};
constexpr uint32_t rgba(int r, int g, int b, int a) {
    return uint32_t(r & 255) | uint32_t(g & 255) << 8 | uint32_t(b & 255) << 16 | uint32_t(a & 255) << 24;
}

// -----------------------------------------------------------------------------
// Sketch: collects the lines and shapes of a frame, and draws them at the end
//
// Places are in window points. On most screens that's the same as pixels, but on some
// a point is 2 x 2 pixels, and begin() is told how many.
// -----------------------------------------------------------------------------
class Sketch {
public:
    void begin(float pixelsPerPoint);
    void flush(Renderer& renderer, int white);  // `white`: a texture that's only white

    // Nothing is drawn outside of this rectangle.
    void setClip(Point from, Point to);
    void noClip();

    void line(Point a, Point b, uint32_t color, float width = 1);
    void lines(const std::vector<Point>& points, uint32_t color, bool closed, float width = 1);
    void shape(const std::vector<Point>& corners, uint32_t color);  // filled; without dents
    void triangle(Point a, Point b, Point c, uint32_t color) { shape({a, b, c}, color); }
    void box(Point from, Point to, uint32_t color);                 // filled
    void frame(Point from, Point to, uint32_t color, float width = 1);
    void disc(Point middle, float radius, uint32_t color);          // filled
    void ring(Point middle, float radius, uint32_t color, float width = 1);
    // A picture of the renderer. `smooth`: blurs its pixels into each other instead of
    // showing them as squares.
    void picture(Point from, Point to, int texture, bool smooth, uint32_t tint = 0xFFFFFFFFu, Point uv0 = {0, 0}, Point uv1 = {1, 1});

private:
    struct Corner {
        Point at, uv;
        float alpha = 1;  // how much of the color's own opacity
    };
    struct Batch {
        int texture;
        int smooth;  // 0 = hard pixels, 1 = smooth, -1 = it doesn't matter
        std::vector<FxVertex> corners;
    };
    std::vector<Batch> batches_;
    float scale_ = 1;
    Point clipFrom_, clipTo_;
    bool clips_ = false;

    void polygon(std::vector<Corner> corners, int texture, int smooth, uint32_t color);
};
