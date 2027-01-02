#pragma once
// The game's window and its display settings (SDL; PTSD makes the window,
// this changes it afterwards, so PTSD needs no change). main uses it: a
// resizable window, sized from DisplaySettings or --window, fullscreen on the
// desktop's resolution, vsync, and the size the player left it at.
#include "GameSettings.hpp"

struct SDL_Window;

class GameWindow {
public:
    // Before PTSD makes the window: a crisp window on a scaled (high DPI) screen.
    static void PrepareDpi();

    explicit GameWindow(SDL_Window* window, int virtualWidth, int virtualHeight);

    // Resizable; then `width` x `height`, or with 0 the largest whole multiple
    // of the virtual screen that fits on the window's screen; centred.
    void SetSize(int width, int height);
    void SetFullscreen(bool on);
    bool IsFullscreen() const;
    // Windows gives an OpenGL window exactly as large as the screen the screen itself ("exclusive"),
    // and showing a frame then takes up to two seconds, at the switch and now and then after it; keys
    // tapped meanwhile are lost. A window a row taller (above the screen, where nobody sees it) stays an
    // ordinary one. Each frame, since SDL makes it exact again when it comes back from being minimised.
    void KeepOffExclusive();
    // Swap interval 1, else adaptive (-1); false if neither works (then main
    // waits out each 1/60 s itself). Off: swap interval 0, false.
    bool SetVsync(bool on);
    bool VsyncActive() const { return m_Vsync; }
    // The size to draw at, in pixels (the part on the screen, when fullscreen).
    void DrawableSize(int& width, int& height) const;
    // The window's size as settings.json keeps it; false while fullscreen or
    // maximised (that size isn't one to come back to).
    bool RestoredSize(int& width, int& height) const;
    // Fullscreen and vsync as `display` says, where they changed (the scale is
    // read every frame, the size only at the start).
    void Apply(const DisplaySettings& display);

private:
    SDL_Window* m_Window;
    int m_VirtualWidth, m_VirtualHeight;
    bool m_Vsync = false;
    int m_VsyncAsked = -1;   // -1: never set, else 0 or 1
};
