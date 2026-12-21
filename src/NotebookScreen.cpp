#include "NotebookScreen.hpp"

#include "GameInput.hpp"
#include "Util/Keycode.hpp"

namespace {
constexpr float Z = 80.0f, LEFT = -560.0f, RIGHT = 20.0f, TOP = 300.0f;
}

NotebookScreen::NotebookScreen(std::shared_ptr<Util::Renderer> renderer, const Casebook& casebook)
    : m_Casebook(casebook),
      m_Page(Ui::Picture(*renderer, "/UI/PaperPage.png", 0, 0, Z)),
      m_Title(*renderer, 44, Z + 1),
      m_Name(*renderer, 34, Z + 1, 540),
      m_Text(*renderer, 28, Z + 1, 540, 40),
      m_Keys(*renderer, 22, Z + 1),
      m_List(*renderer, 28, Z + 1, 12, 40) {
    m_Title.Place(LEFT, TOP + 10);
    m_Name.Place(RIGHT, TOP - 72);
    m_Text.Place(RIGHT, TOP - 114);
    m_Keys.Place(LEFT, -288);
    m_List.Place(LEFT + 34, TOP - 74);
    m_Title.Set("Notebook");
    m_Keys.Set("Up / Down: choose     X: close");
}

void NotebookScreen::Open() {
    std::vector<std::string> names;
    for (const auto& id : m_Casebook.Clues()) names.push_back(m_Casebook.Info(id).name);
    m_List.Show(names, static_cast<int>(names.size()) - 1);   // the newest
    m_Page->SetVisible(true);
    for (Ui::Label* label : {&m_Title, &m_Name, &m_Text, &m_Keys}) label->SetVisible(true);
    ShowSelected();
}

void NotebookScreen::Close() {
    m_Page->SetVisible(false);
    for (Ui::Label* label : {&m_Title, &m_Name, &m_Text, &m_Keys}) label->SetVisible(false);
    m_List.Hide();
}

std::string NotebookScreen::Selected() const {
    const auto& clues = m_Casebook.Clues();
    return clues.empty() ? "" : clues[static_cast<size_t>(m_List.Selected())];
}

void NotebookScreen::ShowSelected() {
    const std::string id = Selected();
    m_Name.Set(id.empty() ? "Nothing yet." : m_Casebook.Info(id).name);
    m_Text.Set(id.empty() ? "Talk to people. Look at things. What matters gets written down here." : m_Casebook.Info(id).description);
}

bool NotebookScreen::Update() {
    if (m_List.Update()) ShowSelected();
    return GameInput::IsKeyDown(Util::Keycode::X) || GameInput::IsKeyDown(Util::Keycode::Z) ||
           GameInput::IsKeyDown(Util::Keycode::ESCAPE);
}

nlohmann::json NotebookScreen::State() const { return {{"clue", Selected()}}; }
