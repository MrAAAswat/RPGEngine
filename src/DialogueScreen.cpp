#include "DialogueScreen.hpp"

#include "GameInput.hpp"
#include "Util/Keycode.hpp"

namespace {
// The choice menu stands on the dialogue box, at the right.
constexpr float MENU_X = 290.0f, MENU_BOTTOM = -210.0f, ROW = 40.0f, EDGE = 12.0f, MENU_WIDTH = 680.0f;
constexpr float Z = 9.0f;
}  // namespace

DialogueScreen::DialogueScreen(std::shared_ptr<Util::Renderer> renderer)
    : m_Line(*renderer, 30, Z + 1, 1200.0f), m_Options(*renderer, 28, Z + 1, MAX_ROWS, ROW) {
    m_Box = Ui::Picture(*renderer, "/UI/BWTextBox3.png", 0, -288, Z);
    m_Top = Ui::Picture(*renderer, "/UI/ChoiceTop.png", MENU_X, 0, Z);
    m_Bottom = Ui::Picture(*renderer, "/UI/ChoiceBottom.png", MENU_X, MENU_BOTTOM + EDGE / 2, Z);
    for (int i = 0; i < MAX_ROWS; ++i)
        m_RowBacks.push_back(Ui::Picture(*renderer, "/UI/ChoiceRow.png", MENU_X, MENU_BOTTOM + EDGE + ROW * (static_cast<float>(i) + 0.5f), Z));
    m_Line.Place(-600, -243);
}

void DialogueScreen::Show(const DialogueRunner& runner) {
    if (!runner.Active()) {
        Hide();
        return;
    }
    m_Box->SetVisible(true);
    m_Line.Set(runner.Line());
    m_Line.SetVisible(true);

    m_Options.Show(runner.Options());
    const int rows = m_Options.VisibleCount();
    const float top = MENU_BOTTOM + EDGE + ROW * static_cast<float>(rows);
    m_Options.Place(MENU_X - MENU_WIDTH / 2 + 52, top - 5);
    m_Top->SetVisible(rows > 0);
    m_Bottom->SetVisible(rows > 0);
    m_Top->m_Transform.translation.y = top + EDGE / 2;
    for (int i = 0; i < MAX_ROWS; ++i) m_RowBacks[static_cast<size_t>(i)]->SetVisible(i < rows);
}

void DialogueScreen::Hide() {
    m_Box->SetVisible(false);
    m_Line.SetVisible(false);
    m_Options.Hide();
    m_Top->SetVisible(false);
    m_Bottom->SetVisible(false);
    for (auto& row : m_RowBacks) row->SetVisible(false);
}

bool DialogueScreen::Update(DialogueRunner& runner) {
    const auto& options = runner.Options();
    if (!options.empty()) m_Options.Update();
    if (runner.Presenting() && GameInput::IsKeyDown(Util::Keycode::X)) {
        runner.Choose(options.size() - 1);
    } else if (GameInput::IsKeyDown(Util::Keycode::Z)) {
        if (options.empty()) runner.Advance();
        else runner.Choose(static_cast<size_t>(m_Options.Selected()));
    } else {
        return false;
    }
    Show(runner);
    return true;
}
