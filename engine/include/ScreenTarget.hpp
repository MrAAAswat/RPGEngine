#pragma once
// The virtual screen: the 1280x720 picture the game draws, whatever the
// window's size. Each frame main calls Begin (where to draw, cleared), lets App
// draw and ColorGradePass grade there, reads screenshots from it (Read), then
// Present: the picture scaled into the window (PresentRect) with black bars.
// So play-script dumps are 1280x720 and the same at any window size.
//
// Where it is drawn: while the window is at least 1280x720, in its bottom left
// corner of the window's own back buffer, exactly as the game drew before
// there was a virtual screen (drawing into a framebuffer object rounds a few
// edges and colours differently on some drivers, and dumps must stay the same);
// Present then copies it out and scales it, or leaves it where it is when the
// window is exactly 1280x720. In a smaller window it is drawn into a 1280x720
// framebuffer object (depth bits as the window's) instead. If that can't be
// made (logged once), the game draws into the window as it always did. Needs GL.
#include "PresentRect.hpp"

#include <vector>

class ScreenTarget {
public:
    ScreenTarget(int width, int height) : m_Width(width), m_Height(height) {}
    ~ScreenTarget();
    ScreenTarget(const ScreenTarget&) = delete;
    ScreenTarget& operator=(const ScreenTarget&) = delete;

    int Width() const { return m_Width; }
    int Height() const { return m_Height; }

    // Before App draws, with the window's size in pixels (SDL_GL_GetDrawableSize):
    // the place to draw bound, its viewport set, cleared.
    void Begin(int windowWidth, int windowHeight);
    // The frame drawn (RGBA, bottom row first), for screenshots.
    void Read(std::vector<unsigned char>& rgba) const;
    // Into the window's back buffer, which is left bound; black around the picture.
    void Present(int windowWidth, int windowHeight, ScaleMode mode);
    // Where the last Present put the picture.
    const PresentRect& LastRect() const { return m_Last; }
    // Whether this frame is drawn in a framebuffer object (a window smaller than the picture).
    bool InFramebuffer() const { return m_InFramebuffer; }

private:
    bool Init();
    int m_Width, m_Height;
    bool m_Tried = false, m_Ready = false, m_InFramebuffer = false;
    unsigned int m_Framebuffer = 0, m_Color = 0, m_Depth = 0;
    PresentRect m_Last;
};
