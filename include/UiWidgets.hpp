#pragma once
// Small pieces that screens are made of: a picture, a block of text placed by
// its top left corner, and a list with a cursor. Positions are screen units:
// (0, 0) is the middle of the 1280 x 720 window, Y up.
#include "Util/GameObject.hpp"
#include "Util/Renderer.hpp"
#include "Util/Text.hpp"

#include <memory>
#include <string>
#include <vector>

namespace Ui {

// An image from Resources (a path like "/UI/PaperPage.png"), centred on (x, y). Hidden at first.
std::shared_ptr<Util::GameObject> Picture(Util::Renderer& renderer, const std::string& path, float x, float y, float z);

class Label {
public:
    // Dark text; `width` > 0 wraps it.
    Label(Util::Renderer& renderer, int fontSize, float z, float width = 0);
    void Set(const std::string& text);
    void Place(float left, float top);
    void SetVisible(bool visible);
    float Height() const { return m_Text->GetSize().y; }

private:
    void Move();
    std::shared_ptr<Util::GameObject> m_Object;
    std::shared_ptr<Util::Text> m_Text;
    std::string m_Content;
    int m_FontSize;
    float m_Width;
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
