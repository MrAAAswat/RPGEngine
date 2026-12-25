#include "MapEffectsPass.hpp"

#include "Map.hpp"
#include "ParticleSystem.hpp"
#include "Util/Logger.hpp"
#include "pch.hpp"   // GLEW

#include <cmath>
#include <string>

namespace {
// A triangle that covers the screen, made from the vertex index (no buffers).
const char* FULL_SCREEN = R"(#version 410 core
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// LightMaths::At at each pixel's centre, in the screen's units (its middle is (0, 0), Y up).
const char* LIGHT_MAP = R"(#version 410 core
out vec4 color;
uniform vec3 ambient;
uniform vec2 middle;
uniform int count;
uniform vec4 lights[64];    // x, y, radius
uniform vec3 colours[64];   // colour x intensity x flicker
void main() {
    vec2 p = gl_FragCoord.xy - middle;
    vec3 sum = ambient;
    for (int i = 0; i < count; ++i) {
        vec2 d = p - lights[i].xy;
        float t = dot(d, d) / (lights[i].z * lights[i].z);
        if (t < 1.0) {
            float u = 1.0 - t;
            sum += colours[i] * (u * u);
        }
    }
    color = vec4(clamp(sum, 0.0, 1.0), 1.0);
}
)";

// The light map, pixel for pixel, for a blend that multiplies.
const char* MULTIPLY = R"(#version 410 core
out vec4 color;
uniform sampler2D lightMap;
void main() {
    color = vec4(texelFetch(lightMap, ivec2(gl_FragCoord.xy), 0).rgb, 1.0);
}
)";

const char* PARTICLE_VERTEX = R"(#version 410 core
layout(location = 0) in vec2 position;   // already in clip space
layout(location = 1) in vec4 tint;
out vec4 colour;
void main() {
    colour = tint;
    gl_Position = vec4(position, 0.0, 1.0);
}
)";

const char* PARTICLE_FRAGMENT = R"(#version 410 core
in vec4 colour;
out vec4 color;
void main() { color = colour; }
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
        LOG_ERROR("MapEffectsPass: shader didn't compile: {}", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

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
        LOG_ERROR("MapEffectsPass: shader didn't link");
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

// The GL state PTSD draws with, put back when it goes.
class KeepState {
public:
    KeepState() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &m_Program);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &m_ActiveTexture);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &m_Texture);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &m_Vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &m_Buffer);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &m_Framebuffer);
        glGetIntegerv(GL_VIEWPORT, m_Viewport);
        glGetIntegerv(GL_BLEND_SRC_RGB, &m_SrcRgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &m_DstRgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &m_SrcAlpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &m_DstAlpha);
        m_Blend = glIsEnabled(GL_BLEND);
        m_Depth = glIsEnabled(GL_DEPTH_TEST);
    }
    ~KeepState() {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(m_Framebuffer));
        glViewport(m_Viewport[0], m_Viewport[1], m_Viewport[2], m_Viewport[3]);
        glBindVertexArray(static_cast<GLuint>(m_Vao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(m_Buffer));
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(m_Texture));
        glActiveTexture(static_cast<GLenum>(m_ActiveTexture));
        glUseProgram(static_cast<GLuint>(m_Program));
        glBlendFuncSeparate(static_cast<GLenum>(m_SrcRgb), static_cast<GLenum>(m_DstRgb), static_cast<GLenum>(m_SrcAlpha),
                            static_cast<GLenum>(m_DstAlpha));
        if (m_Blend) glEnable(GL_BLEND);
        else glDisable(GL_BLEND);
        if (m_Depth) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
    }
    GLint Framebuffer() const { return m_Framebuffer; }

private:
    GLint m_Program = 0, m_ActiveTexture = 0, m_Texture = 0, m_Vao = 0, m_Buffer = 0, m_Framebuffer = 0;
    GLint m_Viewport[4] = {0, 0, 0, 0};
    GLint m_SrcRgb = 0, m_DstRgb = 0, m_SrcAlpha = 0, m_DstAlpha = 0;
    GLboolean m_Blend = GL_FALSE, m_Depth = GL_FALSE;
};
}  // namespace

MapEffectsPass::~MapEffectsPass() {
    for (unsigned int program : {m_LightProgram, m_MultiplyProgram, m_ParticleProgram})
        if (program) glDeleteProgram(program);
    if (m_Vao) glDeleteVertexArrays(1, &m_Vao);
    if (m_ParticleVao) glDeleteVertexArrays(1, &m_ParticleVao);
    if (m_ParticleBuffer) glDeleteBuffers(1, &m_ParticleBuffer);
    if (m_Framebuffer) glDeleteFramebuffers(1, &m_Framebuffer);
    if (m_LightTexture) glDeleteTextures(1, &m_LightTexture);
}

bool MapEffectsPass::Init() {
    m_LightProgram = Link(FULL_SCREEN, LIGHT_MAP);
    m_MultiplyProgram = Link(FULL_SCREEN, MULTIPLY);
    m_ParticleProgram = Link(PARTICLE_VERTEX, PARTICLE_FRAGMENT);
    if (!m_LightProgram || !m_MultiplyProgram || !m_ParticleProgram) return false;
    glGenVertexArrays(1, &m_Vao);
    glGenVertexArrays(1, &m_ParticleVao);
    glGenBuffers(1, &m_ParticleBuffer);
    glBindVertexArray(m_ParticleVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_ParticleBuffer);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    glUseProgram(m_MultiplyProgram);
    glUniform1i(glGetUniformLocation(m_MultiplyProgram, "lightMap"), 0);
    return true;
}

void MapEffectsPass::Draw(const Map& map, const std::optional<Ambient>& ambient, int width, int height) {
    m_Lights = 0;
    m_Particles = 0;
    m_DrawCalls = 0;
    const bool particles = !map.Particles().Particles().empty();
    if (!particles && !ambient) return;
    if (!m_Tried) {
        m_Tried = true;
        KeepState keep;
        m_Ready = Init();
        if (!m_Ready) LOG_ERROR("MapEffectsPass: drawing the map without lights and particles");
    }
    if (!m_Ready) return;
    KeepState keep;
    glDisable(GL_DEPTH_TEST);
    if (particles) DrawParticles(map, width, height);
    if (ambient) DrawLights(*ambient, map.LightsOnScreen(), width, height);
}

void MapEffectsPass::DrawParticles(const Map& map, int width, int height) {
    const Camera& camera = map.GetCamera();
    const float sx = 2.0f / static_cast<float>(width), sy = 2.0f / static_cast<float>(height);
    const float halfW = width / 2.0f, halfH = height / 2.0f;
    m_Vertices.clear();
    for (const Particle& p : map.Particles().Particles()) {
        const glm::vec2 at = camera.ToScreen(p.at);
        const float half = p.Size() / 2.0f;
        // Whole pixels, so the squares stay sharp.
        const float x0 = std::round(at.x - half), x1 = std::round(at.x + half);
        const float y0 = std::round(at.y - half), y1 = std::round(at.y + half);
        if (x1 <= x0 || y1 <= y0 || x1 < -halfW || x0 > halfW || y1 < -halfH || y0 > halfH) continue;
        const float a = p.Alpha();
        const float corners[6][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y0}, {x1, y1}, {x0, y1}};
        for (const auto& c : corners) {
            m_Vertices.insert(m_Vertices.end(), {c[0] * sx, c[1] * sy, p.color[0], p.color[1], p.color[2], a});
        }
        ++m_Particles;
    }
    if (m_Vertices.empty()) return;
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);   // the frame's alpha stays
    glUseProgram(m_ParticleProgram);
    glBindVertexArray(m_ParticleVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_ParticleBuffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_Vertices.size() * sizeof(float)), m_Vertices.data(),
                 GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_Vertices.size() / 6));
    ++m_DrawCalls;
}

void MapEffectsPass::DrawLights(const Ambient& ambient, const std::vector<LitPoint>& lights, int width, int height) {
    const GLint target = [] {
        GLint fb = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb);
        return fb;
    }();
    // The light map's framebuffer, made once (and again if the size changes).
    if (!m_FramebufferTried || width != m_TexWidth || height != m_TexHeight) {
        m_FramebufferTried = true;
        if (!m_LightTexture) glGenTextures(1, &m_LightTexture);
        if (!m_Framebuffer) glGenFramebuffers(1, &m_Framebuffer);
        glBindTexture(GL_TEXTURE_2D, m_LightTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_Framebuffer);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_LightTexture, 0);
        if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            LOG_ERROR("MapEffectsPass: the light map's framebuffer can't be made; drawing without lights");
            glDeleteFramebuffers(1, &m_Framebuffer);
            m_Framebuffer = 0;
        }
        m_TexWidth = width;
        m_TexHeight = height;
    }
    if (!m_Framebuffer) return;

    // 1. The light map.
    std::vector<float> spots, colours;
    for (const LitPoint& l : lights) {
        if (spots.size() / 4 >= static_cast<size_t>(LightMaths::MAX_LIGHTS)) break;
        spots.insert(spots.end(), {l.x, l.y, l.radius, 0.0f});
        colours.insert(colours.end(), {l.rgb[0], l.rgb[1], l.rgb[2]});
    }
    m_Lights = spots.size() / 4;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_Framebuffer);
    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    glUseProgram(m_LightProgram);
    glUniform3f(glGetUniformLocation(m_LightProgram, "ambient"), ambient.level * ambient.color[0],
                ambient.level * ambient.color[1], ambient.level * ambient.color[2]);
    glUniform2f(glGetUniformLocation(m_LightProgram, "middle"), width / 2.0f, height / 2.0f);
    glUniform1i(glGetUniformLocation(m_LightProgram, "count"), static_cast<GLint>(m_Lights));
    if (m_Lights) {
        glUniform4fv(glGetUniformLocation(m_LightProgram, "lights"), static_cast<GLsizei>(m_Lights), spots.data());
        glUniform3fv(glGetUniformLocation(m_LightProgram, "colours"), static_cast<GLsizei>(m_Lights), colours.data());
    }
    glBindVertexArray(m_Vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // 2. Multiplied over the frame.
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(target));
    glViewport(0, 0, width, height);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
    glUseProgram(m_MultiplyProgram);
    glBindTexture(GL_TEXTURE_2D, m_LightTexture);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    m_DrawCalls += 2;
}
