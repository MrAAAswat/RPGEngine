#pragma once
// Draws a ColorGrade over the finished frame: copies the bound framebuffer
// (the virtual screen, ScreenTarget) into a texture and draws it again through
// a grading shader. Call Apply after
// everything is drawn and before the frame is shown (and before a play
// script's screenshot, so dumps show the graded frame). Needs a GL context.
#include "ColorGrade.hpp"

#include <vector>

class ColorGradePass {
public:
    explicit ColorGradePass(const ColorGrade& grade) : m_Grade(grade) {}
    ~ColorGradePass();
    ColorGradePass(const ColorGradePass&) = delete;
    ColorGradePass& operator=(const ColorGradePass&) = delete;

    // Does nothing for mode "none" or if the shader failed to build (logged once).
    void Apply(int width, int height);
    // The last frame as it was before grading (RGBA, bottom row first), for
    // checks that look for colours. False if no graded frame was drawn.
    bool ReadUngraded(std::vector<unsigned char>& rgba, int& width, int& height) const;

private:
    bool Init();
    ColorGrade m_Grade;
    bool m_Tried = false, m_Ready = false, m_Drawn = false;
    unsigned int m_Program = 0, m_Texture = 0, m_Vao = 0;
    int m_TexWidth = 0, m_TexHeight = 0;
};
