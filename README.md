# Rustworks UI

The user interface of the Rustworks Editor: pixel-art windows, buttons, lists, menus,
tabs and text fields, written in C++17. It's an "immediate mode" interface: the program
says every frame what is there, and gets the answer right away:

```cpp
if (ui.button("Save")) save();
```

It makes a library, not a program, and it draws with the
[Rustworks engine](https://github.com/bj0urne/rustworks-engine), so it needs that too.
The [Rustworks game and editor](https://github.com/bj0urne/rustworks-game) uses both.

## Using it

In the CMakeLists.txt of your program:

```cmake
add_subdirectory(libs/rustworks-engine)
add_subdirectory(libs/rustworks-ui)
target_link_libraries(myprogram PRIVATE rustworks_ui)
```

Then `#include "ui/ui.h"` works everywhere in it. `ui/testpage.cpp` is an example with every
control in it. The editor shows that page with `rustworks --ui-test`.

To only check that it compiles, put the engine's folder beside this one, and then:

```bash
cmake -S . -B build
```

```bash
cmake --build build --config Release --parallel
```

## Its looks

Nothing is drawn by code: every button, letter and icon is cut out of the pictures in
`assets/ui/`, and `ui.def` there says where each one is. Repaint them, and press **F5** on
the test page to see your changes. A program that wants a look of its own can have its own
`assets/ui/` in the folder it's started from.

Sizes are in "big pixels". On a screen with many pixels, one of them is 2 x 2 or 3 x 3 real
ones, always a whole number, so everything stays sharp.

## Files

| Path | What it is |
|---|---|
| `ui/skin.*` | Our own user interface: its pictures, and drawing with them |
| `ui/ui.*` | Its core: mouse and keys, layout, scrolling, menus and dialogs |
| `ui/controls.cpp`, `lists.cpp`, `textedit.cpp` | Its controls: buttons, numbers and colors; lists, tables, tabs and menus; typing |
| `ui/sketch.*` | Free lines and pictures: what lies over the 3D view, and the canvas |
| `ui/window_frame.*` | Our own title bar: what Windows has to know about it |
| `ui/testpage.*` | The page with all of them (`--ui-test`), and its test scripts |
| `assets/ui/` | What it looks like: letters, icons, buttons (`.png`), and `ui.def`, which says where each one is |
