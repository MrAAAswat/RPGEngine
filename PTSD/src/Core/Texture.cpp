#include "Core/Texture.hpp"

#include "Core/TextureUtils.hpp"

#include "Util/Logger.hpp"

namespace Core {
Texture::Texture(GLint format, int width, int height, const void *data) {
    glGenTextures(1, &m_TextureId);
    UpdateData(format, width, height, data);
}

Texture::Texture(Texture &&texture) {
    m_TextureId = texture.m_TextureId;
    texture.m_TextureId = 0;
}

Texture::~Texture() {
    glDeleteTextures(1, &m_TextureId);
}

Texture &Texture::operator=(Texture &&other) {
    m_TextureId = other.m_TextureId;
    other.m_TextureId = 0;
    return *this;
}

void Texture::Bind(int slot) const {
    // (RPGEngine) Asked once: it was asked on every draw.
    static const int maxCount = [] {
        int count = 0;
        glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &count);
        return count;
    }();

    if (slot >= maxCount) {
        LOG_ERROR("Maximum texture count exceeded");
        return;
    }

    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, m_TextureId);
}

void Texture::Unbind() const {
    glBindTexture(GL_TEXTURE_2D, 0);
}

/**
 * Although this function doesn't modify it's object state, it changes states in
 * OpenGL under the hood, so it doesn't make sense to mark it as `const`
 */
// NOLINTNEXTLINE(readability-make-member-function-const)
void Texture::UpdateData(GLint format, int width, int height,
                         const void *data) {
    glBindTexture(GL_TEXTURE_2D, m_TextureId);

    // Reference:
    // https://registry.khronos.org/OpenGL-Refpages/gl4/html/glTexImage2D.xhtml
    glTexImage2D(GL_TEXTURE_2D, 0, GlFormatToGlInternalFormat(format), width,
                 height, 0, format, GL_UNSIGNED_BYTE, data);

    //Gemini changes to graphic scaling
    //glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    //glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // 1. Force crisp pixel art scaling (No blurring) 
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // 2. Prevent the engine from sampling the opposite edge of the texture (Fixes the box outline!)
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    
   
}
} // namespace Core