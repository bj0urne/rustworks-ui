// =============================================================================
//  sketch.cpp — lines and simple shapes over the 3D view (see sketch.h)
// =============================================================================
#include "sketch.h"

#include <algorithm>
#include <cmath>

// -----------------------------------------------------------------------------
// begin: starts a new frame with nothing on it
// -----------------------------------------------------------------------------
void Sketch::begin(float pixelsPerPoint) {
    batches_.clear();
    scale_ = pixelsPerPoint;
    clips_ = false;
}

// -----------------------------------------------------------------------------
// flush: sends everything to the graphics card
//
// Texture -1 stands for plain white. That's what every line has, so that only its color
// counts.
// -----------------------------------------------------------------------------
void Sketch::flush(Renderer& renderer, int white) {
    renderer.begin2D();
    for (const Batch& b : batches_)
        if (b.smooth < 0) renderer.draw2D(white, BlendMode::Alpha, b.corners.data(), uint32_t(b.corners.size()));
        else renderer.draw2D(b.texture, BlendMode::Alpha, b.corners.data(), uint32_t(b.corners.size()), b.smooth != 0);
}

// -----------------------------------------------------------------------------
// setClip, noClip: draw only inside of a rectangle, or everywhere again
// -----------------------------------------------------------------------------
void Sketch::setClip(Point from, Point to) {
    clipFrom_ = from;
    clipTo_ = to;
    clips_ = true;
}
void Sketch::noClip() { clips_ = false; }

// -----------------------------------------------------------------------------
// polygon: what everything here is made of
//
// How:
// 1. Cut off what sticks out of the clip rectangle, one side after the other: walk
//    around the corners, keep those that are inside, and wherever an edge crosses the
//    line, put a new corner there. (This is called Sutherland-Hodgman, after the two
//    who thought of it.)
// 2. Make triangles of it: all of them share the first corner, like a fan.
// -----------------------------------------------------------------------------
void Sketch::polygon(std::vector<Corner> c, int texture, int smooth, uint32_t color) {
    for (int side = 0; clips_ && side < 4 && !c.empty(); ++side) {
        // inside: how far a corner is on the good side of this line
        const auto inside = [&](const Corner& p) {
            return side == 0 ? p.at.x - clipFrom_.x : side == 1 ? clipTo_.x - p.at.x : side == 2 ? p.at.y - clipFrom_.y : clipTo_.y - p.at.y;
        };
        std::vector<Corner> kept;
        for (size_t i = 0; i < c.size(); ++i) {
            const Corner &a = c[i], &b = c[(i + 1) % c.size()];
            const float da = inside(a), db = inside(b);
            if (da >= 0) kept.push_back(a);
            if ((da >= 0) != (db >= 0)) {
                const float t = da / (da - db);
                const auto mix = [t](float from, float to) { return from + (to - from) * t; };
                kept.push_back({{mix(a.at.x, b.at.x), mix(a.at.y, b.at.y)}, {mix(a.uv.x, b.uv.x), mix(a.uv.y, b.uv.y)}, mix(a.alpha, b.alpha)});
            }
        }
        c = std::move(kept);
    }
    if (c.size() < 3) return;
    if (batches_.empty() || batches_.back().texture != texture || batches_.back().smooth != smooth) batches_.push_back({texture, smooth, {}});
    std::vector<FxVertex>& out = batches_.back().corners;
    const auto put = [&](const Corner& p) {
        FxVertex v{};
        v.pos[0] = p.at.x * scale_;
        v.pos[1] = p.at.y * scale_;
        v.uv[0] = p.uv.x;
        v.uv[1] = p.uv.y;
        v.color = (color & 0xFFFFFFu) | uint32_t(float(color >> 24) * p.alpha + 0.5f) << 24;
        out.push_back(v);
    };
    for (size_t i = 2; i < c.size(); ++i) {
        put(c[0]);
        put(c[i - 1]);
        put(c[i]);
    }
}

// -----------------------------------------------------------------------------
// lines: a line through several points. If it's closed, also from the last to the first
//
// Why it isn't just one long rectangle per piece: that would have steps at its edges,
// like a staircase. And where two pieces meet, there'd be a gap on one side.
//
// How: the line gets a border of one pixel on each side, which fades to nothing. The
// eye sees that as a smooth edge. At a corner, both pieces end on the line that cuts the
// corner in half, so they fit together. If the corner is very sharp, that point would
// be far away, so it doesn't get further than a few widths.
// -----------------------------------------------------------------------------
void Sketch::lines(const std::vector<Point>& given, uint32_t color, bool closed, float width) {
    if (!(color >> 24)) return;
    std::vector<Point> p;  // (two points on the same spot have no direction)
    for (const Point& q : given)
        if (p.empty() || std::fabs(q.x - p.back().x) + std::fabs(q.y - p.back().y) > 0.01f) p.push_back(q);
    if (closed && p.size() > 2 && std::fabs(p[0].x - p.back().x) + std::fabs(p[0].y - p.back().y) < 0.01f) p.pop_back();
    const size_t n = p.size();
    if (n < 2) return;
    if (n < 3) closed = false;
    const float soft = 1 / scale_, core = std::max(0.0f, width - soft) * 0.5f, all = core + soft;
    // A line thinner than a pixel is one pixel wide, but fainter.
    const float strength = std::min(1.0f, width * scale_);
    // across: at a right angle to the piece that begins at point i, one point long
    const auto across = [&](size_t i) {
        const Point &a = p[i], &b = p[(i + 1) % n];
        const float dx = b.x - a.x, dy = b.y - a.y, l = std::sqrt(dx * dx + dy * dy);
        return Point(-dy / l, dx / l);
    };
    std::vector<Point> out(n);
    for (size_t i = 0; i < n; ++i) {
        const Point after = across(closed || i + 1 < n ? i : i - 1), before = across(i ? i - 1 : closed ? n - 1 : 0);
        Point m((after.x + before.x) * 0.5f, (after.y + before.y) * 0.5f);
        const float l2 = std::max(0.1f, m.x * m.x + m.y * m.y);
        out[i] = {m.x / l2, m.y / l2};
    }
    const auto at = [&](size_t i, float by) { return Point(p[i].x + out[i].x * by, p[i].y + out[i].y * by); };
    for (size_t i = 0; i < (closed ? n : n - 1); ++i) {
        const size_t j = (i + 1) % n;
        if (core > 0) polygon({{at(i, core), {}, strength}, {at(j, core), {}, strength}, {at(j, -core), {}, strength}, {at(i, -core), {}, strength}}, -1, -1, color);
        polygon({{at(i, all), {}, 0}, {at(j, all), {}, 0}, {at(j, core), {}, strength}, {at(i, core), {}, strength}}, -1, -1, color);
        polygon({{at(i, -core), {}, strength}, {at(j, -core), {}, strength}, {at(j, -all), {}, 0}, {at(i, -all), {}, 0}}, -1, -1, color);
    }
}
void Sketch::line(Point a, Point b, uint32_t color, float width) { lines({a, b}, color, false, width); }

// -----------------------------------------------------------------------------
// shape: fills a shape without dents, with smooth edges
//
// How: the inside is filled, and then a thin line in the same color goes around it. For
// colors that you can see through, the line would be a second layer over the edge, and
// show. So those keep their hard edge, which is hardly visible with them anyway.
// -----------------------------------------------------------------------------
void Sketch::shape(const std::vector<Point>& corners, uint32_t color) {
    std::vector<Corner> c;
    for (const Point& p : corners) c.push_back({p, {}, 1});
    polygon(std::move(c), -1, -1, color);
    if ((color >> 24) == 255) lines(corners, color, true, 1);
}

// -----------------------------------------------------------------------------
// box, frame: an upright rectangle, filled or as an outline
//
// How: the outline is four filled rectangles. It lies on whole pixels, so it needs no
// soft edges, and looks sharper without them.
// -----------------------------------------------------------------------------
void Sketch::box(Point a, Point b, uint32_t color) {
    polygon({{a, {}, 1}, {{b.x, a.y}, {}, 1}, {b, {}, 1}, {{a.x, b.y}, {}, 1}}, -1, -1, color);
}
void Sketch::frame(Point a, Point b, uint32_t color, float w) {
    box(a, {b.x, a.y + w}, color);
    box({a.x, b.y - w}, b, color);
    box({a.x, a.y + w}, {a.x + w, b.y - w}, color);
    box({b.x - w, a.y + w}, {b.x, b.y - w}, color);
}

// -----------------------------------------------------------------------------
// circle: points around a middle. Bigger circles get more of them.
// disc, ring: a circle, filled or as an outline
// -----------------------------------------------------------------------------
static std::vector<Point> circle(Point m, float r) {
    const int n = std::max(12, std::min(64, int(r * 2) + 8));
    std::vector<Point> p;
    for (int i = 0; i < n; ++i) {
        const float t = 6.2831853f * float(i) / float(n);
        p.push_back({m.x + std::cos(t) * r, m.y + std::sin(t) * r});
    }
    return p;
}
void Sketch::disc(Point m, float r, uint32_t color) { shape(circle(m, r), color); }
void Sketch::ring(Point m, float r, uint32_t color, float w) { lines(circle(m, r), color, true, w); }

// -----------------------------------------------------------------------------
// picture: a texture, or a part of it (uv goes from 0 to 1 across the whole picture)
// -----------------------------------------------------------------------------
void Sketch::picture(Point a, Point b, int texture, bool smooth, uint32_t tint, Point uv0, Point uv1) {
    polygon({{a, uv0, 1}, {{b.x, a.y}, {uv1.x, uv0.y}, 1}, {b, uv1, 1}, {{a.x, b.y}, {uv0.x, uv1.y}, 1}}, texture, smooth ? 1 : 0, tint);
}
