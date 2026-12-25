#include "GameWindow.hpp"

#include "Util/Logger.hpp"

#include <SDL.h>

void GameWindow::PrepareDpi() {
    // Windows: per-monitor DPI aware, so the window isn't drawn small and then
    // blurred up by the system. (Other systems ignore the hint.)
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
}

GameWindow::GameWindow(SDL_Window* window, int virtualWidth, int virtualHeight)
    : m_Window(window), m_VirtualWidth(virtualWidth), m_VirtualHeight(virtualHeight) {
    if (m_Window) SDL_SetWindowResizable(m_Window, SDL_TRUE);
}

void GameWindow::SetSize(int width, int height) {
    if (!m_Window) return;
    if (width <= 0 || height <= 0) {
        SDL_Rect usable{0, 0, m_VirtualWidth, m_VirtualHeight};
        int top = 0, left = 0, bottom = 0, right = 0;
        SDL_GetWindowBordersSize(m_Window, &top, &left, &bottom, &right);   // 0s where it can't say
        const int display = SDL_GetWindowDisplayIndex(m_Window);
        if (display < 0 || SDL_GetDisplayUsableBounds(display, &usable) != 0)
            usable = SDL_Rect{0, 0, m_VirtualWidth, m_VirtualHeight};
        const int scale =
            PresentRect::WholeScale(usable.w - left - right, usable.h - top - bottom, m_VirtualWidth, m_VirtualHeight);
        width = m_VirtualWidth * scale;
        height = m_VirtualHeight * scale;
    }
    SDL_SetWindowSize(m_Window, width, height);
    SDL_SetWindowPosition(m_Window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

void GameWindow::SetFullscreen(bool on) {
    if (!m_Window || on == IsFullscreen()) return;
    if (SDL_SetWindowFullscreen(m_Window, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0)
        LOG_WARN("GameWindow: could not {} fullscreen: {}", on ? "go" : "leave", SDL_GetError());
}

bool GameWindow::IsFullscreen() const {
    return m_Window && (SDL_GetWindowFlags(m_Window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
}

bool GameWindow::SetVsync(bool on) {
    m_VsyncAsked = on ? 1 : 0;
    if (!on) {
        SDL_GL_SetSwapInterval(0);
        return m_Vsync = false;
    }
    if (SDL_GL_SetSwapInterval(1) == 0 || SDL_GL_SetSwapInterval(-1) == 0) return m_Vsync = true;
    SDL_GL_SetSwapInterval(0);
    LOG_WARN("GameWindow: vsync isn't available ({}); waiting out each frame instead", SDL_GetError());
    return m_Vsync = false;
}

void GameWindow::DrawableSize(int& width, int& height) const {
    width = m_VirtualWidth;
    height = m_VirtualHeight;
    if (m_Window) SDL_GL_GetDrawableSize(m_Window, &width, &height);
}

bool GameWindow::RestoredSize(int& width, int& height) const {
    if (!m_Window) return false;
    const Uint32 flags = SDL_GetWindowFlags(m_Window);
    if (flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))
        return false;
    SDL_GetWindowSize(m_Window, &width, &height);
    return width > 0 && height > 0;
}

void GameWindow::Apply(const DisplaySettings& display) {
    SetFullscreen(display.fullscreen);
    if (m_VsyncAsked != (display.vsync ? 1 : 0)) SetVsync(display.vsync);
}
