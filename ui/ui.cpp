// =============================================================================
//  ui.cpp — the inside of the user interface: mouse, keys, layout and popups
// =============================================================================
#include "ui.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

// -----------------------------------------------------------------------------
// init, shutdown: loads the pictures, and gives the mouse pointers back
// -----------------------------------------------------------------------------
bool Ui::init(UiCanvas& canvas, GLFWwindow* window, std::string& error) {
    canvas_ = &canvas;
    window_ = window;
    return skin_.load(canvas, error);
}

void Ui::shutdown() {
    for (GLFWcursor*& c : pointers_) {
        if (c) glfwDestroyCursor(c);
        c = nullptr;
    }
}

// -----------------------------------------------------------------------------
// reloadSkin: shows the picture files as they are now
//
// Setting pointerScale_ to 0 has the mouse pointers made again too.
// -----------------------------------------------------------------------------
bool Ui::reloadSkin(std::string& error) {
    if (!skin_.load(*canvas_, error)) return false;
    pointerScale_ = 0;
    return true;
}

// -----------------------------------------------------------------------------
// makePointers: turns the icons cur_... into real mouse pointers
//
// Why: a pointer that we drew ourselves would always lag one frame behind the
// hand. The system's own pointer doesn't, and it can have any picture.
//
// How: make every pixel as big as the interface's. The "hot spot" is the pixel that
// points: the top left one of the arrow, and the middle of the others.
// -----------------------------------------------------------------------------
void Ui::makePointers() {
    glfwSetCursor(window_, nullptr);
    shutdown();
    const char* const names[] = {"cur_arrow", "cur_text", "cur_ew", "cur_ns"};
    for (int i = 0; i < int(UiPointer::Count); ++i) {
        const UiSkin::Piece& icon = skin_.icon(names[i]);
        const std::vector<uint32_t> from = skin_.pixels(icon.at);
        if (from.size() != 256) continue;
        const int s = scale_, n = 16 * s;
        std::vector<uint32_t> to(size_t(n) * size_t(n));
        int hotX = 8, hotY = 8;
        if (i == 0) {
            for (int p = 255; p >= 0; --p)
                if (from[size_t(p)] >> 24) { hotX = p % 16; hotY = p / 16; }
        }
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) to[size_t(y * n + x)] = from[size_t(y / s * 16 + x / s)];
        GLFWimage image{n, n, reinterpret_cast<unsigned char*>(to.data())};
        pointers_[i] = glfwCreateCursor(&image, hotX * s, hotY * s);
    }
    pointerScale_ = scale_;
    pointerShown_ = UiPointer::Count;
}

// -----------------------------------------------------------------------------
// listen: gets the mouse and the keyboard straight from the window
//
// Why it's a choice: a program with controls of its own, like a game, wants to look at a
// key first. It calls the on... functions itself.
//
// How: GLFW calls these small functions, and they find us in the "user pointer" of the
// window. So the program can't use that for something else.
// -----------------------------------------------------------------------------
void Ui::listen() {
    static const auto to = [](GLFWwindow* w) { return static_cast<Ui*>(glfwGetWindowUserPointer(w)); };
    listens_ = true;
    glfwSetWindowUserPointer(window_, this);
    glfwSetKeyCallback(window_, [](GLFWwindow* w, int key, int, int action, int mods) { to(w)->onKey(key, action, mods); });
    glfwSetCharCallback(window_, [](GLFWwindow* w, unsigned letter) { to(w)->onLetter(letter); });
    glfwSetMouseButtonCallback(window_, [](GLFWwindow* w, int b, int action, int) { to(w)->onMouseButton(b, action == GLFW_PRESS); });
    glfwSetScrollCallback(window_, [](GLFWwindow* w, double, double y) { to(w)->onScroll(y); });
    glfwSetWindowFocusCallback(window_, [](GLFWwindow* w, int on) { if (!on) to(w)->onFocusLost(); });
}

// -----------------------------------------------------------------------------
// lookAtMouse: where is the mouse now?
//
// The window and the picture can have different sizes (Retina displays).
// -----------------------------------------------------------------------------
void Ui::lookAtMouse() {
    double x = 0, y = 0;
    int w = 1, h = 1;
    glfwGetCursorPos(window_, &x, &y);
    glfwGetWindowSize(window_, &w, &h);
    onMouseMove(x * canvas_->widthOf(window_) / std::max(1, w), y * canvas_->heightOf(window_) / std::max(1, h));
}

// -----------------------------------------------------------------------------
// The on... functions: note down what the person does, until the next frame
//
// Why: the system reports a key at any moment, but the controls only look once per
// frame. A very quick click may go down and up between two frames, so both are
// noted separately.
//
// Ctrl, Shift and Alt are followed by their own keys, because not every system says
// correctly whether they're still down.
// -----------------------------------------------------------------------------
void Ui::onKey(int key, int action, int mods) {
    const int bit = key == GLFW_KEY_LEFT_SHIFT || key == GLFW_KEY_RIGHT_SHIFT       ? GLFW_MOD_SHIFT
                    : key == GLFW_KEY_LEFT_CONTROL || key == GLFW_KEY_RIGHT_CONTROL ? GLFW_MOD_CONTROL
                    : key == GLFW_KEY_LEFT_ALT || key == GLFW_KEY_RIGHT_ALT         ? GLFW_MOD_ALT
                    : key == GLFW_KEY_LEFT_SUPER || key == GLFW_KEY_RIGHT_SUPER     ? GLFW_MOD_SUPER
                                                                                    : 0;
    if (bit) {
        mods_ = action == GLFW_RELEASE ? mods_ & ~bit : mods_ | bit;
        return;
    }
    if (action == GLFW_RELEASE) return;
    if (key == GLFW_KEY_KP_ENTER) key = GLFW_KEY_ENTER;
    mods &= GLFW_MOD_SHIFT | GLFW_MOD_CONTROL | GLFW_MOD_ALT | GLFW_MOD_SUPER;
    keysNext_.push_back({key, mods & GLFW_MOD_SUPER ? (mods & ~GLFW_MOD_SUPER) | GLFW_MOD_CONTROL : mods});
}

void Ui::onLetter(uint32_t c) {
    if (c < 32 || c == 127) return;
    if (c < 0x80) lettersNext_ += char(c);
    else if (c < 0x800) { lettersNext_ += char(0xC0 | (c >> 6)); lettersNext_ += char(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) {
        lettersNext_ += char(0xE0 | (c >> 12));
        lettersNext_ += char(0x80 | ((c >> 6) & 0x3F));
        lettersNext_ += char(0x80 | (c & 0x3F));
    }
}

void Ui::onMouseButton(int button, bool down) {
    if (button < 0 || button > 2) return;
    down_[button] = down;
    (down ? pressedNext_ : releasedNext_)[button] = true;
}

void Ui::onMouseMove(double x, double y) { realX_ = x; realY_ = y; }
void Ui::onScroll(double lines) { wheelNext_ += float(lines); }

// -----------------------------------------------------------------------------
// ctrl, shift: is this key held down? (On a Mac, Cmd counts as Ctrl.)
// -----------------------------------------------------------------------------
bool Ui::ctrl() const { return (mods_ & (GLFW_MOD_CONTROL | GLFW_MOD_SUPER)) != 0; }
bool Ui::shift() const { return (mods_ & GLFW_MOD_SHIFT) != 0; }

// -----------------------------------------------------------------------------
// onFocusLost: somebody switched to another program
//
// Why: we aren't told about anything that is let go over there. So let go of
// everything now, or a button would stay down forever.
// -----------------------------------------------------------------------------
void Ui::onFocusLost() {
    mods_ = 0;
    for (int i = 0; i < 3; ++i)
        if (down_[i]) onMouseButton(i, false);
}

// -----------------------------------------------------------------------------
// scaleOfScreen: how many real pixels a big pixel gets on this screen
//
// Why the screen, and not the window: making the window bigger should give you more
// room, and not bigger buttons. And a button should look about as big to your eyes
// on every screen, no matter how many pixels that one has.
//
// How:
// 1. Which screen is the window on? The one that has the biggest part of it.
// 2. Such a screen should be about 1280 x 720 big pixels. So 2560 x 1440 gives 2,
//    and 3840 x 2160 gives 3. Only whole numbers, or some pixels would come out
//    wider than others. The longer side is compared with the 1280, so that a screen
//    standing upright works too.
// 3. A minimized window is on no screen at all. Then nothing changes.
// -----------------------------------------------------------------------------
int Ui::scaleOfScreen() const {
    int w = testScreenW_, h = testScreenH_;
    if (!w) {
        int wx = 0, wy = 0, ww = 1, wh = 1, count = 0;
        glfwGetWindowPos(window_, &wx, &wy);
        glfwGetWindowSize(window_, &ww, &wh);
        GLFWmonitor** monitors = glfwGetMonitors(&count);
        int most = 0;
        for (int i = 0; i < count; ++i) {
            const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
            if (!mode) continue;
            int x = 0, y = 0;
            glfwGetMonitorPos(monitors[i], &x, &y);
            const int across = std::min(wx + ww, x + mode->width) - std::max(wx, x);
            const int down = std::min(wy + wh, y + mode->height) - std::max(wy, y);
            if (across <= 0 || down <= 0 || across * down <= most) continue;
            most = across * down;
            // (On a Retina display, the picture has more pixels than the window says.)
            const float real = std::max(1.0f, float(canvas_->widthOf(window_)) / float(std::max(1, ww)));
            w = int(float(mode->width) * real);
            h = int(float(mode->height) * real);
        }
    }
    if (!w || !h) return screenScale_;
    const float fits = std::min(float(std::max(w, h)) / 1280.0f, float(std::min(w, h)) / 720.0f);
    return std::max(1, int(std::lround(fits)));
}

// -----------------------------------------------------------------------------
// beginFrame: gets everything ready for the controls of a new frame
//
// How:
// 1. How big is a big pixel? That depends on the screen. Look four times a second
//    whether the window is on another one now.
// 2. Take over what has been noted down since the last frame.
// 3. Which layer is the mouse on? If something is open, only that can be used. A
//    click next to it closes it, and does nothing else.
// 4. Escape closes the topmost popup, unless a text is being typed: then it belongs
//    to the text.
// -----------------------------------------------------------------------------
void Ui::beginFrame(float dt) {
    dt_ = dt;
    time_ += dt;
    if (listens_) lookAtMouse();
    const int realW = int(canvas_->widthOf(window_)), realH = int(canvas_->heightOf(window_));
    if (time_ >= screenCheck_ && !down_[0]) {  // (not in the middle of a drag)
        screenScale_ = scaleOfScreen();
        screenCheck_ = time_ + 0.25;
    }
    scale_ = wantScale_ > 0 ? wantScale_ : screenScale_;
    width_ = (realW + scale_ - 1) / scale_;
    height_ = (realH + scale_ - 1) / scale_;
    if (pointerScale_ != scale_) makePointers();
    painter_.begin(skin_, scale_);

    mouseX_ = int(std::floor(realX_ / scale_));
    mouseY_ = int(std::floor(realY_ / scale_));
    for (int i = 0; i < 3; ++i) {
        pressed_[i] = pressedNext_[i];
        released_[i] = releasedNext_[i];
        pressedNext_[i] = releasedNext_[i] = false;
    }
    wheel_ = wheelNext_;
    wheelNext_ = 0;
    keys_.swap(keysNext_);
    keysNext_.clear();
    letters_.swap(lettersNext_);
    lettersNext_.clear();
    if (pressed_[0]) {
        const bool again = time_ - clickTime_ < 0.4 && std::abs(mouseX_ - pressX_) < 4 && std::abs(mouseY_ - pressY_) < 4;
        clicks_ = again ? clicks_ + 1 : 1;
        clickTime_ = time_;
        pressX_ = mouseX_;
        pressY_ = mouseY_;
        dragged_ = false;
        showFocus_ = false;
    }
    if (std::abs(mouseX_ - pressX_) > 2 || std::abs(mouseY_ - pressY_) > 2) dragged_ = true;

    // A popup that nobody asked for in the last frame is gone.
    for (size_t i = 0; i < popups_.size(); ++i)
        if (!popups_[i].seen) { closePopups(i); break; }
    for (Popup& p : popups_) p.seen = false;
    mouseLayer_ = popups_.empty() ? 0 : -1;
    for (size_t i = 0; i < popups_.size(); ++i)
        if (popups_[i].box.contains(mouseX_, mouseY_)) mouseLayer_ = int(i) + 1;
    if ((pressed_[0] || pressed_[1]) && !popups_.empty()) {
        size_t keep = size_t(std::max(0, mouseLayer_));
        for (size_t i = keep; i < popups_.size(); ++i)
            if (popups_[i].side == Side::Middle) keep = i + 1;
        if (keep < popups_.size()) {
            closePopups(keep);
            pressed_[0] = pressed_[1] = false;
        }
    }
    if (!popups_.empty() && !edit_.id && takeKey(GLFW_KEY_ESCAPE)) closePopups(popups_.size() - 1);

    if (pressed_[0] && active_ == 0) focus_ = 0;  // the control below the mouse takes it back
    hoverNow_ = 0;
    order_.clear();
    activeSeen_ = focusSeen_ = editSeen_ = false;
    pointer_ = UiPointer::Arrow;
    tip_.clear();
    layer_ = 0;
    placed_ = settled_ = entered_ = false;
    disabled_ = 0;
    offs_.clear();
    foundNow_.clear();
    barTitles_.clear();
    areas_.clear();
    beginArea("screen", screen());
}

// -----------------------------------------------------------------------------
// endFrame: what can only be decided once all controls are known
//
// How:
// 1. Tab gives the keys to the next control, Shift+Tab to the one before.
// 2. Forget controls that weren't there in this frame.
// 3. Show the tooltip if the mouse has rested long enough. Right after one, the
//    next comes at once: whoever reads one usually reads its neighbors too.
// 4. Show the right mouse pointer.
// -----------------------------------------------------------------------------
void Ui::endFrame() {
    endArea();
    focusMoved_ = false;
    const bool back = takeKey(GLFW_KEY_TAB, GLFW_MOD_SHIFT);
    if ((back || takeKey(GLFW_KEY_TAB)) && !order_.empty()) {
        const auto it = std::find(order_.begin(), order_.end(), focus_);
        const int n = int(order_.size());
        const int i = it == order_.end() ? (back ? n - 1 : 0) : (int(it - order_.begin()) + (back ? n - 1 : 1)) % n;
        focus_ = order_[size_t(i)];
        showFocus_ = focusMoved_ = focusSeen_ = true;
    }
    if (!focusSeen_ && popups_.empty()) focus_ = 0;
    if (!editSeen_) edit_.id = 0;
    if (!activeSeen_ || !(down_[0] || down_[1])) active_ = 0;

    hoverTime_ = hoverNow_ == hoverId_ ? hoverTime_ + dt_ : 0.0f;
    hoverId_ = hoverNow_;
    if (!tip_.empty() && !down_[0]) {
        tipWarm_ = 0.4f;
        std::vector<std::string> lines(1);
        int wide = 0;
        for (size_t i = 0; i < tip_.size();) {  // break it into lines at the spaces, and at \n
            size_t end = tip_.find_first_of(" \n", i);
            if (end == std::string::npos) end = tip_.size();
            const std::string word = tip_.substr(i, end - i);
            if (!lines.back().empty() && skin_.textWidth(lines.back() + " " + word) > 200) lines.emplace_back();
            lines.back() += (lines.back().empty() ? "" : " ") + word;
            wide = std::max(wide, skin_.textWidth(lines.back()));
            if (end < tip_.size() && tip_[end] == '\n') lines.emplace_back();
            i = end + 1;
        }
        UiRect r{mouseX_ + 8, mouseY_ + 16, wide + 12, int(lines.size()) * 11 + 8};
        r.x = std::max(0, std::min(r.x, width_ - r.w));
        if (r.bottom() > height_) r.y = mouseY_ - r.h - 4;
        painter_.setLayer(int(popups_.size()) + 1);
        painter_.pushClip(screen(), true);
        painter_.piece("tip", r);
        for (size_t i = 0; i < lines.size(); ++i) painter_.text(r.x + 6, r.y + 3 + int(i) * 11, lines[i], skin_.color("text"));
        painter_.popClip();
    } else {
        tipWarm_ = std::max(0.0f, tipWarm_ - dt_);
    }

    if (pointer_ != pointerShown_) glfwSetCursor(window_, pointers_[int(pointer_)]);
    pointerShown_ = pointer_;
    found_.swap(foundNow_);
}

// -----------------------------------------------------------------------------
// idOf: turns a name into a number
//
// How: a "hash" (FNV-1a) that starts with the number of the area it's in. So two
// panels can both have a button "Save".
// -----------------------------------------------------------------------------
UiId Ui::idOf(const std::string& name) const {
    uint32_t h = areas_.empty() ? 2166136261u : areas_.back().id;
    for (const char c : name) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
    return h ? h : 1;
}

// -----------------------------------------------------------------------------
// takeKey: was this key pressed? If so, nobody else gets it
// -----------------------------------------------------------------------------
bool Ui::takeKey(int key, int mods) {
    for (size_t i = 0; i < keys_.size(); ++i)
        if (keys_[i].key == key && keys_[i].mods == mods) {
            keys_.erase(keys_.begin() + long(i));
            return true;
        }
    return false;
}

// -----------------------------------------------------------------------------
// shortcut: a key for the whole program, such as Ctrl+S
//
// Why the exceptions: while you type a text, "s" is a letter, and Ctrl+Z takes back
// your typing and not the last thing you built. An open menu has the keys first.
// -----------------------------------------------------------------------------
bool Ui::shortcut(int mods, int key) {
    if (!popups_.empty()) return false;
    if (edit_.id) {
        if (!(mods & (GLFW_MOD_CONTROL | GLFW_MOD_ALT)) && (key < GLFW_KEY_F1 || key > GLFW_KEY_F25)) return false;
        for (const int k : {GLFW_KEY_A, GLFW_KEY_C, GLFW_KEY_V, GLFW_KEY_X, GLFW_KEY_Z, GLFW_KEY_Y})
            if (key == k) return false;
    }
    return takeKey(key, mods);
}

// -----------------------------------------------------------------------------
// control: what are the mouse and the keys doing with this rectangle?
//
// All controls are built on this.
//
// How:
// - It's below the mouse if it's on the mouse's layer and not scrolled out of view.
//   While a button is held, only the control that it was pressed on counts.
// - A click is pressing and letting go on the same control. So you can still change
//   your mind: move away before you let go.
// - Space and Enter press the control that has the keys.
// -----------------------------------------------------------------------------
UiTouch Ui::control(UiId id, const UiRect& r, UiPointer pointer, bool keys) {
    UiTouch t;
    lastId_ = id;
    lastRect_ = r;
    const bool over = layer_ == mouseLayer_ && r.contains(mouseX_, mouseY_) && painter_.clip().contains(mouseX_, mouseY_);
    if (over && (active_ == 0 || active_ == id)) hoverNow_ = id;
    lastHover_ = over && (active_ == 0 || active_ == id);
    if (disabled_) return t;

    t.hover = lastHover_;
    if (t.hover && pressed_[0]) {
        active_ = id;
        t.pressed = true;
        if (keys) focus_ = id;
        t.doubleClicked = clicks_ == 2;
    }
    if (t.hover && pressed_[1]) t.rightClicked = true;
    if (active_ == id) {
        activeSeen_ = true;
        t.held = down_[0] || t.pressed;
        if (released_[0]) {
            t.released = true;
            t.clicked = over;
            t.held = false;
        }
    }
    if (t.hover || t.held) pointer_ = pointer;
    if (keys) {
        if (layer_ == int(popups_.size())) order_.push_back(id);
        if (focus_ == id) {
            focusSeen_ = true;
            t.focused = hasKeys(id);
            if (t.focused && pointer != UiPointer::Text && (takeKey(GLFW_KEY_SPACE) || takeKey(GLFW_KEY_ENTER))) t.clicked = true;
            // Reached with Tab, but out of view? Then scroll there.
            Area& a = areas_.back();
            if (focusMoved_ && (r.y < a.view.y || r.bottom() > a.view.bottom()))
                memory_[a.id].scroll += r.y < a.view.y ? r.y - a.view.y - 8 : r.bottom() - a.view.bottom() + 8;
        }
    }
    return t;
}

// -----------------------------------------------------------------------------
// touch: the same for controls that are made outside of this folder
// -----------------------------------------------------------------------------
UiTouch Ui::touch(const std::string& name, const UiRect& r, UiPointer pointer, bool keys) {
    remember(shown(name), r);
    return control(idOf(name), r, pointer, keys);
}

// -----------------------------------------------------------------------------
// focusRing: a frame around the control that has the keys
//
// Why only sometimes: it's a help for those who use the keyboard. With the mouse, it
// would only be in the way, so it's shown after somebody has pressed Tab.
// -----------------------------------------------------------------------------
void Ui::focusRing(UiId id, const UiRect& r) {
    if (showFocus_ && hasKeys(id)) painter_.piece("ring", r.inset(-2));
}

// -----------------------------------------------------------------------------
// middle: writes a text into the middle of a rectangle
//
// The letters stand on the 9th of their 12 lines, which is why it looks better one
// pixel higher than the exact middle.
// -----------------------------------------------------------------------------
void Ui::middle(const UiRect& r, const std::string& s, uint32_t color, bool bold) {
    const int w = std::min(r.w, skin_.textWidth(s, bold));
    painter_.textCut(r.x + (r.w - w) / 2, r.y + (r.h - 11) / 2, r.w, s, color, bold);
}

// -----------------------------------------------------------------------------
// beginArea: from now on, controls go into this rectangle
//
// How: the area remembers how high its contents were in the last frame. If they
// don't fit, it leaves room for a scrollbar, and puts everything higher by as much
// as it's scrolled down.
// -----------------------------------------------------------------------------
void Ui::beginArea(const std::string& name, const UiRect& r, int padding) {
    Area a;
    a.id = idOf(name);
    a.view = r;
    a.padding = padding;
    const Memory& m = memory_[a.id];
    a.bar = m.contentHeight > r.h - 2 * padding;
    a.left = a.x = r.x + padding;
    a.width = std::max(1, r.w - 2 * padding - (a.bar ? BAR + 1 : 0));
    a.top = a.y = a.bottom = r.y + padding - m.scroll;
    a.columns = {0};
    areas_.push_back(a);
    painter_.pushClip(r);
}

// -----------------------------------------------------------------------------
// endArea: the area is complete, so its height is known now
// -----------------------------------------------------------------------------
void Ui::endArea() {
    const Area a = areas_.back();
    painter_.popClip();
    Memory& m = memory_[a.id];
    m.contentHeight = a.bottom - a.top;
    const UiRect inner{a.view.x, a.view.y, a.view.w, a.view.h};
    if (areas_.size() > 1) {
        wheel(inner, m.contentHeight + 2 * a.padding, m.scroll);
        if (a.bar) scrollbar(idOf("scrollbar"), {a.view.right() - BAR - 1, a.view.y + 1, BAR, a.view.h - 2},
                             m.contentHeight + 2 * a.padding, m.scroll);
    }
    m.scroll = std::max(0, std::min(m.scroll, m.contentHeight + 2 * a.padding - a.view.h));
    areas_.pop_back();
}

// -----------------------------------------------------------------------------
// wheel: lets the mouse wheel scroll what's below the mouse
//
// How: the innermost area is asked first, because it ends first. Whoever can scroll
// takes the movement, so that a list and the panel around it don't both move.
// -----------------------------------------------------------------------------
void Ui::wheel(const UiRect& r, int content, int& scroll) {
    if (wheel_ == 0 || content <= r.h || layer_ != mouseLayer_ || !r.contains(mouseX_, mouseY_) ||
        !painter_.clip().contains(mouseX_, mouseY_))
        return;
    wheelRest_ += -wheel_ * float(ROW * 3);  // a touchpad sends small parts of a line
    const int whole = int(wheelRest_);
    wheelRest_ -= float(whole);
    scroll = std::max(0, std::min(scroll + whole, content - r.h));
    wheel_ = 0;
}

// -----------------------------------------------------------------------------
// scrollbar: the bar at the right side
//
// How: the thumb is as big a part of the track as you can see of the contents.
// Dragging it scrolls, and a click next to it goes one page further.
// -----------------------------------------------------------------------------
void Ui::scrollbar(UiId id, const UiRect& r, int content, int& scroll) {
    const int most = std::max(1, content - r.h);
    const int size = std::max(14, std::min(r.h, r.h * r.h / std::max(1, content)));
    scroll = std::max(0, std::min(scroll, most));
    UiRect thumb{r.x, r.y + (r.h - size) * scroll / most, r.w, size};
    const bool wasOff = disabled_ > 0;
    const int off = disabled_;
    disabled_ = 0;  // one may look at everything in a list that can't be changed
    const UiTouch t = control(id, r, UiPointer::Arrow, false);
    disabled_ = off;
    if (t.pressed) {
        if (thumb.contains(mouseX_, mouseY_)) dragStart_ = float(scroll);
        else {
            scroll += mouseY_ < thumb.y ? -r.h : r.h;
            dragStart_ = -1;
        }
    } else if (t.held && dragStart_ >= 0 && r.h > size) {
        scroll = int(dragStart_) + (mouseY_ - pressY_) * most / (r.h - size);
    }
    scroll = std::max(0, std::min(scroll, most));
    thumb.y = r.y + (r.h - size) * scroll / most;
    painter_.piece("track", r);
    painter_.piece(t.hover || t.held ? "thumb_hot" : "thumb", thumb, wasOff ? 0xFFC0C0C0u : 0xFFFFFFFFu);
}

// -----------------------------------------------------------------------------
// beginPanel, beginStrip: areas with a box around them
// -----------------------------------------------------------------------------
void Ui::beginPanel(const std::string& title, const UiRect& r, bool* open) {
    painter_.piece("panel", r);
    painter_.piece("rivet", {r.x + 5, r.y + TITLE / 2 - 1, 3, 3});
    int end = r.right() - 8;
    if (open) {
        const UiRect x{r.right() - 17, r.y + 1, 15, TITLE - 2};  // (odd, like the cross)
        const UiTouch t = control(idOf(title + "/close"), x, UiPointer::Arrow, false);
        remember("close " + shown(title), x);
        painter_.iconIn(t.hover ? "close_hot" : "close", x);
        if (t.clicked) *open = false;
        end -= 8;
    } else painter_.piece("rivet", {end, r.y + TITLE / 2 - 1, 3, 3});
    painter_.textCut(r.x + 12, r.y + (TITLE - 11) / 2, end - r.x - 16, shown(title), skin_.color("light"), true);
    beginArea(title, {r.x + 1, r.y + TITLE, r.w - 2, r.h - TITLE - 2}, PAD);
}

void Ui::beginStrip(const std::string& name, const UiRect& r) {
    painter_.piece("strip", r);
    beginArea(name, r.inset(2), 0);
    flow();
    areas_.back().middleOf = r.h - 4;
}

// -----------------------------------------------------------------------------
// endStrip: the strip is done. How wide does it have to be for all of it to fit?
//
// Why: so that whoever made it can look for a better place next time.
//
// How: what didn't fit went on to a new line, so add up all the lines. The 4 are the
// edges, 2 on each side.
// -----------------------------------------------------------------------------
int Ui::endStrip() {
    const Area& a = areas_.back();
    const int wide = a.wrapped + a.x - a.left - GAP + 4;
    endArea();
    return wide;
}

// -----------------------------------------------------------------------------
// row, flow: how the next controls are placed
//
// Why columns: names on the left and fields on the right, all lined up, are much
// easier to read than controls that begin wherever the text before them ended.
// -----------------------------------------------------------------------------
void Ui::row(std::initializer_list<int> widths) {
    Area& a = areas_.back();
    if (a.column || a.flows) a.y = a.bottom + GAP;
    a.columns.assign(widths);
    a.column = 0;
    a.x = a.left;
    a.lineHeight = 0;
    a.flows = false;
    int all = 0;  // (a popup gets as wide as its widest row)
    for (const int w : widths) all += w > 0 ? w + GAP : 0;
    a.widest = std::max(a.widest, all);
}

void Ui::row(int count) {
    row({0});
    areas_.back().columns.assign(size_t(std::max(1, count)), 0);
}

void Ui::flow() {
    row({0});
    areas_.back().flows = true;
}

// -----------------------------------------------------------------------------
// space: leaves some room before the next line
// -----------------------------------------------------------------------------
void Ui::space(int pixels) {
    Area& a = areas_.back();
    if (a.flows) a.x += pixels;
    else a.y += pixels;
}

// -----------------------------------------------------------------------------
// areaRest: how much height is left in the area?
// -----------------------------------------------------------------------------
int Ui::areaRest() const {
    const Area& a = areas_.back();
    return std::max(40, a.view.bottom() - a.padding - a.y);
}

// -----------------------------------------------------------------------------
// next: where does the next control go?
//
// How: with columns, the free width is shared by those with 0. After the last one
// comes a new line, below the highest control of this one. In a flow, each takes
// the width that it needs, and a new line begins when there's no more room. In a
// toolbar, small controls stand in the middle of its height.
// -----------------------------------------------------------------------------
UiRect Ui::next(int naturalWidth, int height) {
    settled_ = entered_ = false;  // that was about the control before
    if (placed_) {
        placed_ = false;
        return place_;
    }
    Area& a = areas_.back();
    a.widest = std::max(a.widest, naturalWidth);
    UiRect r;
    if (a.flows) {
        if (a.x > a.left && a.x + naturalWidth > a.left + a.width) {
            a.wrapped += a.x - a.left;
            a.x = a.left;
            a.y += a.lineHeight + GAP;
            a.lineHeight = 0;
        }
        r = {a.x, a.y + std::max(0, (a.middleOf - height) / 2), naturalWidth, height};
        a.x += naturalWidth + GAP;
        a.lineHeight = std::max(a.lineHeight, height);
    } else {
        int fixed = GAP * (int(a.columns.size()) - 1), shares = 0;
        for (const int c : a.columns) c ? fixed += c : ++shares;
        const int rest = std::max(0, a.width - fixed);
        int w = a.columns[a.column];
        if (!w) {
            int index = 0;  // the leftover pixels go to the last columns
            for (size_t i = 0; i < a.column; ++i) index += a.columns[i] == 0;
            w = rest * (index + 1) / shares - rest * index / shares;
        }
        r = {a.x, a.y, std::max(1, w), height};
        a.x += w + GAP;
        a.lineHeight = std::max(a.lineHeight, height);
        if (++a.column == a.columns.size()) {
            a.column = 0;
            a.x = a.left;
            a.y += a.lineHeight + GAP;
            a.lineHeight = 0;
        }
    }
    a.bottom = std::max(a.bottom, r.bottom());
    return r;
}

// -----------------------------------------------------------------------------
// tip: explains the control before
// -----------------------------------------------------------------------------
void Ui::tip(const std::string& text) {
    if (lastHover_ && hoverId_ == lastId_ && (hoverTime_ > 0.5f || tipWarm_ > 0)) tip_ = text;
}

// -----------------------------------------------------------------------------
// pushPopup: opens a menu, dropdown or dialog above the layer that we're on
//
// `anchor` is what it belongs to, for example the button that opened it.
// -----------------------------------------------------------------------------
void Ui::pushPopup(UiId id, const UiRect& anchor, Side side, bool bar) {
    const UiId keys = size_t(layer_) < popups_.size() ? popups_[size_t(layer_)].returnFocus : focus_;
    popups_.resize(size_t(layer_));
    Popup p;
    p.id = id;
    p.anchor = anchor;
    p.side = side;
    p.bar = bar;
    p.returnFocus = keys;
    popups_.push_back(p);
    if (side == Side::Middle) focus_ = 0;
}

// -----------------------------------------------------------------------------
// closePopups: closes all but the lowest `keep` ones, and gives the keys back to
// whoever had them before
//
// closeMenus: closes the menus, but not the dialog that they may belong to
// -----------------------------------------------------------------------------
void Ui::closePopups(size_t keep) {
    if (keep >= popups_.size()) return;
    focus_ = popups_[keep].returnFocus;
    focusSeen_ = true;
    popups_.resize(keep);
}

void Ui::closeMenus() {
    size_t keep = popups_.size();
    while (keep > 0 && popups_[keep - 1].side != Side::Middle) --keep;
    closePopups(keep);
}

// -----------------------------------------------------------------------------
// beginPopupId: if this popup is open, starts its area on a layer of its own
//
// How:
// 1. Its size is that of its contents in the last frame. In the very first frame
//    nobody knows it yet, so it's made without being shown.
// 2. Put it below its anchor, or above if there's no room.
// 3. Up and Down walk through the lines, and Enter takes one.
// -----------------------------------------------------------------------------
bool Ui::beginPopupId(UiId id, int width) {
    if (size_t(layer_) >= popups_.size() || popups_[size_t(layer_)].id != id) return false;
    Popup& p = popups_[size_t(layer_)];
    p.seen = true;
    const bool dialog = p.side == Side::Middle;
    const int border = dialog ? 0 : 3;
    int w = std::max(width, p.contentW + 2 * border + 2), h = p.contentH + 2 * border + 2;
    if (dialog) h = p.contentH + TITLE + 2 + 2 * PAD;
    h = std::min(h, height_ - 8);
    if (p.contentH + 2 * border + 2 > height_ - 8 && !dialog) w += BAR + 1;  // the scrollbar
    const UiRect& a = p.anchor;
    int x = a.x, y = a.bottom();
    if (dialog) {
        x = (width_ - w) / 2;
        y = (height_ - h) / 2;
    } else if (p.side == Side::Right) {
        x = a.right() + w > width_ ? a.x - w : a.right();
        y = a.y - border;
    } else if (y + h > height_ && a.y > height_ - y) {
        y = a.y - h;  // more room above
        if (y < 0) y = 0;
    }
    if (p.side == Side::Below && !dialog && y >= a.bottom() && y + h > height_) h = std::max(60, height_ - y);
    x = std::max(0, std::min(x, width_ - w));
    y = std::max(0, std::min(y, height_ - h));
    p.box = p.measured ? UiRect{x, y, w, h} : UiRect{};

    ++layer_;
    outerDisabled_.push_back({id, disabled_});
    disabled_ = 0;
    painter_.setLayer(layer_);
    painter_.pushClip(p.measured ? screen() : UiRect{}, true);
    p.items = 0;
    p.enter = false;
    if (layer_ == int(popups_.size()) && !dialog) {
        const int n = p.itemsBefore;
        p.byKeys = false;
        if (n > 0 && takeKey(GLFW_KEY_DOWN)) { p.cursor = (p.cursor + 1) % n; p.byKeys = true; }
        if (n > 0 && takeKey(GLFW_KEY_UP)) { p.cursor = (std::max(0, p.cursor) + n - 1) % n; p.byKeys = true; }
        if (n > 0 && takeKey(GLFW_KEY_ENTER)) p.enter = true;
        if (p.side == Side::Right && takeKey(GLFW_KEY_LEFT)) p.seen = false;  // back to the menu before
    }
    if (dialog) {
        painter_.fill(screen(), uiColor(0.1f, 0.07f, 0.08f, 0.55f));
        return true;  // beginDialog draws the box
    }
    painter_.piece("popup", {x, y, w, h});
    beginArea("popup" + std::to_string(id), {x + border, y + border - 1, w - 2 * border - 2, h - 2 * border});
    space(1);
    return true;
}

// -----------------------------------------------------------------------------
// endPopup: back to the layer below
// -----------------------------------------------------------------------------
void Ui::endPopup() {
    const Area a = areas_.back();
    endArea();
    // (It may have closed itself just now, and something else may be open instead.)
    if (size_t(layer_ - 1) < popups_.size() && popups_[size_t(layer_ - 1)].id == outerDisabled_.back().first) {
        Popup& p = popups_[size_t(layer_ - 1)];
        p.contentH = a.bottom - a.top;
        p.contentW = a.widest;
        p.itemsBefore = p.items;
        p.measured = true;
        --p.reveal;
    }
    painter_.popClip();
    --layer_;
    painter_.setLayer(layer_);
    disabled_ = outerDisabled_.back().second;
    outerDisabled_.pop_back();
}

// -----------------------------------------------------------------------------
// openPopup, beginPopup: a menu at the mouse
// -----------------------------------------------------------------------------
void Ui::openPopup(const std::string& name) { pushPopup(idOf(name), {mouseX_, mouseY_, 1, 1}, Side::Mouse); }
bool Ui::beginPopup(const std::string& name) { return beginPopupId(idOf(name), 60); }

// -----------------------------------------------------------------------------
// openDialog, beginDialog, closeDialog: a window that must be answered first
//
// Dialogs have the same name in the whole program, so that any panel can open one.
// That's why their number doesn't depend on the area.
// -----------------------------------------------------------------------------
void Ui::openDialog(const std::string& name) {
    const int layer = layer_;
    layer_ = 0;  // it replaces the menu that it was opened from
    pushPopup(UiId(std::hash<std::string>{}(name)) | 1u, {}, Side::Middle);
    layer_ = layer;
    popups_.back().seen = true;
}

bool Ui::beginDialog(const std::string& name, const std::string& title, int width) {
    if (!beginPopupId(UiId(std::hash<std::string>{}(name)) | 1u, width)) return false;
    const UiRect box = popups_[size_t(layer_ - 1)].box;
    bool open = true;
    beginPanel(title, box.w ? box : UiRect{0, 0, width, 100}, &open);
    if (!open) closeDialog();
    return true;
}

void Ui::closeDialog() {
    size_t i = popups_.size();
    while (i > 0 && popups_[i - 1].side != Side::Middle) --i;
    if (i > 0) closePopups(i - 1);
}

// -----------------------------------------------------------------------------
// remember: notes down where a control is, so that find() knows it
//
// If two have the same name, the one in an open menu counts. What has been scrolled
// out of view can't be clicked, so it isn't noted down at all.
// -----------------------------------------------------------------------------
void Ui::remember(const std::string& name, const UiRect& r) {
    const auto it = foundNow_.find(name);
    if (it != foundNow_.end() && it->second.layer > layer_) return;
    if (painter_.clip().contains(r.x + r.w / 2, r.y + r.h / 2)) foundNow_[name] = {r, layer_};
}

// -----------------------------------------------------------------------------
// find: where a control was in the last frame (for test scripts)
//
// clipboard, setClipboard: the text that was copied, in any program
// -----------------------------------------------------------------------------
bool Ui::find(const std::string& name, UiRect& r) const {
    const auto it = found_.find(name);
    if (it != found_.end()) r = it->second.at;
    return it != found_.end();
}

std::string Ui::clipboard() const {
    const char* s = glfwGetClipboardString(window_);
    return s ? s : "";
}

void Ui::setClipboard(const std::string& s) { glfwSetClipboardString(window_, s.c_str()); }
