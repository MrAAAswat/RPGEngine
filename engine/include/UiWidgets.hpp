#pragma once
// Small pieces that screens are made of: a picture, a block of text placed by
// its top left corner, and a list with a cursor. Positions are screen units:
// (0, 0) is the middle of the 1280 x 720 window, Y up.
#include "Core/Drawable.hpp"
#include "Util/Color.hpp"
#include "Util/GameObject.hpp"
#include "Util/Renderer.hpp"
#include "Util/Text.hpp"

#include <memory>
#include <string>
#include <vector>

namespace Ui {

// An image from Resources (a path like "/UI/PaperPage.png"), centred on (x, y). Hidden at first.
std::shared_ptr<Util::GameObject> Picture(Util::Renderer& renderer, const std::string& path, float x, float y, float z);

// A picture with a border (UI/MenuBoxUI.png) at any size: its corners, `edge` pixels, stay as they are and
// the rest is stretched, so the border is as thick on every side. Its nine pieces, hidden at first.
std::vector<std::shared_ptr<Util::GameObject>> Panel(Util::Renderer& renderer, const std::string& path, float x, float y,
                                                     float width, float height, float z, int edge = 24);

// One colour, as large as the object's scale says (it is a pixel by itself).
class Fill : public Core::Drawable {
public:
    explicit Fill(const Util::Color& color) : m_Color(color) {}
    void SetColor(const Util::Color& color) { m_Color = color; }
    void Draw(const Core::Matrices& data) override;
    glm::vec2 GetSize() const override { return {1.0f, 1.0f}; }

private:
    Util::Color m_Color;
};

// The colour a picture has most of (what a game's own cursor says its accent is); `otherwise` without the picture.
Util::Color MainColor(const std::string& path, const Util::Color& otherwise);

// Where to put the middle of a text of `size` so that it is at (x, y) and each of its pixels is on one of
// the screen's: up to half a pixel away. Otherwise a text an odd number of pixels high or wide loses a row or
// a column, and its letters look cut. Without a font of the game's own (HasOwnFont) it stays exactly at (x, y).
// `font`: "text" or "menu", as ResourcePaths::Font takes it.
glm::vec2 TextAt(const std::string& font, float x, float y, glm::vec2 size);
glm::vec2 OnPixels(float x, float y, glm::vec2 size);   // the same for any font

// How wide `text` is in the font of Label and List, in screen units.
float TextWidth(const std::string& text, int fontSize);

class Label {
public:
    // Dark text; `width` > 0 wraps it. `lineHeight` 0 = what suits the font size.
    Label(Util::Renderer& renderer, int fontSize, float z, float width = 0, float lineHeight = 0);
    void Set(const std::string& text);
    void Place(float left, float top);
    void SetVisible(bool visible);
    float Height() const { return m_LineHeight * static_cast<float>(m_Count); }

private:
    struct Line {
        std::shared_ptr<Util::GameObject> object;
        std::shared_ptr<Util::Text> text;
    };
    void Move();
    Util::Renderer& m_Renderer;
    std::vector<Line> m_Lines;   // the first m_Count are in use
    size_t m_Count = 0;
    std::string m_Content;
    int m_FontSize;
    float m_Z, m_Width, m_LineHeight;
    float m_Left = 0, m_Top = 0;
    bool m_Visible = false;
};

// Rows with a cursor. Up and Down move it (round the ends); more rows than fit scroll.
class List {
public:
    List(Util::Renderer& renderer, int fontSize, float z, int visibleRows, float rowHeight);
    void Place(float left, float top);
    // Shows these rows, cursor on `selected`. No rows: nothing is shown.
    void Show(const std::vector<std::string>& rows, int selected = 0);
    void Hide();
    // Reads Up and Down; true if the cursor moved.
    bool Update();
    int Selected() const { return m_Selected; }
    int VisibleCount() const;

private:
    void Refresh();
    std::vector<std::unique_ptr<Label>> m_Labels;
    std::unique_ptr<Label> m_More;   // "..." when there are rows below
    std::shared_ptr<Util::GameObject> m_Cursor;
    std::vector<std::string> m_Rows;
    int m_Selected = 0, m_First = 0;
    float m_Left = 0, m_Top = 0, m_RowHeight;
};

}  // namespace Ui
