// =============================================================================
//  testpage.h — a page with every control of our user interface on it
// =============================================================================
//
//      rustworks --ui-test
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

#include "engine/renderer.h"

#include <string>

// Shows the page until the window is closed. Returns the program's exit code.
int runUiTestPage(GLFWwindow* window, Renderer& renderer, const std::string& script);
