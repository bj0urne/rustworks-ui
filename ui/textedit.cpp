// =============================================================================
//  textedit.cpp — typing text
// =============================================================================
//
//  All that you're used to: Shift and the arrows select, Ctrl and the arrows go word
//  by word, Home and End, Ctrl+A, C, X, V, Z and Y, dragging with the mouse, a
//  double click for a word and a triple click for everything.
//
//  Places in a text are counted in bytes. A letter like "ö" has two of them, so
//  every step goes to the next byte at which a letter begins.
// =============================================================================
#include "ui.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cctype>

namespace {
// -----------------------------------------------------------------------------
// before, after: the beginning of the letter before this place, and of the next
//
// How: all bytes of a letter except for the first begin with the bits 10.
// -----------------------------------------------------------------------------
bool inside(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }
size_t before(const std::string& s, size_t at) {
    if (at) --at;
    while (at && inside(s[at])) --at;
    return at;
}
size_t after(const std::string& s, size_t at) {
    if (at < s.size()) ++at;
    while (at < s.size() && inside(s[at])) ++at;
    return at;
}

// -----------------------------------------------------------------------------
// wordBefore, wordAfter: where Ctrl and an arrow key go
//
// How: first over everything that isn't a word, and then over the word.
// -----------------------------------------------------------------------------
bool isWord(char c) { return c == '_' || std::isalnum(static_cast<unsigned char>(c)) || (c & 0x80); }
size_t wordBefore(const std::string& s, size_t at) {
    while (at && !isWord(s[at - 1])) --at;
    while (at && isWord(s[at - 1])) --at;
    return at;
}
size_t wordAfter(const std::string& s, size_t at) {
    while (at < s.size() && !isWord(s[at])) ++at;
    while (at < s.size() && isWord(s[at])) ++at;
    return at;
}

// -----------------------------------------------------------------------------
// lineStart, lineEnd: the line that this place is in
// -----------------------------------------------------------------------------
size_t lineStart(const std::string& s, size_t at) {
    while (at && s[at - 1] != '\n') --at;
    return at;
}
size_t lineEnd(const std::string& s, size_t at) { return std::min(s.find('\n', at), s.size()); }
}  // namespace

// -----------------------------------------------------------------------------
// startEdit: from now on, the letters go into this text
// -----------------------------------------------------------------------------
void Ui::startEdit(UiId id, const std::string& text, bool all) {
    const std::string number = edit_.number;
    edit_ = Edit();
    edit_.number = number;
    edit_.id = id;
    edit_.original = text;
    edit_.cursor = text.size();
    edit_.anchor = all ? 0 : text.size();
    editSeen_ = true;
}

// -----------------------------------------------------------------------------
// takeTyping: has the program asked that this field should be ready to type? (See
// typeInNext.) Then the keys belong to it now.
// -----------------------------------------------------------------------------
bool Ui::takeTyping(UiId id) {
    if (!typeInNext_ || disabled_ || layer_ != int(popups_.size())) return false;  // (a dialog comes before what lies below it)
    typeInNext_ = false;
    edit_.id = 0;
    focus_ = id;
    focusSeen_ = true;
    return true;
}

// -----------------------------------------------------------------------------
// moveCursor: goes to another place. With `select`, everything on the way there is
// selected
// -----------------------------------------------------------------------------
void Ui::moveCursor(const std::string& text, size_t to, bool select) {
    edit_.cursor = std::min(to, text.size());
    if (!select) edit_.anchor = edit_.cursor;
    edit_.blink = 0;
    edit_.typingRun = false;
}

// -----------------------------------------------------------------------------
// replaceSelection: puts something in the place of what's selected
//
// Typing a letter, pasting and deleting are all this. Before each change, the old
// text is kept for Ctrl+Z. Letters typed in a row count as one step.
// -----------------------------------------------------------------------------
bool Ui::replaceSelection(std::string& text, const std::string& with) {
    const size_t from = std::min(edit_.cursor, edit_.anchor), to = std::max(edit_.cursor, edit_.anchor);
    if (from == to && with.empty()) return false;
    const bool letter = !with.empty() && with.size() <= 4 && with != " " && with != "\n";
    if (!(edit_.typingRun && letter && from == to)) edit_.undo.push_back({text, edit_.cursor});
    edit_.redo.clear();
    text.replace(from, to - from, with);
    edit_.cursor = edit_.anchor = from + with.size();
    edit_.goalX = -1;
    edit_.blink = 0;
    edit_.typingRun = letter;
    return true;
}

// -----------------------------------------------------------------------------
// editKeys: does what the keys say. True = the text has changed
//
// `lines` = the text may have several lines, and `page` = how many are visible.
//
// How: Up and Down remember the column in which they began (goalX). So the cursor
// finds its way back to it after a short line.
// -----------------------------------------------------------------------------
bool Ui::editKeys(std::string& text, bool lines, int page) {
    edit_.cursor = std::min(edit_.cursor, text.size());
    edit_.anchor = std::min(edit_.anchor, text.size());
    bool changed = false;
    std::vector<Key> keys;
    keys.swap(keys_);
    for (const Key& k : keys) {
        const bool sh = k.mods & GLFW_MOD_SHIFT, word = k.mods & GLFW_MOD_CONTROL, plain = !(k.mods & GLFW_MOD_ALT);
        const size_t from = std::min(edit_.cursor, edit_.anchor), to = std::max(edit_.cursor, edit_.anchor);
        const bool some = from != to;
        const int goal = edit_.goalX;
        edit_.goalX = -1;
        bool used = plain;
        if (!plain) {
        } else if (k.key == GLFW_KEY_LEFT) {
            moveCursor(text, word ? wordBefore(text, edit_.cursor) : some && !sh ? from : before(text, edit_.cursor), sh);
        } else if (k.key == GLFW_KEY_RIGHT) {
            moveCursor(text, word ? wordAfter(text, edit_.cursor) : some && !sh ? to : after(text, edit_.cursor), sh);
        } else if (k.key == GLFW_KEY_HOME) {
            moveCursor(text, word ? 0 : lineStart(text, edit_.cursor), sh);
        } else if (k.key == GLFW_KEY_END) {
            moveCursor(text, word ? text.size() : lineEnd(text, edit_.cursor), sh);
        } else if (lines && (k.key == GLFW_KEY_UP || k.key == GLFW_KEY_DOWN || k.key == GLFW_KEY_PAGE_UP || k.key == GLFW_KEY_PAGE_DOWN)) {
            const bool up = k.key == GLFW_KEY_UP || k.key == GLFW_KEY_PAGE_UP;
            const int steps = k.key == GLFW_KEY_UP || k.key == GLFW_KEY_DOWN ? 1 : std::max(1, page - 1);
            size_t start = lineStart(text, edit_.cursor);
            const int x = goal >= 0 ? goal : skin_.textWidth(text.substr(start, edit_.cursor - start));
            size_t at = edit_.cursor;
            for (int i = 0; i < steps; ++i) {
                if (up ? start == 0 : lineEnd(text, start) == text.size()) {
                    at = up ? 0 : text.size();
                    break;
                }
                start = up ? lineStart(text, start - 1) : lineEnd(text, start) + 1;
                at = letterAt(text, start, lineEnd(text, start), x);
            }
            moveCursor(text, at, sh);
            edit_.goalX = x;
        } else if (k.key == GLFW_KEY_BACKSPACE || k.key == GLFW_KEY_DELETE) {
            const bool back = k.key == GLFW_KEY_BACKSPACE;
            if (!some)
                edit_.anchor = back ? (word ? wordBefore(text, edit_.cursor) : before(text, edit_.cursor))
                                    : (word ? wordAfter(text, edit_.cursor) : after(text, edit_.cursor));
            edit_.typingRun = false;
            changed |= replaceSelection(text, "");
        } else if (lines && k.key == GLFW_KEY_ENTER) {
            changed |= replaceSelection(text, "\n");
        } else if (word && k.key == GLFW_KEY_A) {
            edit_.anchor = 0;
            edit_.cursor = text.size();
        } else if (word && (k.key == GLFW_KEY_C || k.key == GLFW_KEY_X)) {
            if (some) setClipboard(text.substr(from, to - from));
            if (some && k.key == GLFW_KEY_X) changed |= replaceSelection(text, "");
        } else if (word && k.key == GLFW_KEY_V) {
            std::string s;
            for (const char c : clipboard()) {
                if (c == '\n' && !lines) s += ' ';
                else if (c == '\t') s += "    ";
                else if (c == '\n' || static_cast<unsigned char>(c) >= 32) s += c;
            }
            edit_.typingRun = false;
            changed |= replaceSelection(text, s);
        } else if (word && (k.key == GLFW_KEY_Z || k.key == GLFW_KEY_Y)) {
            const bool redo = k.key == GLFW_KEY_Y || sh;
            std::vector<Edit::Step>&a = redo ? edit_.redo : edit_.undo, &b = redo ? edit_.undo : edit_.redo;
            if (!a.empty()) {
                b.push_back({text, edit_.cursor});
                text = a.back().text;
                edit_.cursor = edit_.anchor = std::min(a.back().cursor, text.size());
                a.pop_back();
                edit_.typingRun = false;
                changed = true;
            }
        } else {
            used = false;
            edit_.goalX = goal;
        }
        if (!used) keys_.push_back(k);
    }
    for (size_t i = 0; i < letters_.size();) {
        const size_t end = after(letters_, i);
        changed |= replaceSelection(text, letters_.substr(i, end - i));
        i = end;
    }
    letters_.clear();
    return changed;
}

// -----------------------------------------------------------------------------
// letterAt: which place in the line is closest to x?
//
// The middle of a letter decides whether it's the place before or behind it.
// -----------------------------------------------------------------------------
size_t Ui::letterAt(const std::string& text, size_t from, size_t to, int x) const {
    int at = 0;
    while (from < to) {
        size_t nextOne = from;
        const int w = skin_.glyph(uiNextLetter(text, nextOne), false).width + 1;
        if (x < at + (w + 1) / 2) break;
        at += w;
        from = nextOne;
    }
    return from;
}

// -----------------------------------------------------------------------------
// drawLine: one line of the text, with the selection behind it and the cursor
// -----------------------------------------------------------------------------
void Ui::drawLine(const std::string& text, size_t from, size_t to, int x, int y, bool active) {
    const auto xOf = [&](size_t at) { return x + (at > from ? skin_.textWidth(text.substr(from, at - from)) + 1 : 0); };
    if (active) {
        const size_t a = std::min(edit_.cursor, edit_.anchor), b = std::max(edit_.cursor, edit_.anchor);
        if (a != b && a <= to && b >= from) {
            const int x0 = xOf(std::max(a, from));
            const int x1 = xOf(std::min(b, to)) + (b > to ? 4 : 0);  // the end of the line is selected too
            painter_.fill({x0 - 1, y, x1 - x0 + 1, UiSkin::LINE}, skin_.color("accent"));
        }
    }
    painter_.text(x, y, text.substr(from, to - from), ink());
    if (active && edit_.cursor >= from && edit_.cursor <= to && edit_.blink < 0.5f)
        painter_.fill({xOf(edit_.cursor) - 1, y, 1, UiSkin::LINE}, skin_.color("text"));
}

// -----------------------------------------------------------------------------
// editLine: a text of one line that's being typed, inside of the given rectangle
//
// If it's longer than the field, it moves so that the cursor can be seen.
// -----------------------------------------------------------------------------
bool Ui::editLine(UiId id, const UiRect& r, std::string& text, const UiTouch& t) {
    editSeen_ = true;
    edit_.blink = edit_.blink + dt_ >= 1.0f ? 0 : edit_.blink + dt_;
    bool changed = false;
    if (hasKeys(id)) changed = editKeys(text, false, 1);
    if (t.pressed || (t.held && dragged_)) {
        const size_t at = letterAt(text, 0, text.size(), mouseX_ - r.x - 2 + edit_.scrollX);
        if (t.pressed && clicks_ == 2) {
            edit_.anchor = wordBefore(text, std::min(text.size(), after(text, at)));
            edit_.cursor = wordAfter(text, edit_.anchor);
        } else if (t.pressed && clicks_ > 2) {
            edit_.anchor = 0;
            edit_.cursor = text.size();
        } else if (clicks_ == 1) {
            moveCursor(text, at, t.held && !t.pressed ? true : shift());
        }
    }
    const int x = skin_.textWidth(text.substr(0, edit_.cursor)), all = skin_.textWidth(text);
    if (x - edit_.scrollX > r.w - 5) edit_.scrollX = x - r.w + 5;
    if (x - edit_.scrollX < 0) edit_.scrollX = x;
    edit_.scrollX = std::max(0, std::min(edit_.scrollX, all - r.w + 5));
    painter_.pushClip(r);
    drawLine(text, 0, text.size(), r.x + 2 - edit_.scrollX, r.y + (r.h - 12) / 2, true);
    painter_.popClip();
    return changed;
}

// -----------------------------------------------------------------------------
// textField: one line of text
//
// The text changes while you type. Escape brings the old one back, and Enter ends
// it. settled() says when it's finished. The hint is shown as long as it's empty.
// -----------------------------------------------------------------------------
bool Ui::textField(const std::string& name, std::string& text, const std::string& hint, const std::string& icon) {
    const UiRect r = next(100, H);
    const UiId id = idOf(name);
    UiTouch t = control(id, r, UiPointer::Text);
    remember(shown(name), r);
    bool changed = false;
    const bool all = takeTyping(id);
    if (focus_ == id && !edit_.id && !disabled_) {
        startEdit(id, text, showFocus_ || all);  // reached with Tab: typing replaces it
        t.pressed |= t.held;  // (another field may have needed the frame of the click to finish)
    }
    bool typing = edit_.id == id;
    if (typing) {
        const bool escape = t.focused && takeKey(GLFW_KEY_ESCAPE);
        if (escape && text != edit_.original) {
            text = edit_.original;
            changed = true;
        }
        const bool enter = t.focused && takeKey(GLFW_KEY_ENTER);
        if (enter || escape || focus_ != id) {
            settled_ = !escape && (enter || text != edit_.original);
            entered_ = enter && !escape;
            edit_.id = 0;
            typing = false;
            if (focus_ == id) focus_ = 0;
        }
    }
    painter_.piece(disabled_ ? "field_off" : typing ? "field_on" : "field", r);
    UiRect inner{r.x + 4, r.y + 2, r.w - 7, r.h - 4};
    if (!icon.empty()) {
        painter_.icon(icon, r.x + 3, r.y + (H - 16) / 2, disabled_ ? 0x60FFFFFFu : 0xFFFFFFFFu);
        inner.x += 16;
        inner.w -= 16;
    }
    if (typing) changed |= editLine(id, inner, text, t);
    else if (!text.empty()) painter_.textCut(inner.x + 2, r.y + TEXT, inner.w - 4, text, ink());
    if (text.empty()) painter_.textCut(inner.x + 3, r.y + TEXT, inner.w - 4, hint, skin_.color("off"));
    return changed;
}

// -----------------------------------------------------------------------------
// textBox: a text of several lines
//
// How: find where every line begins, draw only the visible ones, and scroll when the
// cursor leaves the box. Lines aren't broken, so that you see them as they are.
// -----------------------------------------------------------------------------
bool Ui::textBox(const std::string& name, std::string& text, int height) {
    const UiRect r = next(100, height);
    const UiId id = idOf(name);
    const UiRect view = r.inset(3);
    const int count = int(std::count(text.begin(), text.end(), '\n')) + 1;
    const bool bar = count * UiSkin::LINE > view.h;
    const UiRect inner{view.x, view.y, view.w - (bar ? BAR + 1 : 0), view.h};
    UiTouch t = control(id, inner, UiPointer::Text);
    remember(shown(name), inner);
    int& scroll = memory_[id].scroll;
    bool changed = false;
    const bool all = takeTyping(id);
    if (focus_ == id && !edit_.id && !disabled_) {
        startEdit(id, text, all);
        t.pressed |= t.held;
    }
    bool typing = edit_.id == id;
    if (typing && (focus_ != id || (t.focused && takeKey(GLFW_KEY_ESCAPE)))) {
        settled_ = text != edit_.original;
        edit_.id = 0;
        typing = false;
        if (focus_ == id) focus_ = 0;
    }
    if (typing) {
        editSeen_ = true;
        edit_.blink = edit_.blink + dt_ >= 1.0f ? 0 : edit_.blink + dt_;
        const size_t was = edit_.cursor;
        if (hasKeys(id)) changed = editKeys(text, true, view.h / UiSkin::LINE);
        if (t.pressed || (t.held && dragged_)) {
            size_t start = 0;
            for (int y = view.y - scroll + UiSkin::LINE; mouseY_ >= y && lineEnd(text, start) < text.size(); y += UiSkin::LINE)
                start = lineEnd(text, start) + 1;
            const size_t at = letterAt(text, start, lineEnd(text, start), mouseX_ - inner.x - 2 + edit_.scrollX);
            if (t.pressed && clicks_ == 2) {
                edit_.anchor = wordBefore(text, std::min(text.size(), after(text, at)));
                edit_.cursor = wordAfter(text, edit_.anchor);
            } else if (t.pressed && clicks_ > 2) {
                edit_.anchor = lineStart(text, at);
                edit_.cursor = lineEnd(text, at);
            } else if (clicks_ == 1) {
                moveCursor(text, at, t.held && !t.pressed ? true : shift());
            }
        }
        if (edit_.cursor != was || changed) {  // keep the cursor in view
            const size_t start = lineStart(text, edit_.cursor);
            const int y = int(std::count(text.begin(), text.begin() + long(start), '\n')) * UiSkin::LINE;
            if (y < scroll) scroll = y;
            if (y + UiSkin::LINE > scroll + view.h) scroll = y + UiSkin::LINE - view.h;
            const int x = skin_.textWidth(text.substr(start, edit_.cursor - start));
            if (x - edit_.scrollX > inner.w - 5) edit_.scrollX = x - inner.w + 20;
            if (x - edit_.scrollX < 0) edit_.scrollX = std::max(0, x - 15);
        }
    }
    const int content = (int(std::count(text.begin(), text.end(), '\n')) + 1) * UiSkin::LINE;
    wheel(inner, content, scroll);
    scroll = std::max(0, std::min(scroll, content - view.h));
    painter_.piece(disabled_ ? "field_off" : typing ? "field_on" : "field", r);
    painter_.pushClip(inner);
    size_t start = 0;
    for (int y = view.y - scroll; y < view.bottom(); y += UiSkin::LINE) {
        const size_t end = lineEnd(text, start);
        if (y + UiSkin::LINE > view.y) drawLine(text, start, end, inner.x + 2 - (typing ? edit_.scrollX : 0), y, typing);
        if (end >= text.size()) break;
        start = end + 1;
    }
    painter_.popClip();
    if (bar) scrollbar(idOf(name + "/bar"), {view.right() - BAR, view.y, BAR, view.h}, content, scroll);
    return changed;
}
