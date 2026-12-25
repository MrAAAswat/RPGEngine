#include "SpriteBatch.hpp"

#include "Util/Logger.hpp"
#include "pch.hpp"   // GLEW, SDL_image

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>

// PTSD's missing-texture picture (Util/MissingTexture.hpp, whose header decodes it in every file).
SDL_Surface* GetMissingTextureSDLSurface();

namespace {

// PTSD's Base.vert with the model matrix and the picture's place given per instance.
const char* VERTEX = R"(#version 410 core
layout(location = 0) in vec2 vertPosition;
layout(location = 1) in vec2 vertUv;
layout(location = 2) in vec4 model0;
layout(location = 3) in vec4 model1;
layout(location = 4) in vec4 model2;
layout(location = 5) in vec4 model3;
layout(location = 6) in ivec4 spot;   // the picture's corner on the page, and its size
out vec2 uv;
flat out ivec4 picture;
uniform mat4 viewProjection;
void main() {
    mat4 model = mat4(model0, model1, model2, model3);
    gl_Position = viewProjection * model * vec4(vertPosition, 0, 1);
    uv = vertUv;   // PTSD's u_UVRect is the whole picture for everything on the map
    picture = spot;
}
)";

// PTSD's Base.frag, reading the texel GL_NEAREST picks on the picture's own texture
// (TextureAtlas::TexelAt) from its place on the page.
const char* FRAGMENT = R"(#version 410 core
in vec2 uv;
flat in ivec4 picture;
out vec4 fragColor;
uniform sampler2D page;
// The texel GL_NEAREST reads at coordinate u of a picture n texels wide (TextureAtlas::TexelAt):
// u cut to 22 bits after the point, as the texture unit does, then floor(u * n) in integers.
int Texel(float u, int n) {
    uint fixedU = uint(clamp(u, 0.0, 1.0) * 4194304.0);   // 2^22
    uint high, low;
    umulExtended(fixedU, uint(n), high, low);
    return int((high << 10) | (low >> 22));
}
void main() {
    ivec2 size = picture.zw;
    ivec2 t = clamp(ivec2(Texel(uv.x, size.x), Texel(uv.y, size.y)), ivec2(0), size - 1);
    vec4 texColor = texelFetch(page, picture.xy + t, 0);
    if (texColor.a < 0.01)
        discard;
    fragColor = texColor;
}
)";

unsigned int Compile(unsigned int type, const char* source) {
    const unsigned int shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        LOG_ERROR("SpriteBatch: shader didn't compile: {}", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

struct Instance {
    float model[16];
    std::int32_t spot[4];
};

// Keeps the GL state PTSD draws with, and puts it back.
struct KeepState {
    GLint program = 0, vao = 0, buffer = 0, active = 0, texture = 0, unpack = 4;
    KeepState() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack);
    }
    ~KeepState() {
        glPixelStorei(GL_UNPACK_ALIGNMENT, unpack);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
        glActiveTexture(static_cast<GLenum>(active));
        glBindVertexArray(static_cast<GLuint>(vao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(buffer));
        glUseProgram(static_cast<GLuint>(program));
    }
};

// PTSD's upload formats (Core::SdlFormatToGlFormat) by byte order; false for others.
bool BytesOf(Uint32 format, TextureAtlas::Bytes& bytes) {
    switch (format) {
        case SDL_PIXELFORMAT_RGB24: bytes = TextureAtlas::Bytes::RGB; return true;
        case SDL_PIXELFORMAT_BGR24: bytes = TextureAtlas::Bytes::BGR; return true;
        case SDL_PIXELFORMAT_XRGB8888:
        case SDL_PIXELFORMAT_ARGB8888: bytes = TextureAtlas::Bytes::BGRA; return true;
        case SDL_PIXELFORMAT_XBGR8888:
        case SDL_PIXELFORMAT_ABGR8888: bytes = TextureAtlas::Bytes::RGBA; return true;
        default: return false;
    }
}

}  // namespace

SpriteBatch::~SpriteBatch() {
    if (!m_Ready) return;
    if (!m_Pages.empty()) glDeleteTextures(static_cast<GLsizei>(m_Pages.size()), m_Pages.data());
    const unsigned int buffers[] = {m_Corners, m_Indices, m_Instances};
    glDeleteBuffers(3, buffers);
    glDeleteVertexArrays(1, &m_Vao);
    glDeleteProgram(m_Program);
}

bool SpriteBatch::Init() {
    const unsigned int vs = Compile(GL_VERTEX_SHADER, VERTEX), fs = Compile(GL_FRAGMENT_SHADER, FRAGMENT);
    if (!vs || !fs) return false;
    m_Program = glCreateProgram();
    glAttachShader(m_Program, vs);
    glAttachShader(m_Program, fs);
    glLinkProgram(m_Program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(m_Program, GL_LINK_STATUS, &ok);
    if (!ok) {
        LOG_ERROR("SpriteBatch: shader didn't link");
        return false;
    }
    m_ViewProjection = glGetUniformLocation(m_Program, "viewProjection");
    GLint program = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glUseProgram(m_Program);
    glUniform1i(glGetUniformLocation(m_Program, "page"), 0);
    glUseProgram(static_cast<GLuint>(program));

    GLint largest = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &largest);
    if (largest > 0) m_PageSize = std::min(m_PageSize, static_cast<int>(largest));

    // The corners as PTSD's Image has them: position, then uv (0,0 the picture's top left).
    const float corners[] = {-0.5F, 0.5F, 0.0F, 0.0F, -0.5F, -0.5F, 0.0F, 1.0F,
                             0.5F,  -0.5F, 1.0F, 1.0F, 0.5F,  0.5F,  1.0F, 0.0F};
    const unsigned int indices[] = {0, 1, 2, 0, 2, 3};
    GLint vao = 0, buffer = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
    glGenVertexArrays(1, &m_Vao);
    glBindVertexArray(m_Vao);
    glGenBuffers(1, &m_Corners);
    glBindBuffer(GL_ARRAY_BUFFER, m_Corners);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    glGenBuffers(1, &m_Indices);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_Indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);
    glGenBuffers(1, &m_Instances);
    glBindBuffer(GL_ARRAY_BUFFER, m_Instances);
    for (unsigned int i = 2; i <= 6; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(static_cast<GLuint>(vao));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(buffer));
    return true;
}

TextureAtlas::Spot SpriteBatch::SpotOf(const std::string& path) {
    if (path.empty()) return {};
    const auto it = m_Spots.find(path);
    if (it != m_Spots.end()) return it->second;
    if (!m_Tried) {
        m_Tried = true;
        m_Ready = Init();
        if (!m_Ready) LOG_ERROR("SpriteBatch: the map is drawn picture by picture");
    }
    const TextureAtlas::Spot spot = m_Ready ? Put(path) : TextureAtlas::Spot{};
    m_Spots[path] = spot;
    return spot;
}

TextureAtlas::Spot SpriteBatch::Put(const std::string& path) {
    // As PTSD's LoadSurface reads it: the missing-texture picture for a file that won't load.
    std::shared_ptr<SDL_Surface> surface(IMG_Load(path.c_str()), SDL_FreeSurface);
    if (!surface) surface.reset(GetMissingTextureSDLSurface(), SDL_FreeSurface);
    TextureAtlas::Bytes bytes;
    if (!surface || !BytesOf(surface->format->format, bytes)) return {};
    TextureAtlas::Spot spot;
    spot.width = surface->w;
    spot.height = surface->h;
    TextureAtlas::Shelves empty(m_PageSize, TextureAtlas::PADDING);
    if (!empty.Fits(spot.width, spot.height)) {
        LOG_ERROR("SpriteBatch: {}: {}x{} is too big for a {}x{} texture page; it is drawn on its own", path, spot.width,
                  spot.height, m_PageSize, m_PageSize);
        return {};
    }
    if (m_Shelves.empty() || !m_Shelves.back().Place(spot.width, spot.height, spot.x, spot.y)) {
        unsigned int texture = 0;
        glGenTextures(1, &texture);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_PageSize, m_PageSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        m_Pages.push_back(texture);
        m_Shelves.emplace_back(m_PageSize, TextureAtlas::PADDING);
        m_Shelves.back().Place(spot.width, spot.height, spot.x, spot.y);
    }
    spot.page = static_cast<int>(m_Pages.size()) - 1;

    if (SDL_MUSTLOCK(surface.get())) SDL_LockSurface(surface.get());
    const auto rgba = TextureAtlas::ToRgba(static_cast<const std::uint8_t*>(surface->pixels), surface->w, surface->h,
                                           surface->pitch, bytes);
    if (SDL_MUSTLOCK(surface.get())) SDL_UnlockSurface(surface.get());
    const auto padded = TextureAtlas::Padded(rgba.data(), spot.width, spot.height, TextureAtlas::PADDING);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_Pages[static_cast<size_t>(spot.page)]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, spot.x - TextureAtlas::PADDING, spot.y - TextureAtlas::PADDING,
                    spot.width + 2 * TextureAtlas::PADDING, spot.height + 2 * TextureAtlas::PADDING, GL_RGBA,
                    GL_UNSIGNED_BYTE, padded.data());
    return spot;
}

void SpriteBatch::BindMine() {
    glUseProgram(m_Program);
    glBindVertexArray(m_Vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_Instances);
    glActiveTexture(GL_TEXTURE0);
}

void SpriteBatch::Draw(const std::vector<BatchSprite>& sprites, const std::vector<DrawRun>& runs,
                       const glm::mat4& viewProjection, const std::function<void(const BatchSprite&)>& drawAlone) {
    m_DrawCalls = 0;
    if (sprites.empty()) return;
    const KeepState keep;
    const bool batched = m_Ready && std::any_of(runs.begin(), runs.end(), [](const DrawRun& r) { return r.page >= 0; });
    if (batched) {
        std::vector<Instance> instances(sprites.size());
        for (size_t i = 0; i < sprites.size(); ++i) {
            const glm::mat4& m = sprites[i].model;
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r) instances[i].model[c * 4 + r] = m[c][r];
            const TextureAtlas::Spot& s = sprites[i].spot;
            instances[i].spot[0] = s.x;
            instances[i].spot[1] = s.y;
            instances[i].spot[2] = s.width;
            instances[i].spot[3] = s.height;
        }
        glBindBuffer(GL_ARRAY_BUFFER, m_Instances);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances.size() * sizeof(Instance)), instances.data(),
                     GL_STREAM_DRAW);
    }
    bool mine = false;   // is my program bound (a picture drawn on its own binds PTSD's)
    for (const DrawRun& run : runs) {
        if (run.page < 0 || !batched) {
            for (size_t i = run.first; i < run.first + run.count; ++i) drawAlone(sprites[i]);
            m_DrawCalls += run.count;
            mine = false;
            continue;
        }
        if (!mine) {
            BindMine();
            glUniformMatrix4fv(m_ViewProjection, 1, GL_FALSE, &viewProjection[0][0]);
            mine = true;
        }
        glBindTexture(GL_TEXTURE_2D, m_Pages[static_cast<size_t>(run.page)]);
        const size_t base = run.first * sizeof(Instance);
        for (unsigned int c = 0; c < 4; ++c)
            glVertexAttribPointer(2 + c, 4, GL_FLOAT, GL_FALSE, sizeof(Instance),
                                  reinterpret_cast<void*>(base + c * 4 * sizeof(float)));
        glVertexAttribIPointer(6, 4, GL_INT, sizeof(Instance), reinterpret_cast<void*>(base + offsetof(Instance, spot)));
        glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(run.count));
        ++m_DrawCalls;
    }
}
