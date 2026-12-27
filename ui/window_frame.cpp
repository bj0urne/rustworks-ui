// =============================================================================
//  window_frame.cpp — a window without the system's title bar (see window_frame.h)
// =============================================================================
#include "window_frame.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define GLFW_EXPOSE_NATIVE_WIN32
#include <windows.h>
#include <windowsx.h>

#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <memory>
#include <vector>

namespace windowframe {
namespace {
// What we know about each window
struct Frame {
    HWND hwnd = nullptr;
    WNDPROC before = nullptr;  // who got the window's messages before us (GLFW)
    UiRect bar, buttons[4];    // [0] isn't used, the others are in the order of Button
    UiRect ours;               // the part of the bar that has our own controls in it
    bool menu = false;
    Button held = Button::None;
};
std::vector<std::unique_ptr<Frame>> frames;
void (*drawHeld)() = nullptr;     // draws while the window is held
const UINT_PTR HELD_TIMER = 7001;  // the clock that calls it

// -----------------------------------------------------------------------------
// frameOf: what we know about this window (null: it isn't one of ours)
// -----------------------------------------------------------------------------
Frame* frameOf(HWND h) {
    for (const auto& f : frames)
        if (f->hwnd == h) return f.get();
    return nullptr;
}
Frame* frameOf(GLFWwindow* window) { return frameOf(glfwGetWin32Window(window)); }

// -----------------------------------------------------------------------------
// frameSize: how thick the invisible edge is where the window can be made bigger
// -----------------------------------------------------------------------------
int frameSize(HWND hwnd) {
    const UINT dpi = GetDpiForWindow(hwnd);
    return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

// -----------------------------------------------------------------------------
// buttonAt: which button is at this point of the screen?
// -----------------------------------------------------------------------------
Button buttonAt(const Frame& f, POINT p) {
    ScreenToClient(f.hwnd, &p);
    for (int i = 1; i < 4; ++i)
        if (f.buttons[i].contains(p.x, p.y)) return Button(i);
    return Button::None;
}

// -----------------------------------------------------------------------------
// hitTest: Windows asks what's at this point of the screen
//
// Why: that's how it knows what a click there should do. If we say "title bar", it
// moves the window. If we say "maximize button", Windows 11 shows its little menu with
// places for the window when the mouse rests there.
//
// The top edge is ours too now, because it lies inside of our bar. The other edges are
// still outside, and Windows finds them itself.
// -----------------------------------------------------------------------------
LRESULT hitTest(const Frame& f, WPARAM w, LPARAM l) {
    const HWND h = f.hwnd;
    const LRESULT normal = DefWindowProcW(h, WM_NCHITTEST, w, l);
    if (normal != HTCLIENT && normal != HTCAPTION) return normal;
    POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    const Button b = buttonAt(f, p);
    ScreenToClient(h, &p);
    if (!IsZoomed(h) && p.y >= 0 && p.y < frameSize(h) / 2) return HTTOP;
    if (b == Button::Minimize) return HTMINBUTTON;
    if (b == Button::Maximize) return HTMAXBUTTON;
    if (b == Button::Close) return HTCLOSE;
    return !f.menu && f.bar.contains(p.x, p.y) && !f.ours.contains(p.x, p.y) ? HTCAPTION : HTCLIENT;
}

// -----------------------------------------------------------------------------
// messages: gets everything that Windows tells the window, before GLFW does
//
// How:
// - WM_NCCALCSIZE asks how much of the window is ours. We say: also the title bar. A
//   maximized window is a bit bigger than the screen, so there the top is left out.
// - Our buttons do something when the mouse is let go over the same one, as everywhere.
//   Until then we "capture" the mouse, so that we hear about it wherever that is.
// - Over our bar, GLFW should show our own pointer. It only does so if it believes that
//   the mouse is inside of the window.
// - While the window is held by its edge or its bar, a clock lets us draw (see whileHeld).
// Everything else goes on to GLFW.
// -----------------------------------------------------------------------------
LRESULT CALLBACK messages(HWND h, UINT m, WPARAM w, LPARAM l) {
    Frame& f = *frameOf(h);
    switch (m) {
        case WM_NCCALCSIZE:
            if (w) {
                RECT& r = reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0];
                const LONG top = r.top;
                const LRESULT result = DefWindowProcW(h, m, w, l);
                r.top = top + (IsZoomed(h) ? frameSize(h) : 0);
                return result;
            }
            break;
        case WM_NCHITTEST:
            return hitTest(f, w, l);
        case WM_SETCURSOR: {
            const int hit = LOWORD(l);
            if (hit == HTCAPTION || hit == HTMINBUTTON || hit == HTMAXBUTTON || hit == HTCLOSE)
                return CallWindowProcW(f.before, h, m, w, MAKELPARAM(HTCLIENT, HIWORD(l)));
            break;
        }
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
            if (w == HTMINBUTTON || w == HTMAXBUTTON || w == HTCLOSE) {
                f.held = w == HTMINBUTTON ? Button::Minimize : w == HTMAXBUTTON ? Button::Maximize : Button::Close;
                SetCapture(h);
                return 0;
            }
            break;
        case WM_LBUTTONUP:
            if (f.held != Button::None) {
                const Button b = f.held;
                f.held = Button::None;
                ReleaseCapture();
                POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
                ClientToScreen(h, &p);
                if (buttonAt(f, p) != b) return 0;
                PostMessageW(h, WM_SYSCOMMAND, b == Button::Close ? SC_CLOSE : b == Button::Minimize ? SC_MINIMIZE : IsZoomed(h) ? SC_RESTORE : SC_MAXIMIZE, 0);
                return 0;
            }
            break;
        case WM_ENTERSIZEMOVE:
            SetTimer(h, HELD_TIMER, 15, nullptr);
            break;
        case WM_EXITSIZEMOVE:
            KillTimer(h, HELD_TIMER);
            break;
        case WM_TIMER:
            if (w != HELD_TIMER) break;
            if (drawHeld) drawHeld();
            return 0;
        case WM_CAPTURECHANGED:
            f.held = Button::None;
            break;
        default: break;
    }
    return CallWindowProcW(f.before, h, m, w, l);
}
}  // namespace

// -----------------------------------------------------------------------------
// install: takes over
//
// The title bar's height would be added to the inside of the window. So the window gets
// smaller by that much, or a test with --size 1600x960 would get another picture.
// -----------------------------------------------------------------------------
void install(GLFWwindow* window) {
    if (frameOf(window)) return;
    frames.push_back(std::make_unique<Frame>());
    Frame& f = *frames.back();
    const HWND hwnd = f.hwnd = glfwGetWin32Window(window);
    RECT inside, now, outside;
    GetClientRect(hwnd, &inside);
    // (messages() may be called before we know who was there before)
    f.before = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC));
    SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&messages));
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    GetClientRect(hwnd, &now);
    GetWindowRect(hwnd, &outside);
    if (!IsZoomed(hwnd))
        SetWindowPos(hwnd, nullptr, 0, 0, outside.right - outside.left, outside.bottom - outside.top - (now.bottom - inside.bottom),
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

bool active(GLFWwindow* window) { return frameOf(window) != nullptr; }

void belongsTo(GLFWwindow* window, GLFWwindow* owner) {
    SetWindowLongPtrW(glfwGetWin32Window(window), GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(glfwGetWin32Window(owner)));
}

void whileHeld(void (*draw)()) { drawHeld = draw; }
void drawNow() {
    if (drawHeld) drawHeld();
}

void place(GLFWwindow* window, const UiRect& bar, const UiRect& minimize, const UiRect& maximize, const UiRect& close, bool menuOpen) {
    Frame* f = frameOf(window);
    if (!f) return;
    f->bar = bar;
    f->buttons[1] = minimize;
    f->buttons[2] = maximize;
    f->buttons[3] = close;
    f->menu = menuOpen;
}

void keepFree(GLFWwindow* window, const UiRect& part) {
    if (Frame* f = frameOf(window)) f->ours = part;
}

// -----------------------------------------------------------------------------
// hovered, pressed, focused, maximized: how the bar should look
//
// The mouse only counts if no other window lies on top of ours there. While a button is
// held down, no other one lights up.
// -----------------------------------------------------------------------------
Button hovered(GLFWwindow* window) {
    const Frame* f = frameOf(window);
    POINT p;
    if (!f || !GetCursorPos(&p) || (f->held == Button::None && WindowFromPoint(p) != f->hwnd)) return Button::None;
    const Button b = buttonAt(*f, p);
    return f->held == Button::None || f->held == b ? b : Button::None;
}

Button pressed(GLFWwindow* window) {
    const Frame* f = frameOf(window);
    return f ? f->held : Button::None;
}
bool focused(GLFWwindow* window) { return GetForegroundWindow() == glfwGetWin32Window(window); }
bool maximized(GLFWwindow* window) { return IsZoomed(glfwGetWin32Window(window)) != 0; }
}  // namespace windowframe

#else
namespace windowframe {
void install(GLFWwindow*) {}
bool active(GLFWwindow*) { return false; }
void belongsTo(GLFWwindow*, GLFWwindow*) {}
void whileHeld(void (*)()) {}
void drawNow() {}
void place(GLFWwindow*, const UiRect&, const UiRect&, const UiRect&, const UiRect&, bool) {}
void keepFree(GLFWwindow*, const UiRect&) {}
Button hovered(GLFWwindow*) { return Button::None; }
Button pressed(GLFWwindow*) { return Button::None; }
bool focused(GLFWwindow*) { return true; }
bool maximized(GLFWwindow*) { return false; }
}  // namespace windowframe
#endif
