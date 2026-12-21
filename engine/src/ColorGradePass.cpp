#include "ColorGradePass.hpp"

#include "Util/Logger.hpp"
#include "pch.hpp"   // GLEW

namespace {
// A triangle that covers the screen, made from the vertex index (no buffers).
const char* VERTEX = R"(#version 410 core
out vec2 uv;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Same maths as ColorGrade::Gray, then tint and vignette.
const char* FRAGMENT = R"(#version 410 core
in vec2 uv;
out vec4 color;
uniform sampler2D frame;
uniform float contrast, black, white, vignette;
uniform vec3 tint;
void main() {
    vec3 c = texture(frame, uv).rgb;
    float v = clamp(dot(c, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);
    v = mix(v, v * v * (3.0 - 2.0 * v), contrast);
    v = black + (white - black) * v;
    vec2 d = uv - 0.5;
    v *= 1.0 - vignette * smoothstep(0.2, 0.75, length(d) * 1.2);
    color = vec4(v * tint, 1.0);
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
        LOG_ERROR("ColorGradePass: shader didn't compile: {}", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}
}  // namespace

bool ColorGradePass::ReadUngraded(std::vector<unsigned char>& rgba, int& width, int& height) const {
    if (!m_Drawn) return false;
    width = m_TexWidth;
    height = m_TexHeight;
    rgba.resize(static_cast<size_t>(width) * height * 4);
    GLint texture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    glBindTexture(GL_TEXTURE_2D, m_Texture);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
    return true;
}

ColorGradePass::~ColorGradePass() {
    if (m_Program) glDeleteProgram(m_Program);
    if (m_Texture) glDeleteTextures(1, &m_Texture);
    if (m_Vao) glDeleteVertexArrays(1, &m_Vao);
}

bool ColorGradePass::Init() {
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
        LOG_ERROR("ColorGradePass: shader didn't link");
        return false;
    }
    glGenTextures(1, &m_Texture);
    glGenVertexArrays(1, &m_Vao);

    glUseProgram(m_Program);
    glUniform1i(glGetUniformLocation(m_Program, "frame"), 0);
    glUniform1f(glGetUniformLocation(m_Program, "contrast"), m_Grade.contrast);
    glUniform1f(glGetUniformLocation(m_Program, "black"), m_Grade.black);
    glUniform1f(glGetUniformLocation(m_Program, "white"), m_Grade.white);
    glUniform1f(glGetUniformLocation(m_Program, "vignette"), m_Grade.vignette);
    glUniform3f(glGetUniformLocation(m_Program, "tint"), m_Grade.tint[0], m_Grade.tint[1], m_Grade.tint[2]);
    return true;
}

void ColorGradePass::Apply(int width, int height) {
    if (m_Grade.mode == ColorGrade::Mode::NONE) return;
    if (!m_Tried) {
        m_Tried = true;
        m_Ready = Init();
        if (!m_Ready) LOG_ERROR("ColorGradePass: drawing without the colour grade");
    }
    if (!m_Ready) return;

    // Keep the state PTSD draws with.
    GLint program = 0, texture = 0, vao = 0, activeTexture = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    const GLboolean blend = glIsEnabled(GL_BLEND), depth = glIsEnabled(GL_DEPTH_TEST);

    glBindTexture(GL_TEXTURE_2D, m_Texture);
    if (width != m_TexWidth || height != m_TexHeight) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_TexWidth = width;
        m_TexHeight = height;
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);   // the frame drawn so far

    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(m_Program);
    glBindVertexArray(m_Vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    m_Drawn = true;

    glBindVertexArray(static_cast<GLuint>(vao));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
    glActiveTexture(static_cast<GLenum>(activeTexture));
    glUseProgram(static_cast<GLuint>(program));
    if (blend) glEnable(GL_BLEND);
    if (depth) glEnable(GL_DEPTH_TEST);
}
