// =============================================================================
//  testpage.h — a page with every control of the interface on it
// =============================================================================
//
//  The program rustworks_ui_demo shows it (examples/demo.cpp), and any other program can too.
//
//  Nothing on it does any harm: it's there to click around, and to see at once what
//  a repainted button looks like (F5 reads the pictures again).
//
//  With --script, it's worked by a script instead of a person. Commands, separated
//  by semicolons (WHERE is "X Y" in big pixels, or the text on a control):
//
//      move WHERE   click WHERE   rclick WHERE   dclick WHERE
//      drag DX DY WHERE           press there, move by that much, let go
//      type TEXT    key NAME      for example "key ctrl+a" or "key shift+tab"
//      scroll N     scale N       wait FRAMES
//      window W H, window max, window back      (the size of the window)
//      screen W H                               (act as if the screen had this size)
//      shot FILE    print         save a picture, or write down all values
//      quit
// =============================================================================
#pragma once

#include "canvas.h"

#include <functional>
#include <string>

// UiShow: puts one picture on the screen. It gets everything ready, calls `draw`, and shows
// the result. If `shot` isn't empty, it also saves the picture there, as a PNG.
using UiShow = std::function<void(const std::function<void()>& draw, const std::string& shot)>;

// Shows the page until the window is closed. Returns the program's exit code. It uses the
// PNG files in `pictureFolder` as examples of textures.
int runUiTestPage(GLFWwindow* window, UiCanvas& canvas, const std::string& script, const std::string& pictureFolder, const UiShow& show);
