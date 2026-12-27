// =============================================================================
//  lists.cpp — lists, trees, tables, tabs and menus
// =============================================================================
#include "ui.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>

// -----------------------------------------------------------------------------
// list: many lines, one below the other, with a scrollbar if they don't all fit
//
// Why `line` is a function: a map can have thousands of objects, but only 20 lines
// fit on the screen. So only those are asked for.
//
// How:
// - A click chooses a line; the arrow keys, Page up/down, Home and End go through
//   them. If `current` has changed elsewhere (you clicked an object in the 3D view),
//   it scrolls there.
// - The program decides what "selected" means, so several lines can be. It can ask
//   ctrl() and shift() when a line was clicked.
// -----------------------------------------------------------------------------
UiPicked Ui::list(const std::string& name, int height, int count, int current, const std::function<UiRow(int)>& line) {
    UiPicked picked;
    const UiRect r = next(100, height);
    const UiId id = idOf(name);
    painter_.piece("list", r);
    const UiRect view = r.inset(2);
    const int content = count * ROW;
    const bool bar = content > view.h;
    const UiRect lines{view.x, view.y, view.w - (bar ? BAR + 1 : 0), view.h};
    const UiTouch t = control(id, lines);
    remember(shown(name), lines);
    Memory& m = memory_[id];

    // Go to a line if somebody else chose it.
    const auto show = [&](int i) {
        if (i * ROW < m.scroll) m.scroll = i * ROW;
        if ((i + 1) * ROW > m.scroll + view.h) m.scroll = (i + 1) * ROW - view.h;
    };
    if (current != m.seenCurrent) {
        m.seenCurrent = m.cursor = current;
        if (current >= 0) show(current);
    }
    if (t.focused && count) {
        const int page = std::max(1, view.h / ROW - 1);
        int to = m.cursor;
        bool moved = false;
        const auto go = [&](int key, int where) {
            if (takeKey(key)) { to = where; moved = true; }
        };
        go(GLFW_KEY_DOWN, to + 1);
        go(GLFW_KEY_UP, to - 1);
        go(GLFW_KEY_PAGE_DOWN, to + page);
        go(GLFW_KEY_PAGE_UP, to - page);
        go(GLFW_KEY_HOME, 0);
        go(GLFW_KEY_END, count - 1);
        to = std::max(0, std::min(to, count - 1));
        if (moved && to != m.cursor) {
            picked.clicked = m.cursor = m.seenCurrent = to;
            show(to);
        }
        if (m.cursor >= 0 && m.cursor < count) {
            const int f = line(m.cursor).fold;
            if ((f == 1 && takeKey(GLFW_KEY_RIGHT)) || (f == 2 && takeKey(GLFW_KEY_LEFT))) picked.folded = m.cursor;
        }
        if (t.clicked && !t.released) picked.doubleClicked = m.cursor;  // Enter
    }
    wheel(lines, content, m.scroll);
    m.scroll = std::max(0, std::min(m.scroll, content - view.h));

    painter_.pushClip(lines);
    const int last = std::min(count - 1, (m.scroll + view.h) / ROW);
    for (int i = m.scroll / ROW; i <= last; ++i) {
        const UiRow row = line(i);
        const UiRect l{lines.x, lines.y + i * ROW - m.scroll, lines.w, ROW};
        const bool here = t.hover && l.contains(mouseX_, mouseY_);
        int x = l.x + 3 + row.indent * 10;
        const UiRect arrow{x, l.y, 12, ROW};
        if (here && (t.pressed || t.rightClicked)) {
            if (row.fold && t.pressed && arrow.contains(mouseX_, mouseY_)) picked.folded = i;
            else {
                if (t.rightClicked) picked.rightClicked = i;
                else picked.clicked = i;
                if (t.doubleClicked) picked.doubleClicked = i;
                m.cursor = m.seenCurrent = i;
            }
        }
        if (row.selected) painter_.piece("row_on", l);
        else if (here) painter_.piece("row_hot", l);
        const uint32_t color = ink(row.selected ? "light" : row.color.c_str());
        if (row.fold) painter_.icon(row.fold == 2 ? "down" : "right", x - 3, l.y + (ROW - 16) / 2, 0xFFFFFFFFu);
        if (row.fold || row.indent) x += 11;
        if (!row.icon.empty()) { painter_.icon(row.icon, x, l.y + (ROW - 16) / 2); x += 18; }
        int end = l.right() - 4;
        if (!row.note.empty()) {
            // (the name is more important: it may keep half of the line before the note gets its part)
            const int name = std::min(skin_.textWidth(row.text), (end - x) / 2);
            const int w = std::max(0, std::min(skin_.textWidth(row.note), end - x - name - 6));
            painter_.textCut(end - w, l.y + (ROW - UiSkin::LINE) / 2, w, row.note, ink(row.selected ? "light" : "soft"));
            end -= w + 6;
        }
        painter_.textCut(x, l.y + (ROW - UiSkin::LINE) / 2, end - x, row.text, color);
        if (!row.text.empty()) remember(row.text, {x, l.y, std::max(1, end - x), ROW});
    }
    painter_.popClip();
    if (bar) scrollbar(idOf(name + "/bar"), {view.right() - BAR, view.y, BAR, view.h}, content, m.scroll);
    focusRing(id, r);
    lastId_ = id;
    return picked;
}

// -----------------------------------------------------------------------------
// table: a list with columns and a heading
//
// How: a click on a heading sorts by that column, and another click turns the order
// around. The table only says so in `sortBy` and `backwards`; sorting is up to the
// program. The lines between the headings can be dragged. The last column takes what
// is left.
// -----------------------------------------------------------------------------
UiPicked Ui::table(const std::string& name, int height, const std::vector<UiColumn>& columns, int count, int current,
                   int& sortBy, bool& backwards, const std::function<std::string(int, int)>& cell) {
    const UiRect r = next(200, height);
    const UiId id = idOf(name);
    std::vector<int>& widths = memory_[id].widths;
    if (widths.size() != columns.size()) {
        widths.clear();
        for (const UiColumn& c : columns) widths.push_back(c.width);
    }
    const auto widthOf = [&](size_t i, int x) { return i + 1 == widths.size() ? std::max(10, r.right() - x) : widths[i]; };
    int x = r.x;
    for (size_t i = 0; i < columns.size(); ++i) {
        const UiRect head{x, r.y, widthOf(i, x) + (i + 1 < columns.size() ? 1 : 0), ROW + 1};
        const UiTouch t = control(idOf(name + "/head" + std::to_string(i)), {head.x, head.y, head.w - 4, head.h}, UiPointer::Arrow, false);
        remember(columns[i].name, head);
        const bool sorted = sortBy == int(i);
        if (t.clicked) {
            backwards = sorted && !backwards;
            sortBy = int(i);
        }
        painter_.piece(t.held ? "button_down" : t.hover ? "button_hot" : "button", head);
        painter_.textCut(head.x + 5, head.y + (ROW - UiSkin::LINE) / 2, head.w - 22, columns[i].name, ink(sorted ? "heading" : "text"), true);
        if (sorted) {  // a small triangle that says which way
            const int tx = head.right() - 13;
            for (int k = 0; k < 4; ++k)
                painter_.fill({tx + k, head.y + ROW / 2 + (backwards ? k - 2 : 1 - k), 7 - 2 * k, 1}, ink("heading"));
        }
        x += widthOf(i, x);
        if (i + 1 < columns.size()) {
            const UiRect edge{x - 2, r.y, 5, ROW + 1};
            const UiTouch e = control(idOf(name + "/edge" + std::to_string(i)), edge, UiPointer::LeftRight, false);
            remember(columns[i].name + " edge", edge);
            if (e.pressed) dragStart_ = float(widths[i]);
            if (e.held) widths[i] = std::max(20, int(dragStart_) + mouseX_ - pressX_);
        }
    }
    // The lines are an ordinary list. The first column is its text, and the others
    // are written on top.
    const UiRect body{r.x, r.y + ROW, r.w, r.h - ROW};
    place(body);
    const UiPicked picked = list(name + "/lines", body.h, count, current, [&](int i) {
        UiRow row;
        row.selected = i == current;
        return row;
    });
    const int scroll = memory_[idOf(name + "/lines")].scroll;
    const UiRect view = body.inset(2);
    const bool bar = count * ROW > view.h;
    painter_.pushClip({view.x, view.y, view.w - (bar ? BAR + 1 : 0), view.h});
    for (int i = scroll / ROW; i < count && i * ROW - scroll < view.h; ++i) {
        const int y = view.y + i * ROW - scroll;
        x = r.x;
        for (size_t c = 0; c < columns.size(); ++c) {
            const int w = widthOf(c, x);
            const std::string s = cell(i, int(c));
            painter_.textCut(x + 5, y + (ROW - UiSkin::LINE) / 2, w - 8, s, ink(i == current ? "light" : "text"));
            if (c == 0) remember(s, {x + 3, y, w - 6, ROW});
            x += w;
        }
    }
    painter_.popClip();
    x = r.x;
    for (size_t c = 0; c + 1 < columns.size(); ++c) {
        x += widthOf(c, x);
        for (int y = view.y + 1; y < view.bottom(); y += 3) painter_.fill({x, y, 1, 1}, ink("line"));
    }
    return picked;
}

// -----------------------------------------------------------------------------
// tabs: several pages in the same place
//
// How: the chosen tab is one pixel longer, and so it covers the edge of the panel
// below. That makes the two look like one piece. If they don't all fit, the
// widest ones get narrower first, so that short names stay readable. With `closed`, they have a small cross, and its tab is written there. The
// middle mouse button closes a tab as well.
//
// What's after "##" in a name isn't shown. If it's there, only that says which tab it is.
// So the text can change, and two tabs can look the same.
// -----------------------------------------------------------------------------
bool Ui::tabs(const std::string& name, const std::vector<std::string>& items, int& index, int* closed) {
    const UiRect r = next(100, TAB);
    const int n = int(items.size()), cross = closed ? 12 : 0, before = index;
    if (closed) *closed = -1;
    const UiId id = idOf(name);
    int natural = 0;
    for (const std::string& s : items) natural += skin_.textWidth(shown(s), true) + 16 + cross;
    int x = r.x + 4;
    int most = 10000;
    if (natural + n > r.w - 8) {
        const auto total = [&](int cap) {
            int sum = 0;
            for (const std::string& s : items) sum += std::min(cap, skin_.textWidth(shown(s), true) + 16 + cross) + 1;
            return sum;
        };
        most = r.w - 8;
        while (most > 12 && total(most) > r.w - 8) --most;
    }
    for (int i = 0; i < n; ++i) {
        const std::string &full = items[size_t(i)], s = shown(full), key = full.substr(std::min(full.size(), full.find("##")));
        const UiRect tab{x, r.y, std::min(most, skin_.textWidth(s, true) + 16 + cross), r.h};
        const UiTouch t = control(idOf(name + "/" + (key.empty() ? s : key)), tab, UiPointer::Arrow, false);
        remember(s, tab);
        if (!key.empty()) remember(full, tab);
        const UiRect x0{tab.right() - 15, tab.y + (TAB - 12) / 2, 11, 11};  // (odd, like the cross)
        const bool onCross = closed && t.hover && x0.contains(mouseX_, mouseY_);
        if (t.pressed && !onCross) index = i;
        if ((t.clicked && onCross) || (closed && t.hover && !disabled_ && pressed_[2])) *closed = i;
        const bool on = i == index;
        painter_.piece(on ? "tab_on" : t.hover ? "tab_hot" : "tab", {tab.x, tab.y + (on ? 0 : 2), tab.w, tab.h + (on ? 1 : -2)});
        painter_.textCut(tab.x + 8, tab.y + (TAB - UiSkin::LINE) / 2 + (on ? 0 : 2), tab.w - 12 - cross, s, skin_.color(on ? "light" : "text"), on);
        if (closed) {
            remember("close " + s, x0);
            painter_.iconIn(onCross ? "close_hot" : "close", {x0.x, x0.y + (on ? 0 : 1), x0.w, x0.h});
        }
        x += tab.w + 1;
    }
    // The keys: the row of tabs is one stop for Tab, and the arrows choose.
    const UiRect all{r.x + 4, r.y, std::max(1, x - r.x - 5), r.h};
    if (layer_ == int(popups_.size()) && !disabled_) order_.push_back(id);
    if (focus_ == id) focusSeen_ = true;
    if (hasKeys(id) && takeKey(GLFW_KEY_LEFT)) index = std::max(0, index - 1);
    if (hasKeys(id) && takeKey(GLFW_KEY_RIGHT)) index = std::min(n - 1, index + 1);
    focusRing(id, all);
    return index != before;
}

// -----------------------------------------------------------------------------
// popupLine: a line in a menu or dropdown. Returns whether it was taken
//
// How: the line below the mouse and the one reached with the arrow keys are the
// same thing: the popup's cursor. The mouse only moves it if the mouse itself has
// moved to the line, or the keys would have no chance as long as it rests there.
// -----------------------------------------------------------------------------
bool Ui::popupLine(UiId id, const UiRect& r, bool& active) {
    if (size_t(layer_ - 1) >= popups_.size()) return false;
    const int mine = popups_[size_t(layer_ - 1)].items++;
    const UiTouch t = control(id, r, UiPointer::Arrow, false);
    if (size_t(layer_ - 1) >= popups_.size()) return false;
    Popup& p = popups_[size_t(layer_ - 1)];
    if (t.hover && hoverId_ != id) p.cursor = mine;
    active = p.cursor == mine && !disabled_;
    if (active && (p.byKeys || p.reveal > 0)) {  // keep it in view
        const UiRect& view = areas_.back().view;
        int& scroll = memory_[areas_.back().id].scroll;
        if (r.y < view.y) scroll -= view.y - r.y;
        if (r.bottom() > view.bottom()) scroll += r.bottom() - view.bottom();
    }
    if (active) painter_.piece("row_on", r);
    return t.clicked || (active && p.enter);
}

// -----------------------------------------------------------------------------
// beginMenuBar, endMenuBar: the row of menus at the top
//
// The left and right keys go to the menu next door, if no submenu wanted them.
// -----------------------------------------------------------------------------
void Ui::beginMenuBar(const UiRect& r, bool box) {
    if (box) painter_.piece("menubar", r);
    bar_ = r;
    barX_ = r.x + 4;
}

void Ui::endMenuBar() {
    if (popups_.empty() || !popups_[0].bar) return;
    const int step = takeKey(GLFW_KEY_RIGHT) ? 1 : takeKey(GLFW_KEY_LEFT) ? -1 : 0;
    const int n = int(barTitles_.size());
    for (int i = 0; step && i < n; ++i)
        if (barTitles_[size_t(i)].first == popups_[0].id) {
            const auto& to = barTitles_[size_t((i + step + n) % n)];
            pushPopup(to.first, to.second, Side::Below, true);
            popups_.back().cursor = 0;
            return;
        }
}

// -----------------------------------------------------------------------------
// beginMenu: a menu. If it's open, returns true, and its items follow
//
// How: directly in the bar, it's a title. As soon as one menu is open, moving to the
// next title is enough to open that one. Inside of another menu, it's a line with an
// arrow, whose menu opens to the right after a moment. (The moment lets you cut the
// corner on your way there.)
// -----------------------------------------------------------------------------
bool Ui::beginMenu(const std::string& name) {
    const UiId id = idOf(name);
    if (layer_ == 0) {
        const UiRect r{barX_, bar_.y, skin_.textWidth(shown(name)) + 12, bar_.h - 1};
        barX_ += r.w;
        barTitles_.push_back({id, r});
        remember(shown(name), r);
        const bool barOpen = !popups_.empty() && popups_[0].bar;
        const bool open = barOpen && popups_[0].id == id;
        const UiTouch t = control(id, r, UiPointer::Arrow, false);
        const bool over = r.contains(mouseX_, mouseY_);
        if ((t.pressed && !open) || (barOpen && !open && over && barHover_ != id && mouseLayer_ <= 0)) pushPopup(id, r, Side::Below, true);
        if (over) barHover_ = id;  // (a mouse that only rests there leaves the keys alone)
        else if (barHover_ == id) barHover_ = 0;
        if (open) painter_.piece("row_on", r);
        else if (t.hover) painter_.piece("row_hot", r);
        painter_.text(r.x + 6, r.y + (r.h - 11) / 2, shown(name), skin_.color(open ? "light" : "text"));
        return beginPopupId(id, 90);
    }
    const int wide = skin_.textWidth(shown(name)) + 46;
    Area& a = areas_.back();
    a.widest = std::max(a.widest, wide);
    const UiRect r{a.left, a.y, a.width, ROW};
    a.y = a.bottom = r.bottom();
    bool active = false;
    const bool taken = popupLine(id, r, active);
    remember(shown(name), r);
    const bool open = size_t(layer_) < popups_.size() && popups_[size_t(layer_)].id == id;
    painter_.text(r.x + 18, r.y + (ROW - UiSkin::LINE) / 2, shown(name), ink(active ? "light" : "text"));
    painter_.icon("right", r.right() - 15, r.y + (ROW - 16) / 2);
    const bool keys = active && layer_ == int(popups_.size()) && takeKey(GLFW_KEY_RIGHT);
    if (!open && active && (taken || keys || (hoverId_ == id && hoverTime_ > 0.12f))) {
        pushPopup(id, r, Side::Right);
        if (!taken || keys) popups_.back().cursor = keys ? 0 : -1;
    }
    return beginPopupId(id, 90);
}

// -----------------------------------------------------------------------------
// menuItem: a line in a menu. It closes the menu and returns true if it's chosen
//
// `keys` is only written there, as a help. Ask shortcut() for the key itself.
// -----------------------------------------------------------------------------
bool Ui::menuItem(const std::string& name, const std::string& keys, bool ticked, const std::string& icon) {
    const UiId id = idOf(name);
    Area& a = areas_.back();
    a.widest = std::max(a.widest, skin_.textWidth(shown(name)) + 28 + (keys.empty() ? 0 : skin_.textWidth(keys) + 18));
    const UiRect r{a.left, a.y, a.width, ROW};
    a.y = a.bottom = r.bottom();
    bool active = false;
    const bool taken = popupLine(id, r, active) && !disabled_;
    remember(shown(name), r);
    if (ticked) painter_.icon("tick", r.x, r.y + (ROW - 18) / 2);
    else if (!icon.empty()) painter_.icon(icon, r.x, r.y + (ROW - 16) / 2, disabled_ ? 0x60FFFFFFu : 0xFFFFFFFFu);
    painter_.text(r.x + 18, r.y + (ROW - UiSkin::LINE) / 2, shown(name), ink(active ? "light" : "text"));
    if (!keys.empty()) painter_.text(r.right() - 6 - skin_.textWidth(keys), r.y + (ROW - UiSkin::LINE) / 2, keys, ink(active ? "light" : "soft"));
    // Resting on another line closes the submenu that was open.
    if (hoverId_ == id && hoverTime_ > 0.2f && size_t(layer_) < popups_.size()) closePopups(size_t(layer_));
    if (taken) closeMenus();
    return taken;
}

// -----------------------------------------------------------------------------
// menuLine: a thin line between two groups of items
// -----------------------------------------------------------------------------
void Ui::menuLine() {
    Area& a = areas_.back();
    for (int x = a.left + 4; x < a.left + a.width - 4; x += 3) painter_.fill({x, a.y + 2, 1, 1}, skin_.color("line"));
    a.y += 5;
    a.bottom = a.y;
}
