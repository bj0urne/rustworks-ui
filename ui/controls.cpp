// =============================================================================
//  controls.cpp — the single controls: buttons, ticks, sliders, numbers, colors
// =============================================================================
//
//  They all work the same way:
//    1. next() says where the control goes.
//    2. control() says what the mouse and the keys are doing there.
//    3. Change the value if something has happened.
//    4. Draw it with the pieces of the skin, as it is now.
// =============================================================================
#include "ui.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

// -----------------------------------------------------------------------------
// clampf: keeps a number between two others
// -----------------------------------------------------------------------------
static float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

namespace {
// -----------------------------------------------------------------------------
// numberText: writes a number the short way
//
// "12.50" says no more than "12.5", but takes longer to read. So zeros at the end
// are left away.
// -----------------------------------------------------------------------------
std::string numberText(float v, int decimals) {
    char s[64];
    std::snprintf(s, sizeof s, "%.*f", decimals, double(v));
    std::string t = s;
    if (t.find('.') != std::string::npos) {
        while (t.back() == '0') t.pop_back();
        if (t.back() == '.') t.pop_back();
    }
    return t == "-0" ? "0" : t;
}

// -----------------------------------------------------------------------------
// Calculator: works out what was typed into a number field
//
// Why: "three walls of 64" is quicker typed as 3*64 than worked out in your head.
//
// How: sum() adds up products, product() multiplies values, and value() is a number
// or something in brackets. So * and / automatically come before + and -.
// -----------------------------------------------------------------------------
struct Calculator {
    const char* at;
    bool ok = true;
    char peek() {
        while (*at == ' ') ++at;
        return *at;
    }
    double value() {
        const char c = peek();
        if (c == '-') { ++at; return -value(); }
        if (c == '+') { ++at; return value(); }
        if (c == '(') {
            ++at;
            const double v = sum();
            if (peek() == ')') ++at;
            else ok = false;
            return v;
        }
        if ((c < '0' || c > '9') && c != '.') { ok = false; return 0; }
        char* end = nullptr;
        const double v = std::strtod(at, &end);
        if (end == at) ok = false;
        at = end;
        return v;
    }
    double product() {
        double v = value();
        while (ok && (peek() == '*' || peek() == '/')) {
            if (*at++ == '*') v *= value();
            else v /= value();
        }
        return v;
    }
    double sum() {
        double v = product();
        while (ok && (peek() == '+' || peek() == '-')) {
            if (*at++ == '+') v += product();
            else v -= product();
        }
        return v;
    }
};

// -----------------------------------------------------------------------------
// calculate: the result, or false if it isn't a calculation
//
// A comma counts as a decimal point, because that's how many people write it.
// -----------------------------------------------------------------------------
bool calculate(std::string s, float& out) {
    std::replace(s.begin(), s.end(), ',', '.');
    Calculator c{s.c_str()};
    const double v = c.sum();
    if (!c.ok || c.peek() || !std::isfinite(v)) return false;
    out = float(v);
    return true;
}

}  // namespace

// -----------------------------------------------------------------------------
// fromHsv, toHsv: between red/green/blue and hue/saturation/brightness
//
// Why: the hue (which color of the rainbow), the saturation (how colorful) and the
// brightness are how people think about colors. Screens want red, green and blue.
//
// How: going around the rainbow, one of the three is always full, one is empty, and
// one is on its way up or down. All parts are from 0 to 1.
// -----------------------------------------------------------------------------
void fromHsv(float h, float s, float v, float out[3]) {
    for (int i = 0; i < 3; ++i) {
        const float shift[3] = {0, 4, 2};
        const float k = std::fmod(h * 6 + shift[i] + 6, 6.0f);  // where on the way around?
        out[i] = v * (1 - s + s * clampf(std::fabs(k - 3) - 1, 0, 1));
    }
}

void toHsv(const float c[3], float& h, float& s, float& v) {
    const float most = std::max({c[0], c[1], c[2]}), least = std::min({c[0], c[1], c[2]}), range = most - least;
    v = most;
    s = most > 0 ? range / most : 0;
    if (range <= 0) return;  // gray has no hue: keep the last one
    if (most == c[0]) h = (c[1] - c[2]) / range / 6;
    else if (most == c[1]) h = (2 + (c[2] - c[0]) / range) / 6;
    else h = (4 + (c[0] - c[1]) / range) / 6;
    if (h < 0) h += 1;
}

// -----------------------------------------------------------------------------
// label: a short text, on the height of the field next to it
// -----------------------------------------------------------------------------
void Ui::label(const std::string& text, const std::string& color, bool bold) {
    const UiRect r = next(skin_.textWidth(text, bold), H);
    painter_.textCut(r.x, r.y + TEXT, r.w, text, ink(color.c_str()), bold);
    lastId_ = 0;
    lastHover_ = false;
}

// -----------------------------------------------------------------------------
// paragraph: a longer text that is broken into lines
//
// How: put word after word into the line until one doesn't fit. \n always begins a
// new line.
// -----------------------------------------------------------------------------
void Ui::paragraph(const std::string& text, const std::string& color) {
    const int wide = areas_.back().width;
    std::vector<std::string> lines(1);
    for (size_t i = 0; i < text.size();) {
        const size_t end = std::min(text.find_first_of(" \n", i), text.size());
        const std::string word = text.substr(i, end - i);
        if (!lines.back().empty() && skin_.textWidth(lines.back() + " " + word) > wide) lines.emplace_back();
        lines.back() += (lines.back().empty() ? "" : " ") + word;
        if (end < text.size() && text[end] == '\n') lines.emplace_back();
        i = end + 1;
    }
    const UiRect r = next(1, int(lines.size()) * 11 + 2);
    for (size_t i = 0; i < lines.size(); ++i) painter_.text(r.x, r.y + int(i) * 11, lines[i], ink(color.c_str()));
}

// -----------------------------------------------------------------------------
// section: a heading with a dotted line behind it
// -----------------------------------------------------------------------------
void Ui::section(const std::string& title) {
    row({0});
    const UiRect r = next(1, 14);
    const int end = painter_.text(r.x, r.y + 2, title, ink("heading"), true);
    for (int x = end + 3; x < r.right(); x += 3) painter_.fill({x, r.y + 8, 1, 1}, ink("line"));
}

// -----------------------------------------------------------------------------
// fold: a heading that can be opened and closed. Returns whether it's open
// -----------------------------------------------------------------------------
bool Ui::fold(const std::string& title, bool& open) {
    row({0});
    const UiRect r = next(1, ROW);
    const UiId id = idOf(title);
    const UiTouch t = control(id, r);
    remember(shown(title), r);
    if (t.clicked) open = !open;
    if (t.hover) painter_.piece("row_hot", r);
    painter_.icon(open ? "down" : "right", r.x - 3, r.y + (r.h - 16) / 2, 0xFFFFFFFFu);
    const int end = painter_.text(r.x + 13, r.y + (r.h - UiSkin::LINE) / 2, shown(title), ink("heading"), true);
    for (int x = end + 3; x < r.right(); x += 3) painter_.fill({x, r.y + r.h / 2, 1, 1}, ink("line"));
    focusRing(id, r);
    return open;
}

// -----------------------------------------------------------------------------
// faceOf: the flat part of a button, without its outline and its edges
//
// Icons are centered on this, because it's what looks like the button. A raised button
// has a thick front at the bottom. A pressed one is 2 pixels lower, and only a thin edge
// of its front is left. A disabled one is flat.
// -----------------------------------------------------------------------------
UiRect faceOf(const UiRect& r, bool pressed, bool off) {
    if (off) return r.inset(1);
    if (pressed) return {r.x + 1, r.y + 3, r.w - 2, r.h - 5};
    return {r.x + 1, r.y + 1, r.w - 2, r.h - 5};
}

// -----------------------------------------------------------------------------
// button: click it, and it returns true
//
// Its front is darker, which makes it look thick. Pressed, it goes down by two
// pixels and most of the front is gone, so you can see it move.
//
// In a dialog, Enter presses the main (orange) button.
// -----------------------------------------------------------------------------
bool Ui::button(const std::string& name, const std::string& icon, UiLook look) {
    const std::string text = shown(name);
    const bool main = look == UiLook::Main;
    const int wide = skin_.textWidth(text, main) + (icon.empty() ? 0 : 18);
    const UiRect r = next(wide + 12, H);
    const UiId id = idOf(name);
    UiTouch t = control(id, r);
    remember(text, r);
    if (look == UiLook::Main && !disabled_ && layer_ > 0 && layer_ == int(popups_.size()) &&
        popups_.back().side == Side::Middle && !edit_.id && takeKey(GLFW_KEY_ENTER))
        t.clicked = true;
    const bool down = t.held && t.hover;
    painter_.piece(disabled_                ? "button_off"
                   : look == UiLook::On || (down && main) ? "button_on"
                   : down                   ? "button_down"
                   : main                   ? (t.hover ? "main_hot" : "main")
                                            : (t.hover ? "button_hot" : "button"), r);
    const int dy = down || (look == UiLook::On && !disabled_) ? 2 : 0;
    // The icon and the text are centered together.
    const int before = icon.empty() ? 0 : skin_.icon(icon).drawn.w + 5;
    const int x = r.x + std::max(3, (r.w - before - skin_.textWidth(text, main)) / 2);
    const uint32_t color = ink(main || look == UiLook::On ? "light" : "text");
    if (!icon.empty()) {
        painter_.iconIn(icon, {x, r.y + 1 + dy, before - 5, r.h - 5}, disabled_ ? 0x60FFFFFFu : 0xFFFFFFFFu);
    }
    painter_.textCut(x + before, r.y + TEXT - 1 + dy, r.right() - x - before - 3, text, color, main);
    focusRing(id, r);
    return t.clicked;
}

// -----------------------------------------------------------------------------
// iconButton: a button with only a picture. Give it a tip()!
//
// The normal size is a big key, for tools. With another size, it's an ordinary small button,
// and with UiLook::Main the orange one.
//
// How a big key moves: pressed, it's the same key, only 3 pixels lower (SINK). There are
// no shadows, because the moving alone shows how deep it is.
// -----------------------------------------------------------------------------
bool Ui::iconButton(const std::string& name, const std::string& icon, bool on, int size, UiLook look) {
    const bool big = size == TOOL;
    const UiRect r = next(size, big ? KEY : size);
    const UiId id = idOf(name);
    const UiTouch t = control(id, r);
    remember(shown(name), r);
    const bool down = t.held && t.hover;
    const uint32_t tint = disabled_ ? 0x60FFFFFFu : 0xFFFFFFFFu;
    if (big) {
        const int sink = disabled_ || !(on || down) ? 0 : SINK;
        painter_.piece(disabled_ ? "key_off" : on ? "key_on" : down ? "key_down" : t.hover ? "key_hot" : "key", {r.x, r.y + sink, r.w, r.h - sink});
        painter_.iconIn(icon, {r.x + 1, r.y + 1 + sink, r.w - 2, r.h - FRONT - 2}, tint);
    } else {
        const bool main = look == UiLook::Main;
        painter_.piece(disabled_ ? "button_dim" : on || (down && main) ? "button_on" : down ? "button_down"
                       : main ? (t.hover ? "main_hot" : "main") : t.hover ? "button_hot" : "button", r);
        painter_.iconIn(icon, faceOf(r, !disabled_ && (down || on), false), tint);
    }
    focusRing(id, r);
    return t.clicked;
}

// -----------------------------------------------------------------------------
// join: the next iconButton in the row stands right next to the last one
//
// Why one pixel more than the gap: both have a dark outline, and they share it. Two
// lines next to each other would be too thick.
// -----------------------------------------------------------------------------
void Ui::join() { areas_.back().x -= GAP + 1; }

// -----------------------------------------------------------------------------
// checkbox: yes or no. A click on the text counts too
// -----------------------------------------------------------------------------
bool Ui::checkbox(const std::string& name, bool& value) {
    const std::string text = shown(name);
    const UiRect r = next(skin_.textWidth(text) + 17, H);
    const UiId id = idOf(name);
    const UiTouch t = control(id, r);
    remember(text, r);
    if (t.clicked) { value = !value; settled_ = true; }
    painter_.piece(value ? "check_on" : "check", {r.x, r.y + (H - 12) / 2, 12, 12}, disabled_ ? 0x80FFFFFFu : 0xFFFFFFFFu);
    painter_.textCut(r.x + 16, r.y + TEXT, r.w - 16, text, ink(t.hover ? "heading" : "text"));
    focusRing(id, r);
    return t.clicked;
}

// -----------------------------------------------------------------------------
// radio: one of several. All with the same `value` belong together, and `mine` is
// what it becomes if this one is chosen
// -----------------------------------------------------------------------------
bool Ui::radio(const std::string& name, int& value, int mine) {
    const std::string text = shown(name);
    const UiRect r = next(skin_.textWidth(text) + 17, H);
    const UiId id = idOf(name);
    const UiTouch t = control(id, r);
    remember(text, r);
    const bool changed = t.clicked && value != mine;
    if (changed) { value = mine; settled_ = true; }
    painter_.piece(value == mine ? "radio_on" : "radio", {r.x, r.y + (H - 12) / 2, 12, 12}, disabled_ ? 0x80FFFFFFu : 0xFFFFFFFFu);
    painter_.textCut(r.x + 16, r.y + TEXT, r.w - 16, text, ink(t.hover ? "heading" : "text"));
    focusRing(id, r);
    return changed;
}

// -----------------------------------------------------------------------------
// choice: a row of buttons that are stuck together, and one of them is down
//
// Why: for two to five short words, it's better than a dropdown: you see all of
// them at once, and one click is enough. The arrow keys work too.
// -----------------------------------------------------------------------------
bool Ui::choice(const std::string& name, const std::vector<std::string>& items, int& index) {
    int natural = 0;
    for (const std::string& s : items) natural += skin_.textWidth(s) + 12;
    const UiRect r = next(natural, H);
    const UiId id = idOf(name);
    const UiTouch t = control(id, r);
    const int n = int(items.size()), before = index;
    for (int i = 0; i < n; ++i) {
        const int x0 = r.x + (r.w + 1) * i / n, x1 = r.x + (r.w + 1) * (i + 1) / n;
        const UiRect b{x0, r.y, x1 - x0 + (i + 1 < n ? 1 : -1), r.h};
        const bool here = t.hover && b.contains(mouseX_, mouseY_);
        if (here && t.pressed) index = i;
        const bool on = i == index;
        painter_.piece(disabled_ ? "button_off" : on ? "button_on" : here ? "button_hot" : "button", b);
        middle({b.x, b.y - 1 + (on && !disabled_ ? 2 : 0), b.w, b.h}, items[size_t(i)], ink(on ? "light" : "text"));
        remember(items[size_t(i)], b);
    }
    if (t.focused && takeKey(GLFW_KEY_LEFT)) index = std::max(0, index - 1);
    if (t.focused && takeKey(GLFW_KEY_RIGHT)) index = std::min(n - 1, index + 1);
    focusRing(id, r);
    if (index != before) settled_ = true;
    return index != before;
}

// -----------------------------------------------------------------------------
// slider: a knob in a groove, for values where "about there" is good enough
//
// The number is written at the right end. A click in the groove brings the knob
// there. With the keys: left and right.
// -----------------------------------------------------------------------------
bool Ui::slider(const std::string& name, float& value, float lo, float hi, float step, int decimals) {
    int room = 0;  // for the number: with all its decimals, or "1.55" would run into the groove
    for (const float end : {lo, hi}) {
        char s[32];
        std::snprintf(s, sizeof s, "%.*f", decimals, double(end));
        room = std::max(room, skin_.textWidth(s) + 6);
    }
    const UiRect r = next(80 + room, H);
    const UiId id = idOf(name);
    const UiTouch t = control(id, r);
    remember(shown(name), {r.x, r.y, r.w - room, r.h});
    const float before = value;
    const int travel = std::max(1, r.w - room - 10);
    if (t.held || t.released) {
        const float part = clampf(float(mouseX_ - r.x - 5) / float(travel), 0, 1);
        value = lo + std::round(part * (hi - lo) / step) * step;
    }
    if (t.focused && takeKey(GLFW_KEY_LEFT)) { value -= step; settled_ = true; }
    if (t.focused && takeKey(GLFW_KEY_RIGHT)) { value += step; settled_ = true; }
    value = clampf(value, lo, hi);
    if (t.released) settled_ = true;
    const int x = r.x + int(std::round(float(travel) * (hi > lo ? (value - lo) / (hi - lo) : 0)));
    const uint32_t tint = disabled_ ? 0x80FFFFFFu : 0xFFFFFFFFu;
    painter_.piece("groove", {r.x, r.y + (H - 6) / 2, travel + 10, 6}, tint);
    if (x > r.x + 2) painter_.piece("groove_on", {r.x, r.y + (H - 6) / 2, x - r.x + 6, 6}, tint);
    painter_.piece("knob", {x, r.y + 1, 10, H - 2}, t.hover && !t.held ? uiColor(1, 0.96f, 0.86f, 1) : tint);
    const std::string s = numberText(value, decimals);
    painter_.text(r.right() - skin_.textWidth(s), r.y + TEXT, s, ink());
    focusRing(id, r);
    return value != before;
}

// -----------------------------------------------------------------------------
// numberField: a number that can be dragged with the mouse or typed
//
// How:
// - Drag to the left or right: every two pixels are a step. With Shift ten times as
//   fast, with Ctrl ten times as slow.
// - Click, or press Enter: type it. Calculations are allowed, like 3*64+8.
// - Enter, Tab or a click somewhere else takes the new number, Escape doesn't.
//
// While it's typed, the text lives in edit_.number. The number itself only changes
// when you're done, or it would jump to 6 on the way to 64.
// -----------------------------------------------------------------------------
bool Ui::numberField(UiId id, const UiRect& r, float& value, const UiNumber& how) {
    const float before = value;
    const bool typing = edit_.id == id;
    const UiTouch t = control(id, r, typing ? UiPointer::Text : UiPointer::LeftRight);
    const int tag = how.tag.empty() ? 0 : 13;
    const UiRect inner{r.x + 3 + tag, r.y + 2, r.w - 6 - tag, r.h - 4};
    if (typing) {
        editSeen_ = true;
        const bool enter = t.focused && takeKey(GLFW_KEY_ENTER);
        const bool escape = t.focused && takeKey(GLFW_KEY_ESCAPE);
        if (enter || escape || focus_ != id) {
            float v = 0;
            if (!escape && calculate(edit_.number, v)) value = clampf(v, how.lo, how.hi);
            edit_.id = 0;
            settled_ = value != before;
        }
    } else {
        if (t.pressed) dragStart_ = value;
        if (t.held && dragged_) {
            const float speed = shift() ? 10.0f : ctrl() ? 0.1f : 1.0f;
            const float steps = std::trunc(float(mouseX_ - pressX_) / 2.0f);
            value = clampf(dragStart_ + steps * how.step * speed, how.lo, how.hi);
            if (how.decimals == 0) value = std::round(value);
        }
        if (t.released && dragged_) settled_ = value != dragStart_;
        const float steps = !t.focused ? 0.0f : takeKey(GLFW_KEY_UP) ? 1.0f : takeKey(GLFW_KEY_DOWN) ? -1.0f : 0.0f;
        if (steps != 0) {
            value = clampf(value + steps * how.step, how.lo, how.hi);
            settled_ = true;
        }
        // Typing a digit starts typing too, and replaces the old number.
        const bool digit = t.focused && !letters_.empty() && std::string("0123456789-.(").find(letters_[0]) != std::string::npos;
        if (((t.clicked && !(t.released && dragged_)) || digit) && !edit_.id) {
            edit_.number = numberText(value, how.decimals);
            startEdit(id, edit_.number, true);
        }
    }
    painter_.piece(disabled_ ? "field_off" : edit_.id == id ? "field_on" : "field", r);
    if (tag) {
        painter_.piece("tag", {r.x, r.y + 1, 14, r.h - 2}, disabled_ ? ink() : skin_.color(how.tagColor));
        middle({r.x + 1, r.y, 13, r.h - 1}, how.tag, skin_.color("light"), true);
    }
    if (edit_.id == id) {
        editLine(id, inner, edit_.number, t);
    } else {
        const std::string s = numberText(value, how.decimals);
        painter_.textCut(inner.x + std::max(1, (inner.w - skin_.textWidth(s)) / 2), r.y + TEXT, inner.w, s,
                         ink(t.hover ? "heading" : "text"));
    }
    focusRing(id, r);
    return value != before;
}

// -----------------------------------------------------------------------------
// number: the number field, with - and + at its sides if wanted
//
// The three share their outlines, so they look like one thing. Therefore the field begins
// one pixel before the button ends, and is drawn over it.
// -----------------------------------------------------------------------------
bool Ui::number(const std::string& name, float& value, const UiNumber& how) {
    const UiRect r = next(how.buttons ? 2 * STEP + 28 : 50, H);
    const UiId id = idOf(name);
    if (!how.buttons) {
        remember(shown(name), r);
        return numberField(id, r, value, how);
    }
    const float before = value;
    bool changed = false;
    for (const int side : {-1, 1}) {
        const UiRect b{side < 0 ? r.x : r.right() - STEP, r.y, STEP, r.h};
        const UiTouch t = control(idOf(name + (side < 0 ? "/-" : "/+")), b, UiPointer::Arrow, false);
        remember(shown(name) + (side < 0 ? " -" : " +"), b);
        if (t.clicked) {
            // next: the first stop that lies beyond the value, on this side of it
            const auto next = [&] {
                float found = value;
                for (const float s : how.stops)
                    if (side > 0 ? s > value * 1.01f && found == value : s < value * 0.99f) found = s;
                return found;
            };
            const float now = !how.stops.empty() ? next() : !how.doubles ? value + float(side) * how.step : side > 0 ? value * 2 : how.decimals ? value / 2 : std::floor(value / 2);
            value = clampf(now, how.lo, how.hi);
            settled_ = true;
        }
        const bool down = t.held && t.hover;
        painter_.piece(disabled_ ? "button_off" : down ? "button_down" : t.hover ? "button_hot" : "button", b);
        painter_.iconIn(side < 0 ? "minus" : "plus", faceOf(b, down, disabled_), disabled_ ? 0x60FFFFFFu : 0xFFFFFFFFu);
    }
    const UiRect field{r.x + STEP - 1, r.y, r.w - 2 * STEP + 2, r.h};
    remember(shown(name), field);
    changed = numberField(id, field, value, how);
    return changed || value != before;
}

bool Ui::number(const std::string& name, int& value, const UiNumber& how) {
    float v = float(value);
    const bool changed = number(name, v, how);
    if (changed) value = int(std::lround(v));
    return changed;
}

// -----------------------------------------------------------------------------
// dropdown: shows the current one, and all of them if you click it
//
// How: the list is a popup that hangs below the field. The up and down keys change
// the value directly while it's closed.
// -----------------------------------------------------------------------------
bool Ui::dropdown(const std::string& name, const std::vector<std::string>& items, int& index) {
    int widest = 0;
    for (const std::string& s : items) widest = std::max(widest, skin_.textWidth(s));
    const UiRect r = next(widest + H + 12, H);
    const UiId id = idOf(name);
    const UiTouch t = control(id, r);
    remember(shown(name), r);
    const int n = int(items.size()), before = index;
    const bool open = size_t(layer_) < popups_.size() && popups_[size_t(layer_)].id == id;
    if (t.clicked && n) {
        pushPopup(id, r, Side::Below);
        popups_.back().cursor = index;
    }
    if (t.focused && takeKey(GLFW_KEY_DOWN)) index = std::min(n - 1, index + 1);
    if (t.focused && takeKey(GLFW_KEY_UP)) index = std::max(0, index - 1);

    painter_.piece(disabled_ ? "field_off" : open ? "field_on" : "field", r);
    painter_.textCut(r.x + 5, r.y + TEXT, r.w - H - 7, index >= 0 && index < n ? items[size_t(index)] : "", ink());
    const UiRect arrow{r.right() - H, r.y, H, r.h};
    painter_.piece(disabled_ ? "button_off" : open ? "button_on" : t.hover ? "button_hot" : "button", arrow);
    painter_.iconIn("down", faceOf(arrow, open, disabled_), disabled_ ? 0x60FFFFFFu : 0xFFFFFFFFu);
    focusRing(id, r);
    if (open) popups_[size_t(layer_)].anchor = r;
    if (beginPopupId(id, r.w)) {
        for (int i = 0; i < n; ++i) {
            areas_.back().widest = std::max(areas_.back().widest, widest + 24);
            Area& a = areas_.back();
            const UiRect line{a.left, a.y, a.width, ROW};
            a.y = a.bottom = line.bottom();
            bool active = false;
            const std::string& s = items[size_t(i)];
            const bool taken = popupLine(idOf(s + "##" + std::to_string(i)), line, active);
            if (i == index) painter_.icon("tick", line.x - 1, line.y + (ROW - 18) / 2);
            painter_.text(line.x + 16, line.y + (ROW - UiSkin::LINE) / 2, s, skin_.color(active ? "light" : "text"));
            remember(s, line);
            if (taken) { index = i; closePopups(size_t(layer_ - 1)); }
        }
        endPopup();
    }
    if (index != before) settled_ = true;
    return index != before;
}

// -----------------------------------------------------------------------------
// color: a colored field that opens a mixer
// -----------------------------------------------------------------------------
bool Ui::color(const std::string& name, uint8_t rgb[3]) {
    const UiRect r = next(60, H);
    const UiId id = idOf(name);
    const UiTouch t = control(id, r);
    remember(shown(name), r);
    if (t.clicked) pushPopup(id, r, Side::Below);
    const auto packed = [&] { return uiColor(float(rgb[0]) / 255, float(rgb[1]) / 255, float(rgb[2]) / 255, 1); };
    const uint32_t before = packed();
    bool done = false;  // (the controls in the picker have their own "settled")
    painter_.piece(t.hover ? "field_on" : "field", r);
    painter_.fill(r.inset(2), packed());
    focusRing(id, r);
    if (beginPopupId(id, 132)) {
        mixer("mixer", rgb);
        done = settled_;
        endPopup();
    }
    settled_ = done;
    return packed() != before;
}

// -----------------------------------------------------------------------------
// mixer: chooses any color
//
// How: the big square has the brightness from top to bottom and how colorful it is
// from left to right. The bar next to it has the rainbow. Both are drawn in blocks,
// like everything here, but you can choose any color in between.
// -----------------------------------------------------------------------------
bool Ui::mixer(const std::string& name, uint8_t rgb[3]) {
    const auto packed = [&] { return uiColor(float(rgb[0]) / 255, float(rgb[1]) / 255, float(rgb[2]) / 255, 1); };
    const uint32_t before = packed();
    bool done = false;  // (its controls have their own "settled")
    Memory& m = memory_[idOf(name)];
    if (m.rgb != packed()) {  // changed by somebody else
        const float c[3] = {float(rgb[0]) / 255, float(rgb[1]) / 255, float(rgb[2]) / 255};
        toHsv(c, m.hue, m.saturation, m.value);
    }
    const auto take = [&] {
        float c[3];
        fromHsv(m.hue, m.saturation, m.value, c);
        for (int i = 0; i < 3; ++i) rgb[i] = uint8_t(c[i] * 255 + 0.5f);
    };
    row({0});
    space(3);
    const UiRect all = next(132, 72);
    const UiRect square{all.x + 3, all.y, all.w - 24, all.h}, rainbow{all.right() - 17, all.y, 14, all.h};
    const int step = 6;
    for (int y = 0; y < square.h; y += step)
        for (int x = 0; x < square.w; x += step) {
            float c[3];
            fromHsv(m.hue, float(x) / float(square.w - step), 1 - float(y) / float(square.h - step), c);
            painter_.fill(UiRect{square.x + x, square.y + y, step, step}.cut(square), uiColor(c[0], c[1], c[2], 1));
        }
    for (int y = 0; y < rainbow.h; y += step) {
        float c[3];
        fromHsv(float(y) / float(rainbow.h), 1, 1, c);
        painter_.fill({rainbow.x, rainbow.y + y, rainbow.w, step}, uiColor(c[0], c[1], c[2], 1));
    }
    const UiTouch s = control(idOf("square"), square, UiPointer::Arrow, false);
    if (s.held || s.released) {
        m.saturation = clampf(float(mouseX_ - square.x) / float(square.w - 1), 0, 1);
        m.value = 1 - clampf(float(mouseY_ - square.y) / float(square.h - 1), 0, 1);
        take();
    }
    const UiTouch h = control(idOf("rainbow"), rainbow, UiPointer::UpDown, false);
    if (h.held || h.released) {
        m.hue = clampf(float(mouseY_ - rainbow.y) / float(rainbow.h), 0, 0.999f);
        take();
    }
    done = s.released || h.released;
    remember("color square", square);
    remember("color rainbow", rainbow);
    const int px = square.x + int(m.saturation * float(square.w - 1)), py = square.y + int((1 - m.value) * float(square.h - 1));
    painter_.piece("radio", {px - 6, py - 6, 12, 12});
    painter_.fill({px - 3, py - 3, 6, 6}, packed());
    painter_.fill({rainbow.x - 2, rainbow.y + int(m.hue * float(rainbow.h)) - 1, rainbow.w + 4, 3}, skin_.color("text"));
    painter_.fill({rainbow.x - 1, rainbow.y + int(m.hue * float(rainbow.h)), rainbow.w + 2, 1}, skin_.color("light"));
    row(3);
    const char* const tags[3][2] = {{"R", "x"}, {"G", "y"}, {"B", "z"}};
    for (int i = 0; i < 3; ++i) {
        int v = rgb[i];
        if (number(tags[i][0], v, UiNumber(1, 0, 255).tagged(tags[i][0], tags[i][1]))) {
            rgb[i] = uint8_t(v);
            const float c[3] = {float(rgb[0]) / 255, float(rgb[1]) / 255, float(rgb[2]) / 255};
            toHsv(c, m.hue, m.saturation, m.value);
        }
        done |= settled_;
    }
    m.rgb = packed();
    settled_ = done;
    return packed() != before;
}

// -----------------------------------------------------------------------------
// progress: how far something has got, from 0 to 1
// -----------------------------------------------------------------------------
void Ui::progress(float part, const std::string& text) {
    const UiRect r = next(80, ROW);
    painter_.piece("field", r);
    const int w = int(float(r.w - 4) * clampf(part, 0, 1));
    for (int x = 0; x + 5 <= w; x += 6) painter_.fill({r.x + 3 + x, r.y + 3, 5, r.h - 6}, ink("accent"));
    middle({r.x, r.y, r.w, r.h}, text, ink());
}

// -----------------------------------------------------------------------------
// card: a choice with a picture, a name and some dots
//
// Made for the kinds of crates. The dots say how much one can take: a glance is
// enough to compare them.
// -----------------------------------------------------------------------------
bool Ui::card(const std::string& name, int texture, const std::string& note, int dots, bool selected) {
    const UiRect r = next(58, 61);
    const UiId id = idOf(name);
    const UiTouch t = control(id, r);
    remember(shown(name), r);
    const bool down = t.held && t.hover;
    painter_.piece(selected ? "button_on" : down ? "button_down" : t.hover ? "button_hot" : "button", r);
    const int dy = selected || down ? 2 : 0;
    const UiRect p{r.x + (r.w - 32) / 2, r.y + 3 + dy, 32, 32};
    painter_.fill(p, skin_.color("text"));
    if (texture >= 0) painter_.picture(p.inset(1), texture);
    const uint32_t color = ink(selected ? "light" : "text");
    middle({r.x + 2, r.y + 35 + dy, r.w - 4, 12}, shown(name), color, r.w >= 54);  // (bold only if there is room for it on all of them)
    if (dots > 0) {
        const int x = r.x + (r.w - dots * 7 + 2) / 2;
        for (int i = 0; i < dots; ++i) {
            painter_.fill({x + i * 7, r.y + 49 + dy, 5, 5}, skin_.color("text"));
            painter_.fill({x + i * 7 + 1, r.y + 50 + dy, 3, 3}, skin_.color(selected ? "light" : "accent"));
        }
    } else {
        middle({r.x + 2, r.y + 45 + dy, r.w - 4, 12}, note, ink(selected ? "light" : "soft"));
    }
    focusRing(id, r);
    return t.clicked;
}

// -----------------------------------------------------------------------------
// tile: a texture to choose. The chosen one has an orange frame
// -----------------------------------------------------------------------------
bool Ui::tile(const std::string& name, int texture, int size, bool selected) {
    const UiRect r = next(size, size);
    const UiId id = idOf(name);
    const UiTouch t = control(id, r);
    remember(shown(name), r);
    painter_.fill(r, skin_.color(selected ? "accent" : t.hover ? "light" : "text"));
    painter_.fill(r.inset(selected ? 2 : 1), skin_.color("text"));
    painter_.picture(r.inset(selected ? 3 : 1), texture);
    focusRing(id, r);
    return t.clicked;
}

// -----------------------------------------------------------------------------
// splitter: the gap between two panels, which can be dragged
//
// `size` is how wide (or high) the panel before it is, or the one after it with
// `fromEnd`.
// -----------------------------------------------------------------------------
bool Ui::splitter(const std::string& name, const UiRect& r, bool upright, int& size, int lo, int hi, bool fromEnd) {
    const UiTouch t = control(idOf(name), r, upright ? UiPointer::LeftRight : UiPointer::UpDown, false);
    remember(name, r);
    const int before = size;
    if (t.pressed) dragStart_ = float(size);
    if (t.held) size = int(dragStart_) + (upright ? mouseX_ - pressX_ : mouseY_ - pressY_) * (fromEnd ? -1 : 1);
    size = std::max(lo, std::min(size, std::max(lo, hi)));
    const uint32_t color = skin_.color(t.hover || t.held ? "mark" : "soft");
    for (int i = -1; i <= 1; ++i)
        painter_.fill({r.x + r.w / 2 - 1 + (upright ? 0 : i * 5), r.y + r.h / 2 - 1 + (upright ? i * 5 : 0), 2, 2}, color);
    return size != before;
}
