#pragma once
// The dialogue box and its choice menu: draws a DialogueRunner and reads its keys.
#include "Dialogue.hpp"
#include "UiWidgets.hpp"

class DialogueScreen {
public:
    explicit DialogueScreen(std::shared_ptr<Util::Renderer> renderer);

    // Draws what the runner says is on screen now; hides everything if it isn't active.
    void Show(const DialogueRunner& runner);
    void Hide();
    // Z: next line, or pick the option under the cursor. Up/Down: move it. X:
    // the last option while showing something. True if the runner went on.
    bool Update(DialogueRunner& runner);
    int Selected() const { return m_Options.Selected(); }

private:
    static constexpr int MAX_ROWS = 7;
    std::shared_ptr<Util::GameObject> m_Box, m_Top, m_Bottom;
    std::vector<std::shared_ptr<Util::GameObject>> m_RowBacks;
    Ui::Label m_Line;
    Ui::List m_Options;
};
