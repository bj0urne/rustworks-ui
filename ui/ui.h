// =============================================================================
//  ui.h — our own user interface: buttons, fields, lists, menus and windows
// =============================================================================
//
//  How it's used. There are no button objects that you create and keep. In every
//  frame you simply say what should be there, and the answer is what happened:
//
//      ui.beginPanel("Lamp", {10, 10, 160, 200});
//      ui.row({60, 0});                              // two columns: 60 wide, and the rest
//      ui.label("Brightness");
//      if (ui.slider("brightness", value, 0, 100)) relight();
//      if (ui.button("Switch off")) value = 0;
//      ui.endPanel();
//
//  Why this way: the screen can never show something else than what is true. If a
//  lamp is deleted, nobody has to remember to remove its button. It just isn't
//  asked for anymore.
//
//  Names: every control has a name, which must be unique inside its panel, because
//  that's how it's recognized in the next frame. A button's name is its text. If
//  two should say the same, add ## and something else: "Delete##2" shows "Delete".
//
//  Files:
//    ui.cpp        frames, mouse and keyboard, layout, scrolling, popups
//    controls.cpp  buttons, ticks, sliders, numbers, dropdowns, colors
//    lists.cpp     lists, trees, tables, tabs and menus
//    textedit.cpp  typing text
// =============================================================================
#pragma once

#include "skin.h"

#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

struct GLFWcursor;

using UiId = uint32_t;

// -----------------------------------------------------------------------------
// UiTouch: what the mouse and the keyboard are doing with a control
//
// - hover: the mouse is over it. held: the button went down on it and still is.
// - pressed: it went down in this frame. clicked: it was let go on it too (or
//   somebody pressed Enter or space).
// - focused: the keys belong to it.
// -----------------------------------------------------------------------------
struct UiTouch {
    bool hover = false, held = false, pressed = false, clicked = false;
    bool doubleClicked = false, rightClicked = false, released = false, focused = false;
};

// -----------------------------------------------------------------------------
// UiLook: plain button, the important one (orange), or one that is switched on
// -----------------------------------------------------------------------------
enum class UiLook { Plain, Main, On };

// -----------------------------------------------------------------------------
// UiPointer: the shapes of the mouse pointer
// -----------------------------------------------------------------------------
enum class UiPointer { Arrow, Text, LeftRight, UpDown, Count };

// -----------------------------------------------------------------------------
// UiNumber: how a number field behaves
//
// `step` is what one step of dragging or of an arrow key changes. The tag is a
// small colored letter in front, like the X, Y and Z of a position.
//
// The buttons always stand at the sides, - to the left and + to the right, close to the
// number that they change. With `doubles`, they halve and double it.
// -----------------------------------------------------------------------------
struct UiNumber {
    float step = 1, lo = -1e9f, hi = 1e9f;
    int decimals = 0;
    std::string tag, tagColor;
    bool buttons = false;  // - and + at the sides
    bool doubles = false;
    std::vector<float> stops;  // ... which go to the next one of these
    UiNumber(float st = 1, float l = -1e9f, float h = 1e9f, int d = 0) : step(st), lo(l), hi(h), decimals(d) {}
    UiNumber& tagged(const std::string& t, const std::string& c) { tag = t; tagColor = c; return *this; }
    UiNumber& withButtons() { buttons = true; return *this; }
    UiNumber& through(const std::vector<float>& s) { buttons = true; stops = s; return *this; }
    UiNumber& doubling() { buttons = doubles = true; return *this; }
};

// -----------------------------------------------------------------------------
// UiRow, UiPicked: one line of a list, and what was done with the list
//
// A tree is a list too: its lines have an indent, and `fold` says whether there's
// a small arrow in front (0 = no, 1 = closed, 2 = open).
//
// In UiPicked, every number is a line, or -1 if it didn't happen.
// -----------------------------------------------------------------------------
struct UiRow {
    std::string text, icon, note;  // the note is at the right end
    std::string color = "text";
    int indent = 0, fold = 0;
    bool selected = false;
};
struct UiPicked {
    int clicked = -1, doubleClicked = -1, rightClicked = -1, folded = -1;
};
struct UiColumn {
    std::string name;
    int width;
};

// The flat part of a button, without its outline and its edges: icons are centered on it.
UiRect faceOf(const UiRect& r, bool pressed, bool off);

// -----------------------------------------------------------------------------
// fromHsv, toHsv: between red/green/blue and hue/saturation/brightness (see controls.cpp)
// -----------------------------------------------------------------------------
void fromHsv(float h, float s, float v, float out[3]);
void toHsv(const float c[3], float& h, float& s, float& v);

// -----------------------------------------------------------------------------
// Ui: the whole user interface
//
// How a frame goes:
// 1. Between frames, the on...() functions note down what the person does.
// 2. beginFrame() works out where the mouse is and what lies below it.
// 3. The program calls the controls, one after the other.
// 4. endFrame() moves the focus and draws the tooltip. draw() draws it all.
// -----------------------------------------------------------------------------
class Ui {
public:
    bool init(UiCanvas& canvas, GLFWwindow* window, std::string& error);
    void shutdown();
    // Reads the files of assets/ui/ again.
    bool reloadSkin(std::string& error);

    // ---- What the person does ------------------------------------------------
    // The easy way: listen() once after init(), and all of it comes from the window.
    // Or call the functions below it yourself, if your program needs keys of its own.
    void listen();
    void onKey(int key, int action, int mods);
    void onLetter(uint32_t letter);
    void onMouseButton(int button, bool down);
    void onMouseMove(double x, double y);  // in real pixels
    void onScroll(double lines);
    void onFocusLost();

    // ---- The frame -------------------------------------------------------------
    void beginFrame(float dt);
    void endFrame();
    void draw() { painter_.flush(*canvas_); }
    // Or in two steps, if something else has to go in between: first all controls, and
    // then the menus, dialogs and tooltips.
    void drawBelow() { painter_.flush(*canvas_, 0, 1); }
    void drawAbove() { painter_.flush(*canvas_, 1); }

    // How many real pixels a big pixel has. 0 = as fits the screen best. The size of
    // the window doesn't matter: a bigger one has room for more, not bigger buttons.
    void setScale(int s) { wantScale_ = s; }
    int screenScale() const { return screenScale_; }
    // For test scripts: act as if the screen had this many pixels. 0 = the real one.
    void setTestScreen(int w, int h) { testScreenW_ = w; testScreenH_ = h; screenCheck_ = 0; }
    int scale() const { return scale_; }
    int width() const { return width_; }  // of the window, in big pixels
    int height() const { return height_; }
    UiRect screen() const { return {0, 0, width_, height_}; }
    int mouseX() const { return mouseX_; }
    int mouseY() const { return mouseY_; }
    bool ctrl() const;
    bool shift() const;

    // ---- Where the controls go -------------------------------------------------
    // An area: controls are placed in it from top to bottom, and it scrolls if
    // they don't all fit.
    void beginArea(const std::string& name, const UiRect& r, int padding = 0);
    void endArea();
    // A panel: an area in a box with a title. With `open`, it can be closed.
    void beginPanel(const std::string& title, const UiRect& r, bool* open = nullptr);
    void endPanel() { endArea(); }
    // A strip: a sunken box for a toolbar. Its controls are placed from left to right.
    void beginStrip(const std::string& name, const UiRect& r);
    int endStrip();  // returns how wide the strip has to be for all of it to fit

    // The widths of the columns from now on. 0 = an equal share of what's left.
    void row(std::initializer_list<int> widths);
    void row(int count);  // this many equal columns
    // Places controls next to each other in their own size, like words in a text.
    void flow();
    // The next control goes exactly here.
    void place(const UiRect& r) { place_ = r; placed_ = true; }
    void space(int pixels);
    UiRect next(int naturalWidth, int height);  // the place of the next control
    int areaWidth() const { return areas_.back().width; }
    int areaRest() const;  // the height that is still free

    // ---- Controls ----------------------------------------------------------------
    // Those that change something return true in the frame in which they did.
    void label(const std::string& text, const std::string& color = "text", bool bold = false);
    void paragraph(const std::string& text, const std::string& color = "soft");
    void section(const std::string& title);
    bool fold(const std::string& title, bool& open);
    bool button(const std::string& name, const std::string& icon = "", UiLook look = UiLook::Plain);
    bool iconButton(const std::string& name, const std::string& icon, bool on = false, int size = TOOL, UiLook look = UiLook::Plain);
    void join();  // between two iconButtons in a flow: shoulder to shoulder
    bool checkbox(const std::string& name, bool& value);
    bool radio(const std::string& name, int& value, int mine);
    bool choice(const std::string& name, const std::vector<std::string>& items, int& index);
    bool slider(const std::string& name, float& value, float lo, float hi, float step = 1, int decimals = 0);
    bool number(const std::string& name, float& value, const UiNumber& how = UiNumber());
    bool number(const std::string& name, int& value, const UiNumber& how = UiNumber());
    bool dropdown(const std::string& name, const std::vector<std::string>& items, int& index);
    bool color(const std::string& name, uint8_t rgb[3]);  // a field that opens the mixer
    bool mixer(const std::string& name, uint8_t rgb[3]);
    void progress(float part, const std::string& text);
    bool card(const std::string& name, int texture, const std::string& note, int dots, bool selected);
    bool tile(const std::string& name, int texture, int size, bool selected);
    bool splitter(const std::string& name, const UiRect& r, bool upright, int& size, int lo, int hi, bool fromEnd = false);
    // What else was done with the control before? Works for all of them.
    bool rightClicked() const { return lastHover_ && !disabled_ && pressed_[1]; }
    bool doubleClicked() const { return lastHover_ && !disabled_ && pressed_[0] && clicks_ == 2; }
    // An explanation that appears if the mouse rests on the control before.
    void tip(const std::string& text);

    bool textField(const std::string& name, std::string& text, const std::string& hint = "", const std::string& icon = "");
    bool textBox(const std::string& name, std::string& text, int height);
    // The next text field or box is ready to type, with everything in it selected.
    void typeInNext() { typeInNext_ = true; }

    UiPicked list(const std::string& name, int height, int count, int current, const std::function<UiRow(int)>& line);
    UiPicked table(const std::string& name, int height, const std::vector<UiColumn>& columns, int count, int current,
                   int& sortBy, bool& backwards, const std::function<std::string(int, int)>& cell);
    bool tabs(const std::string& name, const std::vector<std::string>& items, int& index, int* closed = nullptr);

    // Controls between these two are gray and can't be used.
    void beginDisabled(bool off = true) { disabled_ += off ? 1 : 0; offs_.push_back(off); }
    void endDisabled() { disabled_ -= offs_.back() ? 1 : 0; offs_.pop_back(); }

    // Has the value just been settled (the mouse let go, or Enter pressed)? That's
    // the moment for one step of undo, and not every pixel of a drag.
    bool settled() const { return settled_; }
    // Has the text field that was just drawn been finished with Enter? (Settled is also true
    // if you clicked somewhere else, and that could have been Cancel.)
    bool entered() const { return entered_; }
    // A key that the text field that was just drawn has no use for, such as up and down
    bool keyInField(int key) { return edit_.id != 0 && edit_.id == lastId_ && takeKey(key); }

    // ---- Menus, popups and dialogs -----------------------------------------------
    void beginMenuBar(const UiRect& r, bool box = true);  // without a box: on top of something else
    int menuBarEnd() const { return barX_; }              // where its last title ends
    void endMenuBar();
    bool beginMenu(const std::string& name);  // in the bar, or inside another menu
    void endMenu() { endPopup(); }
    bool menuItem(const std::string& name, const std::string& keys = "", bool ticked = false, const std::string& icon = "");
    void menuLine();
    // A menu at the mouse, for right clicks. Open it, and call beginPopup every frame.
    void openPopup(const std::string& name);
    bool beginPopup(const std::string& name);
    void endPopup();
    // A window in the middle that has to be answered first.
    void openDialog(const std::string& name);
    bool beginDialog(const std::string& name, const std::string& title, int width);
    void endDialog() { endPopup(); }
    void closeDialog();
    bool popupOpen() const { return !popups_.empty(); }
    bool menuOpen() const { return !popups_.empty() && popups_.back().side != Side::Middle; }  // (not a dialog)

    // ---- For the rest of the program -------------------------------------------
    // Has this key been pressed, with exactly these of Ctrl, Shift and Alt?
    bool shortcut(int mods, int key);
    bool typing() const { return edit_.id != 0; }  // the letters go into a text
    bool typingIn(const std::string& name) { return edit_.id != 0 && edit_.id == idOf(name); }  // into this field of this area
    bool usesMouse() const { return hoverNow_ != 0 || active_ != 0 || mouseLayer_ != 0; }

    // Is somebody in the middle of dragging or typing? Then a change isn't finished yet.
    bool busy() const { return active_ != 0 || edit_.id != 0; }

    // For controls of your own: the mouse, the painter and the skin. Without `keys`, it never
    // gets the keyboard, so Enter and the arrow keys stay free for something else.
    UiTouch touch(const std::string& name, const UiRect& r, UiPointer pointer = UiPointer::Arrow, bool keys = true);
    UiPainter& painter() { return painter_; }
    const UiSkin& skin() const { return skin_; }

    // For test scripts: where was the control with this name in the last frame?
    bool find(const std::string& name, UiRect& r) const;
    std::string clipboard() const;
    void setClipboard(const std::string& s);

    // The measurements, in big pixels. Everything else follows from them, so this is
    // the place to make all controls a little bigger or smaller.
    //
    // Whatever stands in a button should be easy to center: the room inside of it and the
    // icon are both odd, or both even. Otherwise one side gets a pixel more than the other.
    static constexpr int H = 16;                        // the height of a button or field
    static constexpr int STEP = 17;                     // the width of a - or + button (odd, like the icons)
    static constexpr int TEXT = (H - UiSkin::LINE) / 2;  // where the text in it begins
    static constexpr int TOOL = 24;                     // the width of a big key, for tools
    static constexpr int FRONT = 4;                     // the height of its thick front
    static constexpr int KEY = 21 + FRONT;              // its height, with the front
    static constexpr int SINK = FRONT - 1;              // how far it goes down
    static constexpr int ROW = 14;                      // the height of a line in a list or menu
    static constexpr int TAB = 16;                      // the height of a tab
    static constexpr int TITLE = 13;  // the height of a panel's title (the piece "panel" has to fit)
    static constexpr int BAR = 8;     // the width of a scrollbar
    static constexpr int GAP = 3;     // the space between two controls
    static constexpr int PAD = 5;     // the space at the sides of a panel

private:
    // An area that controls are being placed in right now.
    struct Area {
        UiId id = 0;
        UiRect view;
        int left = 0, width = 0, top = 0, x = 0, y = 0, lineHeight = 0, bottom = 0, widest = 0, padding = 0;
        int middleOf = 0;  // in a toolbar: its height
        int wrapped = 0;   // in a flow: how long the lines before this one were, together
        std::vector<int> columns;
        size_t column = 0;
        bool flows = false, bar = false;
    };
    // What is remembered about a control from one frame to the next.
    struct Memory {
        int scroll = 0, contentHeight = 0, cursor = -1, seenCurrent = -2;
        float hue = 0, saturation = 0, value = 0;
        uint32_t rgb = 0xFFFFFFFFu;
        std::vector<int> widths;
    };
    // An open menu, dropdown or dialog. They are stacked: a submenu is above its
    // menu. Each has its own layer of the painter.
    enum class Side { Below, Right, Mouse, Middle };
    struct Popup {
        UiId id = 0, returnFocus = 0;
        UiRect anchor, box;
        Side side = Side::Below;
        bool bar = false, seen = true, measured = false, enter = false, byKeys = false;
        int cursor = -1, items = 0, itemsBefore = 0, contentW = 0, contentH = 0;
        int reveal = 3;  // for the first frames: scroll to the chosen line
    };
    struct Key {
        int key, mods;
    };
    // The text that's being typed in. `cursor` and `anchor` are places in the text;
    // what's between them is selected.
    struct Edit {
        UiId id = 0;
        size_t cursor = 0, anchor = 0;
        int scrollX = 0, goalX = -1;
        std::string original, number;
        struct Step { std::string text; size_t cursor; };
        std::vector<Step> undo, redo;
        bool typingRun = false;
        float blink = 0;
    };

    UiId idOf(const std::string& name) const;
    static std::string shown(const std::string& name) { return name.substr(0, name.find("##")); }
    UiTouch control(UiId id, const UiRect& r, UiPointer pointer = UiPointer::Arrow, bool keys = true);
    void focusRing(UiId id, const UiRect& r);
    bool takeKey(int key, int mods = 0);
    bool hasKeys(UiId id) const { return focus_ == id && layer_ == int(popups_.size()) && !disabled_; }
    void scrollbar(UiId id, const UiRect& r, int content, int& scroll);
    void wheel(const UiRect& r, int content, int& scroll);
    uint32_t ink(const char* name = "text") const { return skin_.color(disabled_ ? "off" : name); }
    void middle(const UiRect& r, const std::string& s, uint32_t color, bool bold = false);
    void pushPopup(UiId id, const UiRect& anchor, Side side, bool bar = false);
    void closePopups(size_t keep);
    void closeMenus();
    bool beginPopupId(UiId id, int width);
    bool popupLine(UiId id, const UiRect& r, bool& active);
    // textedit.cpp
    void startEdit(UiId id, const std::string& text, bool all);
    bool takeTyping(UiId id);
    bool editKeys(std::string& text, bool lines, int page);
    bool replaceSelection(std::string& text, const std::string& with);
    void moveCursor(const std::string& text, size_t to, bool select);
    void drawLine(const std::string& text, size_t from, size_t to, int x, int y, bool active);
    size_t letterAt(const std::string& text, size_t from, size_t to, int x) const;
    bool editLine(UiId id, const UiRect& r, std::string& text, const UiTouch& t);
    bool numberField(UiId id, const UiRect& r, float& value, const UiNumber& how);

    UiCanvas* canvas_ = nullptr;
    GLFWwindow* window_ = nullptr;
    UiSkin skin_;
    UiPainter painter_;
    GLFWcursor* pointers_[int(UiPointer::Count)] = {};
    int pointerScale_ = 0;
    void makePointers();
    bool listens_ = false;
    void lookAtMouse();
    UiPointer pointer_ = UiPointer::Arrow, pointerShown_ = UiPointer::Count;

    int wantScale_ = 0, screenScale_ = 1, testScreenW_ = 0, testScreenH_ = 0;
    double screenCheck_ = 0;  // when to look at the screen again
    int scaleOfScreen() const;
    int scale_ = 1, width_ = 1, height_ = 1;
    float dt_ = 0;
    double time_ = 0;

    // Mouse and keyboard. The ...Next_ ones collect what happens until the frame
    // begins.
    double realX_ = -1, realY_ = -1;
    int mouseX_ = -1, mouseY_ = -1, pressX_ = 0, pressY_ = 0, mods_ = 0;
    bool down_[3] = {}, pressed_[3] = {}, released_[3] = {}, pressedNext_[3] = {}, releasedNext_[3] = {};
    float wheel_ = 0, wheelNext_ = 0, wheelRest_ = 0;
    std::vector<Key> keys_, keysNext_;
    std::string letters_, lettersNext_;
    double clickTime_ = -10;
    int clicks_ = 0;
    float dragStart_ = 0;  // the value when the mouse went down
    bool dragged_ = false;

    // hoverNow_: the control below the mouse. active_: the one that the mouse was
    // pressed on. focus_: the one that gets the keys.
    UiId hoverNow_ = 0, hoverId_ = 0, active_ = 0, focus_ = 0;
    bool typeInNext_ = false;
    bool activeSeen_ = false, focusSeen_ = false, editSeen_ = false, showFocus_ = false, focusMoved_ = false;
    float hoverTime_ = 0, tipWarm_ = 0;
    std::vector<UiId> order_;  // the controls in the order of the Tab key
    UiId lastId_ = 0;
    UiRect lastRect_;
    bool lastHover_ = false, settled_ = false, entered_ = false;
    std::string tip_;

    std::vector<Area> areas_;
    std::unordered_map<UiId, Memory> memory_;
    UiRect place_;
    bool placed_ = false;
    int disabled_ = 0;
    std::vector<bool> offs_;

    std::vector<Popup> popups_;
    std::vector<std::pair<UiId, int>> outerDisabled_;  // of the popups around this one
    int layer_ = 0, mouseLayer_ = 0;
    int barX_ = 0;
    UiRect bar_;
    UiId barHover_ = 0;  // the title below the mouse in the last frame
    std::vector<std::pair<UiId, UiRect>> barTitles_;

    Edit edit_;
    struct Found {
        UiRect at;
        int layer = 0;
    };
    std::map<std::string, Found> found_, foundNow_;
    void remember(const std::string& name, const UiRect& r);
};
