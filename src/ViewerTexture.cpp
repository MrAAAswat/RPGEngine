#include "ViewerTexture.hpp"

#include "pch.hpp"   // GLEW

ViewerTexture ViewerTexture::Make(const Rgba& image) {
    ViewerTexture t;
    if (image.w <= 0 || image.h <= 0) return t;
    t.w = image.w;
    t.h = image.h;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, t.w, t.h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, image.px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return t;
}

void ViewerTexture::Free() {
    if (id != 0) glDeleteTextures(1, &id);
    *this = {};
}
