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

// The ground's (phase 37): Base.vert's maths as VERTEX has it, with each tile's model matrix
// from its instance but for its place, which is its column's x and its row's y now (the map
// moves them with every step: MapGroundMesh), read from `places`; a water tile shows the
// water animation's frame now.
const char* GROUND_VERTEX = R"(#version 410 core
layout(location = 0) in vec2 vertPosition;
layout(location = 1) in vec2 vertUv;
layout(location = 2) in vec4 model0;
layout(location = 3) in vec4 model1;
layout(location = 4) in vec4 model2;
layout(location = 5) in vec4 model3;  // its z and w; x and y come from places
layout(location = 6) in ivec4 spot;
layout(location = 7) in ivec4 cell;   // its column, its row, 1 for water
out vec2 uv;
flat out ivec4 picture;
uniform mat4 viewProjection;
uniform samplerBuffer places;         // the columns' x, then the rows' y
uniform int firstRow;
uniform ivec4 water;
void main() {
    vec4 placed = vec4(texelFetch(places, cell.x).r, texelFetch(places, firstRow + cell.y).r, model3.z, model3.w);
    mat4 model = mat4(model0, model1, model2, placed);
    gl_Position = viewProjection * model * vec4(vertPosition, 0, 1);
    uv = vertUv;
    picture = cell.z != 0 ? water : spot;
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

// A program of VERTEX-like and FRAGMENT shaders; 0 if they don't compile or link.
unsigned int Link(const char* vertex, const char* fragment) {
    const unsigned int vs = Compile(GL_VERTEX_SHADER, vertex), fs = Compile(GL_FRAGMENT_SHADER, fragment);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return 0;
    }
    const unsigned int program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        LOG_ERROR("SpriteBatch: shader didn't link");
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

// Instance attributes 2-6 (the model matrix's columns and the spot) of `stride`-byte
// instances from byte `base` of the bound buffer.
void PointModelAndSpot(std::size_t base, std::size_t stride, std::size_t spotAt) {
    for (unsigned int c = 0; c < 4; ++c)
        glVertexAttribPointer(2 + c, 4, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(stride),
                              reinterpret_cast<void*>(base + c * 4 * sizeof(float)));
    glVertexAttribIPointer(6, 4, GL_INT, static_cast<GLsizei>(stride), reinterpret_cast<void*>(base + spotAt));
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
    const unsigned int buffers[] = {m_Corners, m_Indices, m_Instances, m_GroundInstances, m_Places};
    glDeleteBuffers(5, buffers);
    glDeleteTextures(1, &m_PlacesTexture);
    const unsigned int vaos[] = {m_Vao, m_GroundVao};
    glDeleteVertexArrays(2, vaos);
    glDeleteProgram(m_Program);
    glDeleteProgram(m_GroundProgram);
}

bool SpriteBatch::Init() {
    m_Program = Link(VERTEX, FRAGMENT);
    m_GroundProgram = Link(GROUND_VERTEX, FRAGMENT);
    if (!m_Program || !m_GroundProgram) return false;
    m_ViewProjection = glGetUniformLocation(m_Program, "viewProjection");
    m_GroundViewProjection = glGetUniformLocation(m_GroundProgram, "viewProjection");
    m_GroundFirstRow = glGetUniformLocation(m_GroundProgram, "firstRow");
    m_GroundWater = glGetUniformLocation(m_GroundProgram, "water");
    GLint program = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glUseProgram(m_Program);
    glUniform1i(glGetUniformLocation(m_Program, "page"), 0);
    glUseProgram(m_GroundProgram);
    glUniform1i(glGetUniformLocation(m_GroundProgram, "page"), 0);
    glUniform1i(glGetUniformLocation(m_GroundProgram, "places"), 1);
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

    // The ground's: the same corners, its own instances (one more attribute: the cell).
    glGenVertexArrays(1, &m_GroundVao);
    glBindVertexArray(m_GroundVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_Corners);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_Indices);
    glGenBuffers(1, &m_GroundInstances);
    glBindBuffer(GL_ARRAY_BUFFER, m_GroundInstances);
    for (unsigned int i = 2; i <= 7; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glGenBuffers(1, &m_Places);
    glGenTextures(1, &m_PlacesTexture);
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

bool SpriteBatch::SetGround(const std::vector<GroundInstance>& instances, std::size_t columns, std::size_t rows) {
    m_GroundSize = 0;
    if (!m_Ready || instances.empty()) return false;
    GLint buffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_GroundInstances);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances.size() * sizeof(GroundInstance)), instances.data(),
                 GL_STATIC_DRAW);
    // The places: a float a column, then a float a row, read by texelFetch.
    glBindBuffer(GL_TEXTURE_BUFFER, m_Places);
    glBufferData(GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>((columns + rows) * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(buffer));
    m_GroundSize = instances.size();
    m_GroundColumns = columns;
    m_GroundRows = rows;
    return true;
}

void SpriteBatch::SetPlaces(const std::vector<float>& columns, const std::vector<float>& rows) {
    if (!m_GroundSize || columns.size() != m_GroundColumns || rows.size() != m_GroundRows) return;
    glBindBuffer(GL_TEXTURE_BUFFER, m_Places);
    glBufferSubData(GL_TEXTURE_BUFFER, 0, static_cast<GLsizeiptr>(columns.size() * sizeof(float)), columns.data());
    glBufferSubData(GL_TEXTURE_BUFFER, static_cast<GLintptr>(columns.size() * sizeof(float)),
                    static_cast<GLsizeiptr>(rows.size() * sizeof(float)), rows.data());
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
}

void SpriteBatch::DrawGround(const DrawRun& run, const std::vector<BatchSprite>& sprites, const GroundFrame& ground,
                             const glm::mat4& viewProjection) {
    // The groups of the run follow each other in the buffer: from the first's shown part to
    // the last's (what lies between is off the screen).
    const auto& from = ground.ranges[static_cast<std::size_t>(sprites[run.first].ground)];
    const auto& to = ground.ranges[static_cast<std::size_t>(sprites[run.first + run.count - 1].ground)];
    if (to.second <= from.first || to.second > m_GroundSize) return;
    glUseProgram(m_GroundProgram);
    glBindVertexArray(m_GroundVao);
    glUniformMatrix4fv(m_GroundViewProjection, 1, GL_FALSE, &viewProjection[0][0]);
    glUniform1i(m_GroundFirstRow, static_cast<GLint>(m_GroundColumns));
    glUniform4i(m_GroundWater, ground.water.x, ground.water.y, ground.water.width, ground.water.height);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_BUFFER, m_PlacesTexture);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_R32F, m_Places);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_Pages[static_cast<std::size_t>(ground.page)]);
    glBindBuffer(GL_ARRAY_BUFFER, m_GroundInstances);
    // GL 4.1 has no base instance: the attributes start at the first instance drawn.
    const std::size_t base = from.first * sizeof(GroundInstance);
    PointModelAndSpot(base, sizeof(GroundInstance), offsetof(GroundInstance, spot));
    glVertexAttribIPointer(7, 4, GL_INT, sizeof(GroundInstance), reinterpret_cast<void*>(base + offsetof(GroundInstance, cell)));
    glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(to.second - from.first));
    ++m_DrawCalls;
}

void SpriteBatch::BindMine() {
    glUseProgram(m_Program);
    glBindVertexArray(m_Vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_Instances);
    glActiveTexture(GL_TEXTURE0);
}

void SpriteBatch::Draw(const std::vector<BatchSprite>& sprites, const std::vector<DrawRun>& runs,
                       const glm::mat4& viewProjection, const std::function<void(const BatchSprite&)>& drawAlone,
                       const GroundFrame* ground) {
    m_DrawCalls = 0;
    if (sprites.empty()) return;
    const KeepState keep;
    const bool batched =
        m_Ready && std::any_of(runs.begin(), runs.end(), [](const DrawRun& r) { return r.page >= 0 && !r.ground; });
    if (batched) {
        std::vector<Instance> instances(sprites.size());   // a ground group's slot isn't read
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
        if (run.ground) {
            if (ground && m_GroundSize && ground->page >= 0) DrawGround(run, sprites, *ground, viewProjection);
            mine = false;
            continue;
        }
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
        PointModelAndSpot(run.first * sizeof(Instance), sizeof(Instance), offsetof(Instance, spot));
        glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(run.count));
        ++m_DrawCalls;
    }
}
