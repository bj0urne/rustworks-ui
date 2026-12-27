// =============================================================================
//  skin.h — what our own user interface looks like, and drawing it
// =============================================================================
//
//  The interface is made of three layers, and a canvas that it draws on (canvas.h):
//
//    skin.*      the pictures (letters, icons, buttons) and drawing them    <- here
//    ui.*        the controls: what a button or a list does
//    testpage.*  a page with all of them on it, to try them out
//
//  Nothing is drawn by code: every button, letter and icon is cut out of the
//  picture files in assets/ui/. The file ui.def there says where each one is. So
//  the whole look can be changed in a paint program.
//
//  Sizes are in "big pixels". On a screen with many pixels, one big pixel is
//  2 x 2 or 3 x 3 real ones, always a whole number, so everything stays sharp.
// =============================================================================
#pragma once

#include "canvas.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// -----------------------------------------------------------------------------
// UiRect: a rectangle on the screen, in big pixels
//
// How: x, y is the top left corner, and it's w wide and h high.
// -----------------------------------------------------------------------------
struct UiRect {
    int x = 0, y = 0, w = 0, h = 0;
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    // inset: the same rectangle, but smaller by `n` on every side
    UiRect inset(int n) const { return {x + n, y + n, w - 2 * n, h - 2 * n}; }
    // cut: the part that lies inside `o` as well (0 wide if there's none)
    UiRect cut(const UiRect& o) const;
};

// -----------------------------------------------------------------------------
// UiSkin: the pictures of the interface
//
// Why: the graphics card is fastest when it doesn't have to switch between
// pictures. So all files are put next to each other into one big one (an "atlas"),
// and the whole interface is usually drawn in a single go.
// -----------------------------------------------------------------------------
class UiSkin {
public:
    // Reads assets/ui/. Calling it again reads the files again (after you have
    // repainted them). False means that something is wrong, and `error` says what.
    bool load(UiCanvas& canvas, std::string& error);

    // A piece of the skin: where it is, and how much of each side is border.
    struct Piece {
        UiRect at;
        int left = 0, top = 0, right = 0, bottom = 0;
        UiRect drawn;  // icons: which part of the 16 x 16 has something in it
    };
    const Piece& piece(const std::string& name) const;
    const Piece& icon(const std::string& name) const;
    uint32_t color(const std::string& name) const;

    // How wide a text is. The letters are 12 high, in every font.
    int textWidth(const std::string& utf8, bool bold = false) const;
    // One letter: where it is in the atlas, and how wide.
    struct Glyph {
        UiRect at;
        int width = 0;
    };
    const Glyph& glyph(uint32_t letter, bool bold) const;

    int texture() const { return texture_; }
    int atlasWidth() const { return atlasW_; }
    int atlasHeight() const { return atlasH_; }
    // The pixels of a part of the atlas, for the mouse pointer.
    std::vector<uint32_t> pixels(const UiRect& r) const;

    static constexpr int LINE = 12;  // the height of a line of text

private:
    std::unordered_map<std::string, Piece> pieces_, icons_;
    std::unordered_map<std::string, uint32_t> colors_;
    Glyph glyphs_[2][256];
    std::vector<uint32_t> atlas_;
    int atlasW_ = 0, atlasH_ = 0, texture_ = -1;
};

// -----------------------------------------------------------------------------
// uiNextLetter: reads one letter of a UTF-8 text, and moves `at` behind it
//
// Why: in UTF-8, a letter like "ö" is two bytes long. So texts can't simply be
// read byte by byte.
// -----------------------------------------------------------------------------
uint32_t uiNextLetter(const std::string& s, size_t& at);

// -----------------------------------------------------------------------------
// UiPainter: collects everything that is to be drawn in a frame
//
// Why: an open menu is drawn while the panel below it is still being made, but it
// has to end up on top. So the painter has several layers, like sheets of glass,
// and draws them from the bottom to the top at the end.
//
// How: the functions below only write down triangles. flush() sends them off.
// -----------------------------------------------------------------------------
class UiPainter {
public:
    void begin(const UiSkin& skin, int scale);
    void flush(UiCanvas& canvas, size_t from = 0, size_t to = 1000);  // which layers

    void setLayer(int layer);
    int layer() const { return layer_; }
    // Nothing is drawn outside the clip rectangle. pushClip makes it smaller
    // (`fresh` starts anew from the given one), popClip goes back.
    void pushClip(const UiRect& r, bool fresh = false);
    void popClip();
    const UiRect& clip() const { return clips_.back(); }

    void piece(const std::string& name, const UiRect& r, uint32_t tint = 0xFFFFFFFFu);
    // Only the border of a piece: what's in the middle stays visible.
    void frame(const std::string& name, const UiRect& r, uint32_t tint = 0xFFFFFFFFu);
    void icon(const std::string& name, int x, int y, uint32_t tint = 0xFFFFFFFFu);
    // The same, but what's drawn in it comes in the middle of `in`.
    void iconIn(const std::string& name, const UiRect& in, uint32_t tint = 0xFFFFFFFFu);
    void fill(const UiRect& r, uint32_t color);
    // Writes a line of text with its top left corner at x, y. Returns where it ends.
    int text(int x, int y, const std::string& s, uint32_t color, bool bold = false);
    // The same, but with "..." at the end if it's wider than `width`.
    void textCut(int x, int y, int width, const std::string& s, uint32_t color, bool bold = false);
    // Any texture of the canvas, for example one that the program has made.
    void picture(const UiRect& r, int texture, uint32_t tint = 0xFFFFFFFFu);

private:
    // Triangles that use the same texture, one after the other.
    struct Batch {
        int texture;
        std::vector<UiCorner> corners;
    };
    const UiSkin* skin_ = nullptr;
    int scale_ = 1, layer_ = 0;
    std::vector<std::vector<Batch>> layers_;
    std::vector<UiRect> clips_;

    void quad(int texture, const UiRect& r, float u0, float v0, float u1, float v1, uint32_t color);
    void part(const UiRect& r, const UiRect& from, uint32_t color);
    void parts(const std::string& name, const UiRect& r, uint32_t tint, bool middle);
};
