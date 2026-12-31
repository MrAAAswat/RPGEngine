#include "UiWidgets.hpp"

#include "GameInput.hpp"
#include "ResourceManager.hpp"
#include "ResourcePaths.hpp"
#include "TextWrap.hpp"
#include "Util/Image.hpp"
#include "Util/Keycode.hpp"
#include "Util/Logger.hpp"

#include <SDL_image.h>
#include <SDL_ttf.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <sstream>

namespace Ui {

namespace {
constexpr float CURSOR_GAP = 26.0f;   // from the cursor to its row's text

float TextWidth(const std::string& text, int fontSize) {
    static std::map<int, TTF_Font*> fonts;   // open until the program ends
    auto& font = fonts[fontSize];
    if (!font) font = TTF_OpenFont(ResourcePaths::Font("text").c_str(), fontSize);
    int width = 0;
    if (font) TTF_SizeUTF8(font, text.c_str(), &width, nullptr);
    return static_cast<float>(width);
}
}  // namespace

std::shared_ptr<Util::GameObject> Picture(Util::Renderer& renderer, const std::string& path, float x, float y, float z) {
    auto object = std::make_shared<Util::GameObject>();
    object->SetDrawable(ResourceManager::GetImageStore().Get(ResourcePath(path)));
    object->SetZIndex(z);
    object->m_Transform.translation = {x, y};
    object->SetVisible(false);
    renderer.AddChild(object);
    return object;
}

std::vector<std::shared_ptr<Util::GameObject>> Panel(Util::Renderer& renderer, const std::string& path, float x, float y,
                                                     float width, float height, float z, int edge) {
    std::vector<std::shared_ptr<Util::GameObject>> pieces;
    const float e = static_cast<float>(edge);
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            // Not the image store's: every piece shows another part of the picture.
            auto image = std::make_shared<Util::Image>(ResourcePaths::Fallback(ResourcePath(path)));
            const glm::vec2 full = image->GetSize();
            const int fromX[] = {0, edge, static_cast<int>(full.x) - edge}, fromY[] = {0, edge, static_cast<int>(full.y) - edge};
            const int wide[] = {edge, static_cast<int>(full.x) - 2 * edge, edge}, high[] = {edge, static_cast<int>(full.y) - 2 * edge, edge};
            image->SetSrcRect(fromX[column], fromY[row], wide[column], high[row]);
            const float w = column == 1 ? width - 2 * e : e, h = row == 1 ? height - 2 * e : e;
            auto piece = std::make_shared<Util::GameObject>();
            piece->SetDrawable(image);
            piece->SetZIndex(z);
            piece->m_Transform.scale = {w / full.x, h / full.y};
            piece->m_Transform.translation = {x + static_cast<float>(column - 1) * (width - e) / 2.0f,
                                              y - static_cast<float>(row - 1) * (height - e) / 2.0f};
            piece->SetVisible(false);
            renderer.AddChild(piece);
            pieces.push_back(piece);
        }
    }
    return pieces;
}

// ---- Fill ----

namespace {
struct FillProgram {
    GLuint id = 0, vertices = 0;
    GLint model = -1, projection = -1, color = -1;

    static GLuint Shader(GLenum type, const char* source) {
        const GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        return shader;
    }
    FillProgram() {
        const GLuint vertex = Shader(GL_VERTEX_SHADER, R"(#version 410 core
uniform mat4 model, projection;
void main() {
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) - 0.5;
    gl_Position = projection * model * vec4(corner, 0, 1);
})");
        const GLuint fragment = Shader(GL_FRAGMENT_SHADER, R"(#version 410 core
uniform vec4 color;
out vec4 fragColor;
void main() { fragColor = color; })");
        id = glCreateProgram();
        glAttachShader(id, vertex);
        glAttachShader(id, fragment);
        glLinkProgram(id);
        GLint linked = GL_FALSE;
        glGetProgramiv(id, GL_LINK_STATUS, &linked);
        if (!linked) LOG_ERROR("Ui::Fill: its shader doesn't link");
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        glGenVertexArrays(1, &vertices);
        model = glGetUniformLocation(id, "model");
        projection = glGetUniformLocation(id, "projection");
        color = glGetUniformLocation(id, "color");
    }
};
}  // namespace

void Fill::Draw(const Core::Matrices& data) {
    static const FillProgram program;   // until the program ends
    glUseProgram(program.id);
    glUniformMatrix4fv(program.model, 1, GL_FALSE, &data.m_Model[0][0]);
    glUniformMatrix4fv(program.projection, 1, GL_FALSE, &data.m_Projection[0][0]);
    glUniform4f(program.color, m_Color.r / 255.0f, m_Color.g / 255.0f, m_Color.b / 255.0f, m_Color.a / 255.0f);
    glBindVertexArray(program.vertices);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

Util::Color MainColor(const std::string& path, const Util::Color& otherwise) {
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> loaded(
        IMG_Load(ResourcePaths::Fallback(ResourcePath(path)).c_str()), SDL_FreeSurface);
    if (!loaded) return otherwise;
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> picture(
        SDL_ConvertSurfaceFormat(loaded.get(), SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface);
    if (!picture) return otherwise;
    std::map<std::array<Uint8, 3>, int> counts;
    std::array<Uint8, 3> most{};
    int best = 0;
    for (int y = 0; y < picture->h; ++y) {
        const Uint8* p = static_cast<const Uint8*>(picture->pixels) + y * picture->pitch;
        for (int x = 0; x < picture->w; ++x, p += 4) {
            if (p[3] < 128) continue;
            const std::array<Uint8, 3> color{p[0], p[1], p[2]};
            if (++counts[color] > best) { best = counts[color]; most = color; }
        }
    }
    return best ? Util::Color(most[0], most[1], most[2]) : otherwise;
}

glm::vec2 OnPixels(float x, float y, glm::vec2 size) {
    return {std::floor(x - size.x / 2.0f + 0.5f) + size.x / 2.0f, std::floor(y - size.y / 2.0f + 0.5f) + size.y / 2.0f};
}

glm::vec2 TextAt(const std::string& font, float x, float y, glm::vec2 size) {
    return ResourcePaths::HasOwnFont(font) ? OnPixels(x, y, size) : glm::vec2(x, y);
}

// ---- Label ----

Label::Label(Util::Renderer& renderer, int fontSize, float z, float width, float lineHeight)
    : m_Renderer(renderer), m_FontSize(fontSize), m_Z(z), m_Width(width),
      m_LineHeight(lineHeight > 0 ? lineHeight : static_cast<float>(fontSize) * 1.2f) {}

void Label::Set(const std::string& text) {
    if (text == m_Content) return;
    m_Content = text;
    std::istringstream lines(
        m_Width > 0 ? WrapText(text, m_Width, [this](const std::string& s) { return TextWidth(s, m_FontSize); }) : text);
    m_Count = 0;
    for (std::string line; std::getline(lines, line); ++m_Count) {
        if (line.empty()) line = " ";   // SDL_ttf can't draw nothing
        if (m_Count == m_Lines.size()) {
            Line made;
            made.text = std::make_shared<Util::Text>(ResourcePaths::Font("text"), m_FontSize, line, Util::Color(50, 50, 50));
            made.object = std::make_shared<Util::GameObject>();
            made.object->SetDrawable(made.text);
            made.object->SetZIndex(m_Z);
            m_Renderer.AddChild(made.object);
            m_Lines.push_back(std::move(made));
        } else {
            m_Lines[m_Count].text->SetText(line);
        }
    }
    Move();
}

void Label::Place(float left, float top) {
    m_Left = left;
    m_Top = top;
    Move();
}

void Label::SetVisible(bool visible) {
    m_Visible = visible;
    Move();
}

void Label::Move() {
    for (size_t i = 0; i < m_Lines.size(); ++i) {
        const glm::vec2 size = m_Lines[i].text->GetSize();
        m_Lines[i].object->m_Transform.translation = {m_Left + size.x / 2.0f,
                                                      m_Top - m_LineHeight * static_cast<float>(i) - size.y / 2.0f};
        m_Lines[i].object->SetVisible(m_Visible && i < m_Count);
    }
}

// ---- List ----

List::List(Util::Renderer& renderer, int fontSize, float z, int visibleRows, float rowHeight) : m_RowHeight(rowHeight) {
    for (int i = 0; i < visibleRows; ++i) m_Labels.push_back(std::make_unique<Label>(renderer, fontSize, z));
    m_More = std::make_unique<Label>(renderer, fontSize, z);
    m_More->Set("...");
    m_Cursor = Picture(renderer, "/UI/Cursor.png", 0, 0, z);
    m_Cursor->m_Transform.scale = {2.0f, 2.0f};
}

void List::Place(float left, float top) {
    m_Left = left;
    m_Top = top;
    Refresh();
}

int List::VisibleCount() const { return static_cast<int>(std::min(m_Rows.size(), m_Labels.size())); }

void List::Show(const std::vector<std::string>& rows, int selected) {
    m_Rows = rows;
    m_Selected = rows.empty() ? 0 : std::clamp(selected, 0, static_cast<int>(rows.size()) - 1);
    m_First = 0;
    Refresh();
}

void List::Hide() {
    m_Rows.clear();
    Refresh();
}

void List::Refresh() {
    const int shown = VisibleCount(), all = static_cast<int>(m_Rows.size());
    if (shown == 0) m_First = 0;
    else m_First = std::clamp(m_First, std::max(0, m_Selected - shown + 1), std::min(m_Selected, all - shown));
    for (int i = 0; i < static_cast<int>(m_Labels.size()); ++i) {
        Label& label = *m_Labels[static_cast<size_t>(i)];
        label.SetVisible(i < shown);
        if (i >= shown) continue;
        label.Set(m_Rows[static_cast<size_t>(m_First + i)]);
        label.Place(m_Left, m_Top - static_cast<float>(i) * m_RowHeight);
    }
    m_Cursor->SetVisible(shown > 0);
    if (shown > 0)
        m_Cursor->m_Transform.translation = {
            m_Left - CURSOR_GAP, m_Top - static_cast<float>(m_Selected - m_First) * m_RowHeight - m_Labels[0]->Height() / 2.0f};
    m_More->SetVisible(m_First + shown < all);
    m_More->Place(m_Left, m_Top - (static_cast<float>(shown) - 0.35f) * m_RowHeight);
}

bool List::Update() {
    const int all = static_cast<int>(m_Rows.size());
    if (all < 2) return false;
    int step = 0;
    if (GameInput::IsKeyDown(Util::Keycode::UP) || GameInput::IsKeyDown(Util::Keycode::W)) step = -1;
    if (GameInput::IsKeyDown(Util::Keycode::DOWN) || GameInput::IsKeyDown(Util::Keycode::S)) step = 1;
    if (step == 0) return false;
    m_Selected = (m_Selected + step + all) % all;
    Refresh();
    return true;
}

}  // namespace Ui
