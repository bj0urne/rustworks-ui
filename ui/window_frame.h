// =============================================================================
//  window_frame.h — a window without the system's title bar, so we can draw our own
// =============================================================================
//  Windows keeps doing all that a window needs: moving it, snapping it to the sides of
//  the screen, making it bigger at its edges, the double click that maximizes it, and
//  the animations. We only tell it where our bar and our buttons are, and draw them.
//
//  Every window that we take over has a bar of its own, so all functions want to know which
//  one you mean.
//
//  On other systems nothing changes: active() is false there, and the window keeps the
//  title bar that it has.
// =============================================================================
#pragma once

#include "skin.h"

struct GLFWwindow;

namespace windowframe {
enum class Button { None, Minimize, Maximize, Close };

// Takes the system's title bar away. What's inside of the window keeps its size.
void install(GLFWwindow* window);
bool active(GLFWwindow* window);

// Makes a window belong to another one: it always stays in front of it, and goes away and
// comes back together with it.
void belongsTo(GLFWwindow* window, GLFWwindow* owner);

// Every frame: where the bar and its buttons are, in real pixels. While a menu is open,
// a click on the bar only closes the menu.
void place(GLFWwindow* window, const UiRect& bar, const UiRect& minimize, const UiRect& maximize, const UiRect& close, bool menuOpen);

// A part of the bar with controls of our own in it, such as menus. Windows leaves the mouse
// to us there, so the window can't be dragged by it.
void keepFree(GLFWwindow* window, const UiRect& part);

// While the window is held by its edge or its bar, the program stands still. Then this is
// called about 60 times per second, so that it can go on drawing.
void whileHeld(void (*draw)());
void drawNow();  // calls it, if there is one

Button hovered(GLFWwindow* window);  // the button below the mouse
Button pressed(GLFWwindow* window);  // the one that's held down right now
bool focused(GLFWwindow* window);    // is this the window that you're working in?
bool maximized(GLFWwindow* window);
}  // namespace windowframe
