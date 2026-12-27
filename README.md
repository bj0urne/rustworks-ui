# Rustworks UI

A standalone GUI library with the look of 90s software, for any program written in C++17.
Pixel-art windows, buttons, lists, trees, tables, menus, tabs, dialogs, sliders, color pickers
and text fields, ready to use.

![The page with every control](demo.png)

It's an "immediate mode" interface: the program says every frame what is there, and gets the
answer right away. There are no button objects to keep track of:

```cpp
if (ui.button("Save")) save();
```

- **It stands on its own.** It needs GLFW (for the window, the mouse and the keyboard, and
  downloaded automatically if it isn't installed) and nothing else.
- **It draws with whatever you have.** OpenGL is included. For Vulkan, Direct3D or a game
  engine, write a small class with six functions.
- **Its looks are pictures.** Repaint them in any paint program.

It began as the interface of the Rustworks Editor, a level editor for a small 3D engine, and is
still used there.

## Trying it

You need a C++17 compiler and CMake 3.24+. From this folder:

```bash
cmake -S . -B build
```

```bash
cmake --build build --config Release --parallel
```

This makes two programs, in `build/Release/` on Windows and in `build/` elsewhere:

- `rustworks_ui_demo` shows every control there is
- `rustworks_ui_hello` is the smallest useful program ([its code](examples/hello.cpp))

## Using it in your program

Put this repository in a folder of your program, for example `libs/rustworks-ui`, and add to
your CMakeLists.txt:

```cmake
add_subdirectory(libs/rustworks-ui)
target_link_libraries(myprogram PRIVATE rustworks_ui_opengl)
```

Then:

```cpp
#include "ui/gl_canvas.h"
#include "ui/ui.h"

UiGlCanvas canvas;                    // after glfwMakeContextCurrent(window)
Ui ui;
std::string error;
ui.init(canvas, window, error);
ui.listen();                          // the mouse and the keyboard

// every frame:
ui.beginFrame(seconds);               // since the last one
ui.beginPanel("Lamp", {10, 10, 160, 200});
ui.row({60, 0});                      // two columns: 60 wide, and the rest
ui.label("Brightness");
ui.slider("brightness", value, 0, 100);
ui.endPanel();
ui.endFrame();
canvas.clear(window);
ui.draw();
glfwSwapBuffers(window);
```

### With graphics of your own

Link with `rustworks_ui` instead, and write a class that inherits from `UiCanvas`. The six
functions make a texture, change one, get ready, draw triangles, and tell the width and
height of the window. [`ui/canvas.h`](ui/canvas.h) explains them, and
[`ui/gl_canvas.cpp`](ui/gl_canvas.cpp) is an example.

## Its looks

Nothing is drawn by code: every button, letter and icon is cut out of the pictures in
`assets/ui/`, and `ui.def` there says where each one is. Repaint them, and press **F5** on
the test page to see your changes. A program that wants a look of its own can have its own
`assets/ui/` in the folder it's started from. If you give your program to others, put that folder beside
it: without one, it looks where this repository was when the program was built.

Sizes are in "big pixels". On a screen with many pixels, one of them is 2 x 2 or 3 x 3 real
ones, always a whole number, so everything stays sharp.

## What it can't do yet

- The font has the letters of Western Europe (Latin-1), in one size, normal and bold. No
  Greek, Cyrillic, Asian letters or emoji.
- Only Windows has the window frame of our own. The rest is meant to work on macOS and Linux
  too, but this version has only been tried on Windows.
- No support for screen readers.

## Files

Every function has a comment above it that says what it does, why it's there and how it works.

| Path | What it is |
|---|---|
| `ui/skin.*` | The pictures of the interface, and drawing with them |
| `ui/ui.*` | Its core: mouse and keys, layout, scrolling, menus and dialogs |
| `ui/controls.cpp`, `lists.cpp`, `textedit.cpp` | Its controls: buttons, numbers and colors; lists, tables, tabs and menus; typing |
| `ui/sketch.*` | Free lines and pictures: for drawings that don't fit the coarse grid of the controls |
| `ui/window_frame.*` | Our own title bar: what Windows has to know about it (other systems keep theirs) |
| `ui/testpage.*` | The page with every control on it, and its test scripts |
| `ui/canvas.h` | What the interface needs from the program around it: six drawing functions |
| `ui/gl_canvas.*` | Those functions, ready-made with OpenGL |
| `ui/png.*` | Reading and writing PNG pictures (no libraries) |
| `examples/hello.cpp` | The smallest program with the interface in it |
| `examples/demo.cpp` | Shows the page with every control |
| `assets/ui/` | What it looks like: letters, icons, buttons (`.png`), and `ui.def`, which says where each one is |

## License

[MIT](LICENSE): use it for anything, also in programs that you sell. Just keep the text of
the license with it. This goes for the code and for the pictures in `assets/ui/`.
