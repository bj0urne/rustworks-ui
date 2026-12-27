// =============================================================================
//  skin.cpp — reads the pictures of the interface, and draws with them
// =============================================================================
#include "skin.h"

#include "engine/png.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>

namespace {
// -----------------------------------------------------------------------------
// uiFile: where is this file of assets/ui/?
//
// How: a program can have a look of its own. So first look in assets/ui/ below the folder
// that it was started from, and then in our own, which CMake has written into the program.
// -----------------------------------------------------------------------------
std::string uiFile(const std::string& name) {
    const std::string local = "assets/ui/" + name;
    if (std::ifstream(local, std::ios::binary)) return local;
#ifdef RUSTWORKS_UI_DIR
    return std::string(RUSTWORKS_UI_DIR) + "/" + local;
#else
    return local;
#endif
}

// -----------------------------------------------------------------------------
// readPicture: loads one PNG file of assets/ui/
// -----------------------------------------------------------------------------
bool readPicture(const std::string& name, PngImage& out, std::string& error) {
    const std::string path = uiFile(name);
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = "can't open " + path;
        return false;
    }
    const std::vector<char> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (!decodePng(reinterpret_cast<const uint8_t*>(data.data()), data.size(), out, error)) {
        error = path + ": " + error;
        return false;
    }
    return true;
}

// -----------------------------------------------------------------------------
// complain: says once that the skin has no such piece, icon or color
//
// Why once: it would be asked for 60 times per second.
// -----------------------------------------------------------------------------
void complain(const char* kind, const std::string& name) {
    static std::unordered_map<std::string, bool> said;
    bool& s = said[std::string(kind) + name];
    if (!s) std::fprintf(stderr, "assets/ui/ui.def has no %s named %s\n", kind, name.c_str());
    s = true;
}
}  // namespace

// -----------------------------------------------------------------------------
// UiRect::cut: the overlap of two rectangles
// -----------------------------------------------------------------------------
UiRect UiRect::cut(const UiRect& o) const {
    const int x0 = std::max(x, o.x), y0 = std::max(y, o.y);
    return {x0, y0, std::max(0, std::min(right(), o.right()) - x0), std::max(0, std::min(bottom(), o.bottom()) - y0)};
}

// -----------------------------------------------------------------------------
// uiNextLetter: one letter from a UTF-8 text
//
// How: the first byte says how many follow: 110xxxxx one, 1110xxxx two and
// 11110xxx three. Each of those brings 6 more bits. A broken text gives "?".
// -----------------------------------------------------------------------------
uint32_t uiNextLetter(const std::string& s, size_t& at) {
    const unsigned char c = static_cast<unsigned char>(s[at++]);
    if (c < 0x80) return c;
    const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (!more) return '?';
    uint32_t letter = c & (0x3Fu >> more);
    for (int i = 0; i < more; ++i) {
        if (at >= s.size() || (static_cast<unsigned char>(s[at]) & 0xC0) != 0x80) return '?';
        letter = (letter << 6) | (static_cast<unsigned char>(s[at++]) & 0x3Fu);
    }
    return letter;
}

// -----------------------------------------------------------------------------
// UiSkin::load: reads the pictures and ui.def
//
// How:
// 1. Stack the four pictures on top of each other in one big one.
// 2. Measure the letters: a letter is as wide as its last column with a pixel in
//    it. So a repainted font needs no table of widths.
// 3. Read ui.def, line by line.
// Everything goes into a new skin first. If a file is broken, the old one stays.
// -----------------------------------------------------------------------------
bool UiSkin::load(Renderer& renderer, std::string& error) {
    UiSkin fresh;
    PngImage pics[4];
    const char* const names[4] = {"skin.png", "icons.png", "font.png", "font_bold.png"};
    int top[4];
    for (int i = 0; i < 4; ++i) {
        if (!readPicture(names[i], pics[i], error)) return false;
        top[i] = fresh.atlasH_;
        fresh.atlasW_ = std::max(fresh.atlasW_, pics[i].w);
        fresh.atlasH_ += pics[i].h;
    }
    fresh.atlas_.assign(size_t(fresh.atlasW_) * size_t(fresh.atlasH_), 0);
    for (int i = 0; i < 4; ++i)
        for (int y = 0; y < pics[i].h; ++y)
            for (int x = 0; x < pics[i].w; ++x) {
                const uint8_t* p = &pics[i].rgba[size_t(y * pics[i].w + x) * 4];
                fresh.atlas_[size_t((top[i] + y) * fresh.atlasW_ + x)] =
                    p[0] | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
            }

    for (int bold = 0; bold < 2; ++bold) {
        const PngImage& font = pics[2 + bold];
        const int cell = font.w / 16;
        for (int c = 32; c < 256; ++c) {
            const int x0 = (c - 32) % 16 * cell, y0 = (c - 32) / 16 * LINE;
            int width = 0;
            for (int y = y0; y < y0 + LINE && y < font.h; ++y)
                for (int x = 0; x < cell; ++x)
                    if (font.rgba[size_t(y * font.w + x0 + x) * 4 + 3]) width = std::max(width, x + 1);
            fresh.glyphs_[bold][c] = {{x0, top[2 + bold] + y0, width, LINE}, width};
        }
        fresh.glyphs_[bold][32].width = 3;  // the space has no pixels to measure
        fresh.glyphs_[bold][0xA0].width = 3;
    }

    const std::string path = uiFile("ui.def");
    std::ifstream def(path);
    if (!def) {
        error = "can't open " + path;
        return false;
    }
    std::string line;
    for (int number = 1; std::getline(def, line); ++number) {
        std::istringstream in(line.substr(0, line.find("//")));
        std::string kind, name;
        if (!(in >> kind)) continue;
        in >> name;
        bool fits = true;  // does the piece lie inside its picture?
        if (kind == "piece") {
            Piece p;
            in >> p.at.x >> p.at.y >> p.at.w >> p.at.h >> p.left >> p.top >> p.right >> p.bottom;
            fits = p.at.x >= 0 && p.at.y >= 0 && p.at.w > 0 && p.at.h > 0 && p.at.right() <= pics[0].w &&
                   p.at.bottom() <= pics[0].h;
            p.at.y += top[0];
            fresh.pieces_[name] = p;
        } else if (kind == "icon") {
            int column = 0, row = 0;
            in >> column >> row;
            fits = column >= 0 && row >= 0 && column * 16 + 16 <= pics[1].w && row * 16 + 16 <= pics[1].h;
            Piece& p = fresh.icons_[name];
            p.at = {column * 16, top[1] + row * 16, 16, 16};
            int x0 = 16, y0 = 16, x1 = 0, y1 = 0;  // measure it, so that it can be centered
            for (int y = 0; fits && y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    if (fresh.atlas_[size_t((p.at.y + y) * fresh.atlasW_ + p.at.x + x)] >> 24) {
                        x0 = std::min(x0, x);
                        y0 = std::min(y0, y);
                        x1 = std::max(x1, x + 1);
                        y1 = std::max(y1, y + 1);
                    }
            p.drawn = x1 ? UiRect{x0, y0, x1 - x0, y1 - y0} : UiRect{0, 0, 16, 16};
        } else if (kind == "color") {
            int r = 0, g = 0, b = 0;
            in >> r >> g >> b;
            fresh.colors_[name] = packColor(float(r) / 255.0f, float(g) / 255.0f, float(b) / 255.0f, 1.0f);
        } else {
            fits = false;
        }
        if (!in || !fits) {
            error = path + ", line " + std::to_string(number) + ": can't make sense of \"" + line + "\"";
            return false;
        }
    }

    const std::vector<std::vector<uint32_t>> levels{fresh.atlas_};
    fresh.texture_ = texture_;
    if (texture_ < 0) fresh.texture_ = renderer.createTexture(fresh.atlasW_, fresh.atlasH_, levels, TEX_CLAMP | TEX_ALWAYS_NEAREST);
    else renderer.updateTexture(texture_, fresh.atlasW_, fresh.atlasH_, levels);
    *this = fresh;
    return true;
}

// -----------------------------------------------------------------------------
// piece, icon, color: look something up by its name in ui.def
//
// A name that's missing gives something harmless, and a message in the terminal.
// -----------------------------------------------------------------------------
const UiSkin::Piece& UiSkin::piece(const std::string& name) const {
    static const Piece nothing;
    const auto it = pieces_.find(name);
    if (it != pieces_.end()) return it->second;
    complain("piece", name);
    return nothing;
}

const UiSkin::Piece& UiSkin::icon(const std::string& name) const {
    static const Piece nothing;
    const auto it = icons_.find(name);
    if (it != icons_.end()) return it->second;
    complain("icon", name);
    return nothing;
}

uint32_t UiSkin::color(const std::string& name) const {
    const auto it = colors_.find(name);
    if (it != colors_.end()) return it->second;
    complain("color", name);
    return 0xFFFF00FFu;  // bright pink: hard to miss
}

// -----------------------------------------------------------------------------
// glyph: the picture of a letter
//
// The font has the letters of western Europe. Any other one becomes "?".
// -----------------------------------------------------------------------------
const UiSkin::Glyph& UiSkin::glyph(uint32_t letter, bool bold) const {
    if (letter > 255 || !glyphs_[bold][letter].width) letter = '?';
    return glyphs_[bold][letter];
}

// -----------------------------------------------------------------------------
// textWidth: how many big pixels wide is this text? (one between the letters)
// -----------------------------------------------------------------------------
int UiSkin::textWidth(const std::string& s, bool bold) const {
    int w = 0;
    for (size_t i = 0; i < s.size();) w += glyph(uiNextLetter(s, i), bold).width + 1;
    return std::max(0, w - 1);
}

// -----------------------------------------------------------------------------
// pixels: copies a part of the atlas
// -----------------------------------------------------------------------------
std::vector<uint32_t> UiSkin::pixels(const UiRect& r) const {
    std::vector<uint32_t> out;
    for (int y = r.y; y < r.bottom(); ++y)
        for (int x = r.x; x < r.right(); ++x) out.push_back(atlas_[size_t(y * atlasW_ + x)]);
    return out;
}

// -----------------------------------------------------------------------------
// UiPainter::begin: starts a new frame with empty layers
// -----------------------------------------------------------------------------
void UiPainter::begin(const UiSkin& skin, int scale) {
    skin_ = &skin;
    scale_ = scale;
    layer_ = 0;
    layers_.assign(1, {});
    clips_.assign(1, UiRect{0, 0, 1 << 20, 1 << 20});
}

// -----------------------------------------------------------------------------
// flush: draws everything, from the bottom layer to the top one
// -----------------------------------------------------------------------------
void UiPainter::flush(Renderer& renderer, size_t from, size_t to) {
    renderer.begin2D();
    for (size_t i = from; i < std::min(to, layers_.size()); ++i)
        for (const Batch& b : layers_[i]) renderer.draw2D(b.texture, BlendMode::Alpha, b.corners.data(), uint32_t(b.corners.size()));
}

// -----------------------------------------------------------------------------
// setLayer: what's drawn from now on goes onto this sheet of glass
// -----------------------------------------------------------------------------
void UiPainter::setLayer(int layer) {
    layer_ = layer;
    if (layers_.size() <= size_t(layer)) layers_.resize(size_t(layer) + 1);
}

// -----------------------------------------------------------------------------
// pushClip, popClip: draw only inside this rectangle, and go back
//
// How: they are stacked. A list inside a panel can't draw outside the panel,
// because the new rectangle is cut to the one before. Only a menu may: it starts
// anew.
// -----------------------------------------------------------------------------
void UiPainter::pushClip(const UiRect& r, bool fresh) { clips_.push_back(fresh ? r : r.cut(clips_.back())); }
void UiPainter::popClip() { if (clips_.size() > 1) clips_.pop_back(); }

// -----------------------------------------------------------------------------
// quad: a rectangle with a part of a picture on it, made of two triangles
//
// How: whatever sticks out of the clip rectangle is cut off first, from the
// picture as well as from the rectangle. Then big pixels become real ones.
// -----------------------------------------------------------------------------
void UiPainter::quad(int texture, const UiRect& r, float u0, float v0, float u1, float v1, uint32_t color) {
    const UiRect c = r.cut(clips_.back());
    if (c.w <= 0 || c.h <= 0) return;
    const float du = (u1 - u0) / float(r.w), dv = (v1 - v0) / float(r.h);
    const float cu0 = u0 + du * float(c.x - r.x), cu1 = u0 + du * float(c.right() - r.x);
    const float cv0 = v0 + dv * float(c.y - r.y), cv1 = v0 + dv * float(c.bottom() - r.y);
    std::vector<Batch>& batches = layers_[size_t(layer_)];
    if (batches.empty() || batches.back().texture != texture) batches.push_back({texture, {}});
    std::vector<FxVertex>& v = batches.back().corners;
    const auto corner = [&](int x, int y, float u, float w) {
        FxVertex q{};
        q.pos[0] = float(x * scale_);
        q.pos[1] = float(y * scale_);
        q.uv[0] = u;
        q.uv[1] = w;
        q.color = color;
        v.push_back(q);
    };
    corner(c.x, c.y, cu0, cv0);
    corner(c.right(), c.y, cu1, cv0);
    corner(c.right(), c.bottom(), cu1, cv1);
    corner(c.x, c.y, cu0, cv0);
    corner(c.right(), c.bottom(), cu1, cv1);
    corner(c.x, c.bottom(), cu0, cv1);
}

// -----------------------------------------------------------------------------
// part: draws a rectangle of the atlas, stretched over r
// -----------------------------------------------------------------------------
void UiPainter::part(const UiRect& r, const UiRect& from, uint32_t color) {
    if (from.w <= 0 || from.h <= 0) return;
    const float w = float(skin_->atlasWidth()), h = float(skin_->atlasHeight());
    quad(skin_->texture(), r, float(from.x) / w, float(from.y) / h, float(from.right()) / w, float(from.bottom()) / h, color);
}

// -----------------------------------------------------------------------------
// piece: draws a button, field or panel in any size
//
// Why: stretching a whole button would make its round corners blurry and wide.
//
// How: cut it into 3 x 3 parts. The corners keep their size, the edges are only
// stretched along their length, and the middle fills the rest.
//
// frame: the same without the part in the middle, for something that lies over the
// 3D view
// -----------------------------------------------------------------------------
void UiPainter::piece(const std::string& name, const UiRect& r, uint32_t tint) { parts(name, r, tint, true); }
void UiPainter::frame(const std::string& name, const UiRect& r, uint32_t tint) { parts(name, r, tint, false); }

// -----------------------------------------------------------------------------
// parts: draws the 3 x 3 parts, or only the 8 at the edge
// -----------------------------------------------------------------------------
void UiPainter::parts(const std::string& name, const UiRect& r, uint32_t tint, bool middle) {
    const UiSkin::Piece& p = skin_->piece(name);
    const int sx[4] = {p.at.x, p.at.x + p.left, p.at.right() - p.right, p.at.right()};
    const int sy[4] = {p.at.y, p.at.y + p.top, p.at.bottom() - p.bottom, p.at.bottom()};
    const int dx[4] = {r.x, r.x + p.left, r.right() - p.right, r.right()};
    const int dy[4] = {r.y, r.y + p.top, r.bottom() - p.bottom, r.bottom()};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            if (middle || i != 1 || j != 1)
                part({dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j]},
                     {sx[i], sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j]}, tint);
}

// -----------------------------------------------------------------------------
// icon: draws a 16 x 16 icon at x, y
// iconIn: draws it in the middle of a rectangle
//
// Why: most icons don't fill their 16 x 16 evenly. If those were centered, the picture
// in them wouldn't be. So only the part that has something in it counts. If one pixel
// is left over, it goes to the right or the bottom.
// -----------------------------------------------------------------------------
void UiPainter::icon(const std::string& name, int x, int y, uint32_t tint) {
    part({x, y, 16, 16}, skin_->icon(name).at, tint);
}

void UiPainter::iconIn(const std::string& name, const UiRect& in, uint32_t tint) {
    const UiRect& d = skin_->icon(name).drawn;
    icon(name, in.x + (in.w - d.w) / 2 - d.x, in.y + (in.h - d.h) / 2 - d.y, tint);
}

// -----------------------------------------------------------------------------
// fill: a rectangle in one color
//
// How: it's the white piece of the skin, colored. Only its middle is used, so that
// nothing of its neighbors can be seen at the edges.
// -----------------------------------------------------------------------------
void UiPainter::fill(const UiRect& r, uint32_t color) {
    const UiRect& w = skin_->piece("white").at;
    part(r, {w.x + 1, w.y + 1, 1, 1}, color);
}

// -----------------------------------------------------------------------------
// text: writes a line, letter by letter
// -----------------------------------------------------------------------------
int UiPainter::text(int x, int y, const std::string& s, uint32_t color, bool bold) {
    for (size_t i = 0; i < s.size();) {
        const UiSkin::Glyph& g = skin_->glyph(uiNextLetter(s, i), bold);
        part({x, y, g.width, UiSkin::LINE}, {g.at.x, g.at.y, g.width, UiSkin::LINE}, color);
        x += g.width + 1;
    }
    return x;
}

// -----------------------------------------------------------------------------
// textCut: writes a line that never gets wider than `width`
//
// How: if it's too long, take letters away until "..." fits behind the rest.
// -----------------------------------------------------------------------------
void UiPainter::textCut(int x, int y, int width, const std::string& s, uint32_t color, bool bold) {
    if (skin_->textWidth(s, bold) <= width) {
        text(x, y, s, color, bold);
        return;
    }
    const int room = width - skin_->textWidth("...", bold) - 1;
    size_t end = 0;
    int w = 0;
    while (end < s.size()) {
        size_t next = end;
        w += skin_->glyph(uiNextLetter(s, next), bold).width + 1;
        if (w > room) break;
        end = next;
    }
    if (room > 0) text(x, y, s.substr(0, end) + "...", color, bold);
}

// -----------------------------------------------------------------------------
// picture: draws a whole texture of the renderer
// -----------------------------------------------------------------------------
void UiPainter::picture(const UiRect& r, int texture, uint32_t tint) { quad(texture, r, 0, 0, 1, 1, tint); }
