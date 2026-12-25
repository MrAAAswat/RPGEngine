#include "ScreenTarget.hpp"

#include "Util/Logger.hpp"
#include "pch.hpp"   // GLEW

ScreenTarget::~ScreenTarget() {
    if (m_Framebuffer) glDeleteFramebuffers(1, &m_Framebuffer);
    if (m_Color) glDeleteTextures(1, &m_Color);
    if (m_Depth) glDeleteRenderbuffers(1, &m_Depth);
}

bool ScreenTarget::Init() {
    // The window's own depth and stencil bits, so depth ties come out as before.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    GLint depthBits = 0, stencilBits = 0;
    glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH, GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE, &depthBits);
    glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_STENCIL, GL_FRAMEBUFFER_ATTACHMENT_STENCIL_SIZE,
                                          &stencilBits);
    bool asked = true;
    while (glGetError() != GL_NO_ERROR) asked = false;
    if (!asked) depthBits = 24;   // a driver that can't say: the usual

    GLint texture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    glGenTextures(1, &m_Color);
    glBindTexture(GL_TEXTURE_2D, m_Color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_Width, m_Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));

    glGenFramebuffers(1, &m_Framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m_Framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_Color, 0);
    if (depthBits > 0) {   // a window without a depth buffer: none here either
        GLenum format = GL_DEPTH_COMPONENT24;
        GLenum attachment = GL_DEPTH_ATTACHMENT;
        if (stencilBits > 0 && depthBits == 24) {
            format = GL_DEPTH24_STENCIL8;
            attachment = GL_DEPTH_STENCIL_ATTACHMENT;
        } else if (depthBits == 16) {
            format = GL_DEPTH_COMPONENT16;
        } else if (depthBits == 32) {
            format = GL_DEPTH_COMPONENT32;
        }
        glGenRenderbuffers(1, &m_Depth);
        glBindRenderbuffer(GL_RENDERBUFFER, m_Depth);
        glRenderbufferStorage(GL_RENDERBUFFER, format, m_Width, m_Height);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, attachment, GL_RENDERBUFFER, m_Depth);
    }
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete) {
        LOG_ERROR("ScreenTarget: the {}x{} framebuffer isn't complete; drawing straight into the window", m_Width,
                  m_Height);
        return false;
    }
    LOG_INFO("ScreenTarget: virtual screen {}x{} (depth {} bits, stencil {})", m_Width, m_Height, depthBits,
             stencilBits);
    return true;
}

void ScreenTarget::Begin(int windowWidth, int windowHeight) {
    // The window's back buffer holds the picture while it is large enough.
    m_InFramebuffer = false;
    if (windowWidth < m_Width || windowHeight < m_Height) {
        if (!m_Tried) {
            m_Tried = true;
            m_Ready = Init();
        }
        m_InFramebuffer = m_Ready;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, m_InFramebuffer ? m_Framebuffer : 0);
    glViewport(0, 0, m_Width, m_Height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void ScreenTarget::Read(std::vector<unsigned char>& rgba) const {
    rgba.resize(static_cast<size_t>(m_Width) * m_Height * 4);
    GLint read = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_InFramebuffer ? m_Framebuffer : 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_Width, m_Height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));
}

void ScreenTarget::Present(int windowWidth, int windowHeight, ScaleMode mode) {
    m_Last = PresentRect::For(windowWidth, windowHeight, m_Width, m_Height, mode);
    const int bottom = m_Last.BottomY(windowHeight);
    if (!m_InFramebuffer) {
        // In the back buffer's bottom left corner: already in place at 1280x720.
        if (m_Last.x == 0 && bottom == 0 && m_Last.width == m_Width && m_Last.height == m_Height) return;
        if (!m_Tried) {
            m_Tried = true;
            m_Ready = Init();
        }
        if (!m_Ready) return;   // shown unscaled in the corner
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);   // copied out pixel for pixel
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_Framebuffer);
        glBlitFramebuffer(0, 0, m_Width, m_Height, 0, 0, m_Width, m_Height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_Framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, windowWidth, windowHeight);
    GLfloat clear[4];
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glClearColor(clear[0], clear[1], clear[2], clear[3]);
    // Smaller than the picture: blend what falls together; else whole pixels.
    const GLenum filter = m_Last.width < m_Width ? GL_LINEAR : GL_NEAREST;
    glBlitFramebuffer(0, 0, m_Width, m_Height, m_Last.x, bottom, m_Last.x + m_Last.width, bottom + m_Last.height,
                      GL_COLOR_BUFFER_BIT, filter);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
