// =============================================================================
//  testpage.cpp — a page with every control of our user interface on it
// =============================================================================
#include "testpage.h"

#include "engine/png.h"
#include "ui.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>

namespace {
// -----------------------------------------------------------------------------
// Picture: a texture of the game, to have something to show
// -----------------------------------------------------------------------------
struct Picture {
    std::string name;
    int texture = -1, w = 0, h = 0;
};

// -----------------------------------------------------------------------------
// loadPictures: reads the first few textures of assets/textures/
//
// How: like the level does, with smaller copies of each ("mips"). Without them, a
// small picture of a big texture would flicker, because most pixels are skipped.
// Every pixel of a copy is the average of four.
// -----------------------------------------------------------------------------
std::vector<Picture> loadPictures(Renderer& renderer) {
    namespace fs = std::filesystem;
    std::vector<Picture> out;
    std::error_code wrong;
    fs::path folder = "assets/textures";
#ifdef RUSTWORKS_SOURCE_DIR
    if (!fs::is_directory(folder, wrong)) folder = fs::path(RUSTWORKS_SOURCE_DIR) / folder;
#endif
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(folder, wrong))
        if (e.path().extension() == ".png") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const fs::path& file : files) {
        std::ifstream f(file, std::ios::binary);
        const std::vector<char> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        PngImage p;
        std::string error;
        if (!decodePng(reinterpret_cast<const uint8_t*>(data.data()), data.size(), p, error)) continue;
        std::vector<std::vector<uint32_t>> mips(1);
        for (size_t i = 0; i < p.rgba.size(); i += 4)
            mips[0].push_back(p.rgba[i] | (uint32_t(p.rgba[i + 1]) << 8) | (uint32_t(p.rgba[i + 2]) << 16) | (uint32_t(p.rgba[i + 3]) << 24));
        for (int w = p.w, h = p.h; w % 2 == 0 && h % 2 == 0;) {
            const std::vector<uint32_t> big = mips.back();
            std::vector<uint32_t> half;
            for (int y = 0; y < h; y += 2)
                for (int x = 0; x < w; x += 2) {
                    uint32_t c = 0;
                    for (int shift = 0; shift < 32; shift += 8) {
                        uint32_t sum = 0;
                        for (const int at : {y * w + x, y * w + x + 1, (y + 1) * w + x, (y + 1) * w + x + 1})
                            sum += (big[size_t(at)] >> shift) & 255;
                        c |= (sum / 4) << shift;
                    }
                    half.push_back(c);
                }
            mips.push_back(half);
            w /= 2;
            h /= 2;
        }
        out.push_back({file.stem().string(), renderer.createTexture(p.w, p.h, mips), p.w, p.h});
    }
    return out;
}

// -----------------------------------------------------------------------------
// Thing: a line in the list of objects. `parent` is -1, or the group it's in
// -----------------------------------------------------------------------------
struct Thing {
    std::string name, icon, what;
    int parent = -1;
    bool open = true, selected = false;
};

// -----------------------------------------------------------------------------
// Page: the values that the controls change, and the page that shows them
// -----------------------------------------------------------------------------
class Page {
public:
    Page(Ui& ui, std::vector<Picture> pictures) : ui(ui), pictures(std::move(pictures)) {
        const char* const rooms[] = {"Loading bay", "Office", "Lift"};
        const char* const kinds[][2] = {{"t_crate", "crate"}, {"t_door", "door"}, {"t_light", "lamp"}, {"t_button", "button"},
                                        {"t_man", "soldier"}, {"t_item", "medkit"}, {"t_wall", "wall"}, {"t_sound", "sound"}};
        for (int r = 0; r < 3; ++r) {
            const int group = int(things.size());
            things.push_back({rooms[r], "box", "", -1, r < 2, false});
            for (int i = 0; i < 9 - r * 2; ++i) {
                const auto& k = kinds[(i * 3 + r) % 8];
                things.push_back({std::string(k[1]) + "_" + std::to_string(r * 10 + i + 1), k[0], k[1], group, false, false});
            }
        }
        things[1].selected = true;
        say("Welcome! Click around: nothing here can break.");
    }

    void frame(float dt, float fps);
    void print() const;
    bool quit = false;
    bool reset = false;  // begin again with a new page

private:
    Ui& ui;
    std::vector<Picture> pictures;

    std::vector<Thing> things;
    std::vector<std::string> log;
    std::string status;
    int current = 1;  // the object that was clicked last

    int leftWidth = 186, rightWidth = 186, bottomHeight = 126;
    bool showLeft = true, showRight = true, showBottom = true;
    int tool = 0, page = 0, scaleChoice = 0;
    bool moving = true, locked = false, snap = true, ringing = false;
    int side = 1, amount = 1, presses = 0;
    float volume = 70, brightness = 1.5f;
    float pos[3] = {128, -64, 16}, size[3] = {64, 64, 64};
    int grid = 16;
    std::string name = "crate_1", search, note = "Behind this door is the lift.\nIt needs both fuses.\n\nTry: 3*64 in a number field,\nCtrl+Z, a double click on a word,\nor letters like å, ä, ö and é.";
    int kind = 2, target = 0, texture = 0, sortBy = 0;
    bool backwards = false, moreOpen = true;
    uint8_t lamp[3] = {255, 186, 96};
    float loading = 0;
    std::vector<std::string> maps{"loading_bay", "pumping_station", "test_room"};
    int map = 0;

    int find(const std::string& prefix) const;
    void say(const std::string& s);
    void menus();
    void toolbar(const UiRect& r);
    void buttonsPanel(const UiRect& r);
    void settingsPanel(const UiRect& r);
    void objectsPanel(const UiRect& r);
    void shelf(const UiRect& r);
    void dialogs();
};

// -----------------------------------------------------------------------------
// say: writes something into the status bar and the log
// -----------------------------------------------------------------------------
void Page::say(const std::string& s) {
    status = s;
    log.push_back(s);
}

// -----------------------------------------------------------------------------
// find: the picture with this name, or the first one
// -----------------------------------------------------------------------------
int Page::find(const std::string& wanted) const {
    for (const Picture& p : pictures)
        if (p.name == wanted) return p.texture;
    return pictures.empty() ? -1 : pictures[0].texture;
}

// -----------------------------------------------------------------------------
// menus: the row of menus at the top
// -----------------------------------------------------------------------------
void Page::menus() {
    ui.beginMenuBar({0, 0, ui.width(), 16});
    if (ui.beginMenu("File")) {
        if (ui.menuItem("New", "Ctrl+N", false, "new")) say("File > New");
        if (ui.menuItem("Open...", "Ctrl+O", false, "open")) say("File > Open");
        if (ui.beginMenu("Open recent")) {
            for (const std::string& m : maps)
                if (ui.menuItem(m)) say("File > Open recent > " + m);
            ui.endMenu();
        }
        if (ui.menuItem("Save", "Ctrl+S", false, "save")) say("File > Save");
        ui.menuLine();
        if (ui.menuItem("Quit")) ui.openDialog("quit");
        ui.endMenu();
    }
    if (ui.beginMenu("Edit")) {
        if (ui.menuItem("Undo", "Ctrl+Z", false, "undo")) say("Edit > Undo");
        ui.beginDisabled();
        ui.menuItem("Redo", "Ctrl+Y", false, "redo");
        ui.endDisabled();
        ui.menuLine();
        if (ui.menuItem("Reset this page")) reset = true;
        ui.endMenu();
    }
    if (ui.beginMenu("View")) {
        if (ui.menuItem("Buttons", "", showLeft)) showLeft = !showLeft;
        if (ui.menuItem("Objects", "", showRight)) showRight = !showRight;
        if (ui.menuItem("Shelf", "", showBottom)) showBottom = !showBottom;
        ui.menuLine();
        if (ui.beginMenu("Size of the pixels")) {
            const char* const names[] = {"As fits the screen", "1 x 1", "2 x 2", "3 x 3", "4 x 4"};
            for (int i = 0; i < 5; ++i)
                if (ui.menuItem(names[i], "", scaleChoice == i)) ui.setScale(scaleChoice = i);
            ui.endMenu();
        }
        if (ui.menuItem("Read the pictures again", "F5")) {
            std::string error;
            say(ui.reloadSkin(error) ? "The pictures of assets/ui were read again." : error);
        }
        ui.endMenu();
    }
    if (ui.beginMenu("Help")) {
        if (ui.menuItem("About this page")) ui.openDialog("about");
        ui.endMenu();
    }
    ui.endMenuBar();
    const std::string title = "Rustworks  -  test page";
    const int x = ui.width() - ui.skin().textWidth(title) - 8;
    ui.painter().icon("mascot", x - 19, -1);
    ui.painter().text(x, 2, title, ui.skin().color("soft"));
}

// -----------------------------------------------------------------------------
// toolbar: icons, and the options of the chosen tool
// -----------------------------------------------------------------------------
void Page::toolbar(const UiRect& r) {
    ui.beginStrip("toolbar", r);
    const char* const files[][3] = {{"new", "New", "New (Ctrl+N)"}, {"open", "Open", "Open (Ctrl+O)"}, {"save", "Save", "Save (Ctrl+S)"},
                                    {"undo", "Undo", "Undo (Ctrl+Z)"}, {"redo", "Redo", "Nothing to redo. Gray buttons explain themselves too."}};
    for (int i = 0; i < 5; ++i) {
        if (i == 3) ui.space(5);
        else if (i) ui.join();
        ui.beginDisabled(i == 4);
        if (ui.iconButton(std::string(files[i][1]) + "##tool", files[i][0])) say(std::string("Button: ") + files[i][1]);
        ui.endDisabled();
        ui.tip(files[i][2]);
    }
    ui.space(5);
    const char* const tools[][3] = {{"select", "Select", "Select objects"}, {"move", "Move", "Move them"}, {"size", "Resize", "Pull at the sides"},
                                    {"rotate", "Rotate", "Turn them"}, {"nodes", "Nodes", "Move single corners"}, {"cut", "Cut", "Cut a brush in two"},
                                    {"box", "Box", "Draw a new brush"}, {"entity", "Entity", "Place a lamp, a door, a soldier..."},
                                    {"paint", "Paint", "Put a texture on a side"}, {"text", "Text", "Write on a wall"}, {"decal", "Decal", "Stick a picture on a wall"}};
    for (int i = 0; i < 11; ++i) {
        if (i) ui.join();
        if (ui.iconButton(tools[i][1], tools[i][0], tool == i)) { tool = i; say(std::string("Tool: ") + tools[i][1]); }
        ui.tip(std::string(tools[i][1]) + ": " + tools[i][2]);
    }
    ui.space(5);
    ui.label("Grid", "soft");
    if (ui.number("Grid size", grid, UiNumber(8, 8, 128).withButtons())) say("Grid: " + std::to_string(grid));
    ui.tip("Drag the number to the left or right, click it to type, or use the buttons.");
    ui.space(5);
    if (ui.button("Play", "play", UiLook::Main)) say("Play! (Here it does nothing.)");
    ui.endStrip();
}

// -----------------------------------------------------------------------------
// buttonsPanel: everything that is clicked
// -----------------------------------------------------------------------------
void Page::buttonsPanel(const UiRect& r) {
    ui.beginPanel("Buttons", r, &showLeft);
    ui.section("Buttons");
    ui.row(2);
    if (ui.button("Click me")) {
        ++presses;
        say("Clicked " + std::to_string(presses) + (presses == 1 ? " time" : " times"));
    }
    if (ui.button("Important", "", UiLook::Main)) say("The orange button is the one you usually want.");
    if (ui.button("Copy", "copy")) say("Copy");
    if (ui.button("Delete...", "trash")) ui.openDialog("delete");
    if (ui.button("Ringing", "", ringing ? UiLook::On : UiLook::Plain)) { ringing = !ringing; say(ringing ? "The alarm rings" : "Silence"); }
    ui.tip("This one stays down until you click it again.");
    ui.beginDisabled();
    ui.button("Not now");
    ui.endDisabled();
    ui.tip("Disabled: select something first.");

    ui.section("Yes or no");
    ui.row(2);
    if (ui.checkbox("Moves", moving)) say(moving ? "It moves" : "It stands still");
    if (ui.checkbox("Snap to grid", snap)) say(snap ? "Snapping" : "Free");
    ui.checkbox("Locked", locked);
    ui.beginDisabled();
    bool never = true;
    ui.checkbox("Can't change", never);
    ui.endDisabled();

    ui.section("One of several");
    ui.row(3);
    if (ui.radio("Left", side, 0) | ui.radio("Middle", side, 1) | ui.radio("Right", side, 2)) say("Side: " + std::to_string(side));
    ui.row({0});
    if (ui.choice("amount", {"None", "Some", "Many", "All"}, amount)) say("Amount: " + std::to_string(amount));

    ui.section("About this much");
    ui.row({54, 0});
    ui.label("Volume");
    ui.slider("Volume slider", volume, 0, 100);
    if (ui.settled()) say("Volume: " + std::to_string(int(volume)));
    ui.label("Brightness");
    ui.slider("Brightness slider", brightness, 0, 4, 0.05f, 2);
    ui.beginDisabled(!ringing);
    ui.label("Alarm");
    float loud = 40;
    ui.slider("Alarm slider", loud, 0, 100);
    ui.endDisabled();
    ui.row({0});
    ui.progress(loading, std::to_string(int(loading * 100)) + " %");
    ui.endPanel();
}

// -----------------------------------------------------------------------------
// settingsPanel: numbers, texts, dropdowns, colors and cards
// -----------------------------------------------------------------------------
void Page::settingsPanel(const UiRect& r) {
    UiRect p = r;
    ui.place({r.x, r.y, r.w, Ui::TAB});
    int closed = -1;
    if (ui.tabs("maps", maps, map, &closed)) say("Map: " + maps[size_t(map)]);
    if (closed >= 0 && maps.size() > 1) {
        say("Closed " + maps[size_t(closed)]);
        maps.erase(maps.begin() + closed);
        map = std::max(0, std::min(map - (map > closed ? 1 : 0), int(maps.size()) - 1));
    }
    p.y += Ui::TAB;
    p.h -= Ui::TAB;
    ui.painter().piece("box", p);
    ui.beginArea("settings", p.inset(2), Ui::PAD);
    const char* const kinds[4][2] = {{"Broken", "crate_slats"}, {"Fragile", "crate_shipping"}, {"Sturdy", "crate_wood"}, {"Military", "crate_army"}};
    const int hits[4] = {1, 2, 3, 5};
    ui.section("Numbers and names");
    ui.row({52, 0});
    ui.label("Name");
    if (ui.textField("Name field", name, "Give it a name")) {}
    if (ui.settled()) say("Name: " + name);
    ui.row({52, 0, 0, 0});
    const char* const axes[3][2] = {{"X", "x"}, {"Y", "y"}, {"Z", "z"}};
    ui.label("Position");
    bool moved = false;
    for (int i = 0; i < 3; ++i) {
        ui.number(std::string("Position ") + axes[i][0], pos[i], UiNumber(snap ? float(grid) : 1, -4096, 4096, 2).tagged(axes[i][0], axes[i][1]));
        moved |= ui.settled();
        ui.tip("Drag to the left or right, or click and type. 3*64 works too. Shift: faster, Ctrl: finer.");
    }
    if (moved) say("Position settled: that would be one step of undo");
    ui.label("Size");
    for (int i = 0; i < 3; ++i)
        ui.number(std::string("Size ") + axes[i][0], size[i], UiNumber(8, 1, 1024).tagged(axes[i][0], axes[i][1]));
    ui.row({52, 0, 2, 36, 0});
    ui.label("Kind");
    if (ui.dropdown("Kind", {"Broken", "Fragile", "Sturdy", "Military"}, kind)) say(std::string("Kind: ") + kinds[kind][0]);
    ui.next(1, 1);
    ui.label("Opens");
    std::vector<std::string> targets{"(nothing)"};
    for (int i = 1; i < 40; ++i) targets.push_back("door_" + std::to_string(i));
    if (ui.dropdown("Opens field", targets, target)) say("Opens: " + targets[size_t(target)]);
    ui.label("Light");
    ui.color("Light color", lamp);
    if (ui.settled()) say("Light: " + std::to_string(lamp[0]) + " " + std::to_string(lamp[1]) + " " + std::to_string(lamp[2]));
    ui.next(1, 1);
    ui.label("Off");
    ui.beginDisabled();
    int zero = 0;
    ui.dropdown("Off field", {"Can't change"}, zero);
    ui.endDisabled();

    ui.section("Cards");
    ui.flow();
    for (int i = 0; i < 4; ++i) {
        if (ui.card(std::string(kinds[i][0]) + "##card", find(kinds[i][1]), "", hits[i], kind == i)) { kind = i; say(std::string("Card: ") + kinds[i][0]); }
        ui.tip(std::to_string(hits[i]) + (hits[i] == 1 ? " swing" : " swings") + " of the crowbar");
    }
    ui.row({0});
    if (ui.fold("Notes (this part can be folded away)", moreOpen)) {
        ui.textBox("Notes box", note, 88);
        if (ui.settled()) say("The notes have changed");
    }
    ui.endArea();
}

// -----------------------------------------------------------------------------
// objectsPanel: a tree with a search field, and a menu for the right mouse button
//
// How: first collect the lines that are to be seen: the groups, and what's inside if
// they are open. While you search, only what fits, and the groups are ignored.
// -----------------------------------------------------------------------------
void Page::objectsPanel(const UiRect& r) {
    ui.beginPanel("Objects", r, &showRight);
    ui.row({0});
    ui.textField("Search field", search, "Search...", "find");
    std::vector<int> lines;
    int now = -1, chosen = 0;
    for (int i = 0; i < int(things.size()); ++i) {
        const Thing& t = things[size_t(i)];
        chosen += t.selected;
        const bool fits = search.empty() ? t.parent < 0 || things[size_t(t.parent)].open : t.parent >= 0 && t.name.find(search) != std::string::npos;
        if (!fits) continue;
        if (i == current) now = int(lines.size());
        lines.push_back(i);
    }
    const UiPicked picked = ui.list("Object list", std::max(60, ui.areaRest() - Ui::H - Ui::GAP), int(lines.size()), now, [&](int i) {
        const Thing& t = things[size_t(lines[size_t(i)])];
        UiRow row;
        row.text = t.name;
        row.icon = t.icon;
        row.note = t.what;
        row.indent = t.parent >= 0 && search.empty();
        row.fold = t.parent >= 0 || !search.empty() ? 0 : t.open ? 2 : 1;
        row.selected = t.selected;
        return row;
    });
    if (picked.folded >= 0) {
        Thing& t = things[size_t(lines[size_t(picked.folded)])];
        t.open = !t.open;
    }
    const int hit = picked.clicked >= 0 ? picked.clicked : picked.rightClicked;
    if (hit >= 0) {
        const int i = lines[size_t(hit)];
        const bool keep = ui.ctrl() || ui.shift() || (picked.rightClicked >= 0 && things[size_t(i)].selected);
        if (ui.shift() && now >= 0) {  // everything from the last one to this one
            for (int k = std::min(now, hit); k <= std::max(now, hit); ++k) things[size_t(lines[size_t(k)])].selected = true;
        } else {
            const bool was = things[size_t(i)].selected;
            if (!keep)
                for (Thing& t : things) t.selected = false;
            things[size_t(i)].selected = !(ui.ctrl() && was);
        }
        current = i;
        name = things[size_t(i)].name;
        say("Selected " + name);
    }
    if (picked.doubleClicked >= 0) say("Double click: the camera would fly to " + things[size_t(lines[size_t(picked.doubleClicked)])].name);
    if (picked.rightClicked >= 0) ui.openPopup("object menu");
    if (ui.beginPopup("object menu")) {
        if (ui.menuItem("Go there", "F", false, "camera")) say("Go there");
        if (ui.menuItem("Copy", "Ctrl+D", false, "copy")) say("Copy");
        ui.menuLine();
        if (ui.menuItem("Delete...", "Del", false, "trash")) ui.openDialog("delete");
        ui.endPopup();
    }
    ui.row({0, 50});
    ui.label(std::to_string(chosen) + " of " + std::to_string(things.size()) + " selected", "soft");
    if (ui.button("Groups")) {
        const bool open = !things[0].open;
        for (Thing& t : things)
            if (t.parent < 0) t.open = open;
    }
    ui.tip("Opens or closes all groups");
    ui.endPanel();
}

// -----------------------------------------------------------------------------
// shelf: the pages at the bottom
// -----------------------------------------------------------------------------
void Page::shelf(const UiRect& r) {
    ui.place({r.x, r.y, r.w, Ui::TAB});
    ui.tabs("shelf", {"Textures", "Table", "Log", "Letters and icons"}, page);
    const UiRect p{r.x, r.y + Ui::TAB, r.w, r.h - Ui::TAB};
    ui.painter().piece("box", p);
    ui.beginArea("page" + std::to_string(page), p.inset(2), Ui::PAD);
    if (page == 0) {
        ui.flow();
        for (int i = 0; i < int(pictures.size()); ++i) {
            const Picture& t = pictures[size_t(i)];
            if (ui.tile(t.name, t.texture, 40, texture == i)) { texture = i; say("Texture: " + t.name); }
            ui.tip(t.name + "  (" + std::to_string(t.w) + " x " + std::to_string(t.h) + ")");
        }
    } else if (page == 1) {
        std::vector<int> order;
        for (int i = 0; i < int(pictures.size()); ++i) order.push_back(i);
        const auto less = [&](int a, int b) {
            const Picture &p1 = pictures[size_t(a)], &p2 = pictures[size_t(b)];
            if (sortBy == 1 && p1.w != p2.w) return p1.w < p2.w;
            if (sortBy == 2 && p1.h != p2.h) return p1.h < p2.h;
            return p1.name < p2.name;
        };
        std::sort(order.begin(), order.end(), [&](int a, int b) { return backwards ? less(b, a) : less(a, b); });
        const int now = int(std::find(order.begin(), order.end(), texture) - order.begin());
        ui.row({0});
        const UiPicked picked = ui.table("Texture table", ui.areaRest(), {{"Texture", 170}, {"Width", 70}, {"Height", 70}, {"Pixels", 80}},
                                         int(order.size()), now, sortBy, backwards, [&](int row, int column) {
            const Picture& t = pictures[size_t(order[size_t(row)])];
            return column == 0 ? t.name : std::to_string(column == 1 ? t.w : column == 2 ? t.h : t.w * t.h);
        });
        if (picked.clicked >= 0) { texture = order[size_t(picked.clicked)]; say("Texture: " + pictures[size_t(texture)].name); }
    } else if (page == 2) {
        ui.row({0});
        ui.list("Log list", ui.areaRest(), int(log.size()), int(log.size()) - 1, [&](int i) {
            UiRow row;
            row.text = log[size_t(i)];
            row.note = std::to_string(i + 1);
            return row;
        });
    } else {
        ui.row({0});
        ui.paragraph("ABCDEFGHIJKLMNOPQRSTUVWXYZ  abcdefghijklmnopqrstuvwxyz  0123456789  ÅÄÖÆØÉÜ åäöæøéèêüñ  !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~", "text");
        ui.row({0});
        ui.label("The quick brown fox jumps over the lazy dog", "text", true);
        ui.flow();
        for (const char* icon : {"select", "move", "size", "rotate", "nodes", "cut", "box", "entity", "paint", "text", "decal", "new", "open", "save",
                                 "undo", "redo", "play", "t_crate", "t_door", "t_button", "t_light", "t_man", "t_item", "t_wall", "t_sound", "t_player",
                                 "globe", "camera", "mascot", "warn", "copy", "trash", "find", "tick", "x", "plus", "minus", "down", "right"}) {
            const UiRect at = ui.next(18, 18);
            ui.painter().icon(icon, at.x + 1, at.y + 1);
        }
    }
    ui.endArea();
}

// -----------------------------------------------------------------------------
// dialogs: the windows that have to be answered
// -----------------------------------------------------------------------------
void Page::dialogs() {
    if (ui.beginDialog("delete", "Delete", 220)) {
        ui.row({24, 0});
        const UiRect icon = ui.next(16, 24);
        ui.painter().icon("warn", icon.x + 2, icon.y + 2);
        ui.label("Really delete " + name + "?", "text", true);
        ui.row({0});
        ui.paragraph("Enter takes the orange button, and Escape closes the window.");
        ui.row(2);
        if (ui.button("Keep it")) ui.closeDialog();
        if (ui.button("Delete it", "", UiLook::Main)) { ui.closeDialog(); say("Deleted (not really)"); }
        ui.endDialog();
    }
    if (ui.beginDialog("about", "About this page", 260)) {
        ui.paragraph("This is the new interface of Rustworks. Everything you see comes from the pictures in "
                     "assets/ui. Repaint them, press F5, and look at the result.\n\nTab and Shift+Tab go from control to control, "
                     "the arrows change values, and Enter or space presses a button.");
        ui.space(4);
        if (ui.button("All right", "", UiLook::Main)) ui.closeDialog();
        ui.endDialog();
    }
    if (ui.beginDialog("quit", "Quit", 200)) {
        ui.paragraph("Close the test page?");
        ui.row(2);
        if (ui.button("Stay")) ui.closeDialog();
        if (ui.button("Quit##dialog", "", UiLook::Main)) quit = true;
        ui.endDialog();
    }
}

// -----------------------------------------------------------------------------
// frame: the whole page
//
// How: cut the window into rectangles, from the outside to the inside. Between them
// are gaps of 6, and those are the splitters.
//
// In a small window the panels get narrower than you made them. leftWidth and the
// others still keep what you wanted, and only change when you drag a splitter. So
// everything is as before once the window is big again.
// -----------------------------------------------------------------------------
void Page::frame(float dt, float fps) {
    loading = loading + dt * 0.1f > 1 ? 0 : loading + dt * 0.1f;
    const int w = ui.width(), h = ui.height();
    for (int y = 0; y < h; y += 16)
        for (int x = 0; x < w; x += 16) ui.painter().piece("ground", {x, y, 16, 16});
    menus();
    toolbar({4, 19, w - 8, Ui::KEY + 4});
    int left = 4, right = w - 4, bottom = h - 18;
    const int top = 23 + Ui::KEY + 3;
    const auto fit = [](int wanted, int lo, int hi) { return std::max(lo, std::min(wanted, std::max(lo, hi))); };
    if (showBottom) {
        int now = fit(bottomHeight, 70, (bottom - top) / 2);
        if (ui.splitter("bottom splitter", {left, bottom - now - 6, right - left, 6}, false, now, 70, (bottom - top) / 2, true)) bottomHeight = now;
        shelf({left, bottom - now, right - left, now});
        bottom -= now + 6;
    }
    if (showLeft) {
        int now = fit(leftWidth, 140, w / 3);
        if (ui.splitter("left splitter", {left + now, top, 6, bottom - top}, true, now, 140, w / 3)) leftWidth = now;
        buttonsPanel({left, top, now, bottom - top});
        left += now + 6;
    }
    if (showRight) {
        int now = fit(rightWidth, 140, w / 3);
        if (ui.splitter("right splitter", {right - now - 6, top, 6, bottom - top}, true, now, 140, w / 3, true)) rightWidth = now;
        objectsPanel({right - now, top, now, bottom - top});
        right -= now + 6;
    }
    settingsPanel({left, top, right - left, bottom - top});
    dialogs();

    ui.painter().piece("status", {0, h - 15, w, 15});
    char s[96];
    std::snprintf(s, sizeof s, "mouse %d %d    pixels x %d    %.0f fps", ui.mouseX(), ui.mouseY(), ui.scale(), double(fps));
    const int width = ui.skin().textWidth(s);
    ui.painter().text(w - width - 8, h - 13, s, ui.skin().color("soft"));
    ui.painter().textCut(8, h - 13, w - width - 30, status, ui.skin().color("text"));

    if (ui.shortcut(GLFW_MOD_CONTROL, GLFW_KEY_N)) say("Key: Ctrl+N");
    if (ui.shortcut(GLFW_MOD_CONTROL, GLFW_KEY_O)) say("Key: Ctrl+O");
    if (ui.shortcut(GLFW_MOD_CONTROL, GLFW_KEY_S)) say("Key: Ctrl+S");
    if (ui.shortcut(GLFW_MOD_CONTROL, GLFW_KEY_Z)) say("Key: Ctrl+Z");
    if (ui.shortcut(0, GLFW_KEY_DELETE)) ui.openDialog("delete");
    if (ui.shortcut(0, GLFW_KEY_F5)) {
        std::string error;
        say(ui.reloadSkin(error) ? "The pictures of assets/ui were read again." : error);
    }
}

// -----------------------------------------------------------------------------
// print: writes all values into the terminal, for test scripts
// -----------------------------------------------------------------------------
void Page::print() const {
    std::string line = note;
    std::replace(line.begin(), line.end(), '\n', '|');
    int chosen = 0;
    for (const Thing& t : things) chosen += t.selected;
    std::printf("status=[%s] presses=%d moving=%d locked=%d snap=%d side=%d amount=%d volume=%g bright=%g grid=%d\n", status.c_str(), presses,
                moving, locked, snap, side, amount, double(volume), double(brightness), grid);
    std::printf("  name=[%s] search=[%s] pos=%g,%g,%g size=%g kind=%d target=%d lamp=%d,%d,%d tool=%d page=%d map=%d/%d texture=%d sort=%d%s\n",
                name.c_str(), search.c_str(), double(pos[0]), double(pos[1]), double(pos[2]), double(size[0]), kind, target, lamp[0], lamp[1],
                lamp[2], tool, page, map, int(maps.size()), texture, sortBy, backwards ? "-" : "+");
    std::printf("  selected=%d current=%s left=%d%s right=%s bottom=%d scale=%d typing=%d popup=%d note=[%s]\n", chosen,
                things[size_t(current)].name.c_str(), leftWidth, showLeft ? "" : "(off)", showRight ? "on" : "off", bottomHeight, ui.scale(),
                ui.typing(), ui.popupOpen(), line.c_str());
    std::fflush(stdout);
}

// -----------------------------------------------------------------------------
// Script: plays the person, for tests
//
// Why the steps: a click is "go there", "press" and "let go", each in a frame of its
// own, just as with a real hand. So every command is taken apart into steps, and
// each frame does one of them.
// -----------------------------------------------------------------------------
class Script {
public:
    Script(const std::string& text, GLFWwindow* window, Ui& ui, std::unique_ptr<Page>& page) : window(window), ui(ui), page(page) {
        std::istringstream in(text);
        std::string c;
        while (std::getline(in, c, ';')) {
            const size_t a = c.find_first_not_of(' ');
            if (a != std::string::npos) commands.push_back(c.substr(a, c.find_last_not_of(' ') - a + 1));
        }
    }
    bool frame(std::string& shot);

private:
    GLFWwindow* window;
    Ui& ui;
    std::unique_ptr<Page>& page;
    std::deque<std::string> commands;
    std::deque<std::function<void()>> steps;
    int wait = 3;  // the first frames only get to know the sizes
    bool where(const std::string& text, int& x, int& y) const;
    void moveTo(int x, int y) { ui.onMouseMove((x + 0.5) * ui.scale(), (y + 0.5) * ui.scale()); }
    void key(std::string name);
};

// -----------------------------------------------------------------------------
// where: "X Y", or the middle of the control with this text
// -----------------------------------------------------------------------------
bool Script::where(const std::string& text, int& x, int& y) const {
    char rest;
    if (std::sscanf(text.c_str(), "%d %d %c", &x, &y, &rest) == 2) return true;
    UiRect r;
    if (!ui.find(text, r)) {
        std::printf("script: there's no \"%s\" on the page\n", text.c_str());
        return false;
    }
    x = r.x + r.w / 2;
    y = r.y + r.h / 2;
    return true;
}

// -----------------------------------------------------------------------------
// key: presses a key like "enter", "f5" or "ctrl+shift+z"
// -----------------------------------------------------------------------------
void Script::key(std::string name) {
    int mods = 0;
    for (size_t plus; (plus = name.find('+')) != std::string::npos; name.erase(0, plus + 1)) {
        const std::string m = name.substr(0, plus);
        mods |= m == "ctrl" ? GLFW_MOD_CONTROL : m == "shift" ? GLFW_MOD_SHIFT : m == "alt" ? GLFW_MOD_ALT : 0;
    }
    static const std::pair<const char*, int> KEYS[] = {
        {"enter", GLFW_KEY_ENTER}, {"esc", GLFW_KEY_ESCAPE}, {"tab", GLFW_KEY_TAB}, {"space", GLFW_KEY_SPACE}, {"up", GLFW_KEY_UP},
        {"down", GLFW_KEY_DOWN}, {"left", GLFW_KEY_LEFT}, {"right", GLFW_KEY_RIGHT}, {"home", GLFW_KEY_HOME}, {"end", GLFW_KEY_END},
        {"backspace", GLFW_KEY_BACKSPACE}, {"delete", GLFW_KEY_DELETE}, {"pageup", GLFW_KEY_PAGE_UP}, {"pagedown", GLFW_KEY_PAGE_DOWN},
        {"f5", GLFW_KEY_F5}};
    int code = name.size() == 1 ? std::toupper(static_cast<unsigned char>(name[0])) : 0;
    for (const auto& k : KEYS)
        if (name == k.first) code = k.second;
    if (code) ui.onKey(code, GLFW_PRESS, mods);
    else std::printf("script: unknown key %s\n", name.c_str());
}

// -----------------------------------------------------------------------------
// frame: does the next step. False = the script is over
// -----------------------------------------------------------------------------
bool Script::frame(std::string& shot) {
    if (wait > 0) { --wait; return true; }
    if (!steps.empty()) {
        steps.front()();
        steps.pop_front();
        return true;
    }
    if (commands.empty()) return false;
    const std::string c = commands.front();
    commands.pop_front();
    const size_t space = c.find(' ');
    const std::string op = c.substr(0, space);
    std::string rest = space == std::string::npos ? "" : c.substr(space + 1);
    const auto button = [this](int b, bool down) { steps.push_back([this, b, down] { ui.onMouseButton(b, down); }); };
    int x = 0, y = 0;
    if (op == "quit") return false;
    if (op == "wait") wait = std::atoi(rest.c_str());
    else if (op == "move") { if (where(rest, x, y)) moveTo(x, y); }
    else if (op == "click" || op == "rclick" || op == "dclick") {
        if (!where(rest, x, y)) return true;
        moveTo(x, y);
        for (int i = 0; i < (op == "dclick" ? 2 : 1); ++i) {
            button(op == "rclick" ? 1 : 0, true);
            button(op == "rclick" ? 1 : 0, false);
        }
    } else if (op == "drag") {
        int dx = 0, dy = 0, used = 0;
        std::sscanf(rest.c_str(), "%d %d %n", &dx, &dy, &used);
        if (!where(rest.substr(size_t(used)), x, y)) return true;
        moveTo(x, y);
        button(0, true);
        for (int i = 1; i <= 4; ++i) steps.push_back([=] { moveTo(x + dx * i / 4, y + dy * i / 4); });
        button(0, false);
    } else if (op == "type") {
        for (size_t i = 0; i < rest.size();) ui.onLetter(uiNextLetter(rest, i));
    } else if (op == "key") key(rest);
    else if (op == "scroll") ui.onScroll(std::atof(rest.c_str()));
    else if (op == "scale") ui.setScale(std::atoi(rest.c_str()));
    else if (op == "screen" || op == "window") {
        int w = 0, h = 0;
        std::sscanf(rest.c_str(), "%d %d", &w, &h);
        if (op == "screen") ui.setTestScreen(w, h);
        else if (rest == "max") glfwMaximizeWindow(window);
        else if (rest == "back") glfwRestoreWindow(window);
        else if (w > 0 && h > 0) glfwSetWindowSize(window, w, h);
        wait = 20;  // it takes a moment until it has been noticed
    }
    else if (op == "shot") shot = rest;
    else if (op == "print") page->print();
    else std::printf("script: unknown command %s\n", op.c_str());
    if (op != "wait") wait = std::max(wait, 1);
    return true;
}
}  // namespace

// -----------------------------------------------------------------------------
// runUiTestPage: the test page's own main loop
//
// Why its own: nothing of the game is needed here, no level and no sound. So it
// starts at once, and nothing in the game or in the old editor can be affected.
// -----------------------------------------------------------------------------
int runUiTestPage(GLFWwindow* window, Renderer& renderer, const std::string& script) {
    Ui ui;
    std::string error;
    if (!ui.init(renderer, window, error)) {
        std::fprintf(stderr, "Fatal: %s\n", error.c_str());
        renderer.shutdown();
        return 1;
    }
    {
        const std::vector<Picture> pictures = loadPictures(renderer);
        auto page = std::make_unique<Page>(ui, pictures);
        Script robot(script, window, ui, page);
        const bool scripted = !script.empty();
        glfwSetWindowTitle(window, "Rustworks  -  test page of the user interface");
        glfwSetWindowUserPointer(window, &ui);
        if (!scripted) {
            static const auto to = [](GLFWwindow* w) { return static_cast<Ui*>(glfwGetWindowUserPointer(w)); };
            glfwSetKeyCallback(window, [](GLFWwindow* w, int key, int, int action, int mods) { to(w)->onKey(key, action, mods); });
            glfwSetCharCallback(window, [](GLFWwindow* w, unsigned letter) { to(w)->onLetter(letter); });
            glfwSetMouseButtonCallback(window, [](GLFWwindow* w, int b, int action, int) { to(w)->onMouseButton(b, action == GLFW_PRESS); });
            glfwSetScrollCallback(window, [](GLFWwindow* w, double, double y) { to(w)->onScroll(y); });
            glfwSetWindowFocusCallback(window, [](GLFWwindow* w, int on) { if (!on) to(w)->onFocusLost(); });
        } else {
            glfwSetKeyCallback(window, nullptr);
            glfwSetCharCallback(window, nullptr);
            glfwSetMouseButtonCallback(window, nullptr);
            glfwSetScrollCallback(window, nullptr);
            glfwSetWindowFocusCallback(window, nullptr);
        }
        auto last = std::chrono::steady_clock::now();
        float fps = 60;
        int limitScale = 0;
        while (!page->quit && !glfwWindowShouldClose(window)) {
            glfwPollEvents();
            const auto now = std::chrono::steady_clock::now();
            float dt = std::min(0.1f, std::chrono::duration<float>(now - last).count());
            last = now;
            if (dt > 0) fps += (1 / dt - fps) * 0.05f;
            std::string shot;
            if (scripted) {
                dt = 1.0f / 60.0f;
                if (!robot.frame(shot)) break;
            } else {
                // The window and the picture can have different sizes (Retina displays).
                double x, y;
                int ww = 1, wh = 1;
                glfwGetCursorPos(window, &x, &y);
                glfwGetWindowSize(window, &ww, &wh);
                ui.onMouseMove(x * renderer.width() / std::max(1, ww), y * renderer.height() / std::max(1, wh));
            }
            ui.beginFrame(dt);
            // Below this size, the panels would have no room left between them.
            if (!scripted && ui.screenScale() != limitScale) {
                limitScale = ui.screenScale();
                glfwSetWindowSizeLimits(window, 640 * limitScale, 360 * limitScale, GLFW_DONT_CARE, GLFW_DONT_CARE);
            }
            page->frame(dt, fps);
            ui.endFrame();
            if (page->reset) page = std::make_unique<Page>(ui, pictures);
            if (renderer.beginFrame(nullptr)) {
                ui.draw();
                renderer.endFrame(shot);
            }
        }
    }
    ui.shutdown();
    renderer.shutdown();
    return 0;
}
