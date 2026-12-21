#include "NotebookScreen.hpp"

#include "GameInput.hpp"
#include "Util/Keycode.hpp"

namespace {
constexpr float Z = 80.0f, LEFT = -560.0f, RIGHT = 20.0f, TOP = 300.0f;
}

NotebookScreen::NotebookScreen(std::shared_ptr<Util::Renderer> renderer, const Casebook& casebook, const CaseFile& caseFile,
                               const Rules& rules, const GameContext& game)
    : m_Casebook(casebook), m_Case(caseFile), m_Rules(rules), m_Game(game),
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
}

void NotebookScreen::Open() {
    m_Page->SetVisible(true);
    for (Ui::Label* label : {&m_Title, &m_Name, &m_Text, &m_Keys}) label->SetVisible(true);
    ShowPage(false);
}

void NotebookScreen::ShowPage(bool people) {
    m_People = people;
    m_Entries.clear();
    if (people)
        for (const Suspect* s : m_Case.Suspects(m_Rules, m_Game)) m_Entries.push_back({s->id, s->name, s->description});
    else
        for (const auto& id : m_Casebook.Clues()) m_Entries.push_back({id, m_Casebook.Info(id).name, m_Casebook.Info(id).description});
    std::vector<std::string> names;
    for (const auto& e : m_Entries) names.push_back(e.name);
    m_List.Show(names, people ? 0 : static_cast<int>(names.size()) - 1);   // the newest clue
    m_Title.Set(people ? "Notebook: people" : "Notebook: clues");
    m_Keys.Set(std::string("Up / Down: choose     Left / Right: ") + (people ? "clues" : "people") + "     X: close");
    ShowSelected();
}

void NotebookScreen::Close() {
    m_Page->SetVisible(false);
    for (Ui::Label* label : {&m_Title, &m_Name, &m_Text, &m_Keys}) label->SetVisible(false);
    m_List.Hide();
}

void NotebookScreen::ShowSelected() {
    if (m_Entries.empty()) {
        m_Name.Set("Nothing yet.");
        m_Text.Set(m_People ? "Nobody here worth writing down." : "Talk to people. Look at things. What matters gets written down here.");
        return;
    }
    const Entry& entry = m_Entries[static_cast<size_t>(m_List.Selected())];
    m_Name.Set(entry.name);
    m_Text.Set(entry.text);
}

bool NotebookScreen::Update() {
    using Util::Keycode;
    if (m_List.Update()) ShowSelected();
    if (GameInput::IsKeyDown(Keycode::LEFT) || GameInput::IsKeyDown(Keycode::RIGHT)) ShowPage(!m_People);
    return GameInput::IsKeyDown(Keycode::X) || GameInput::IsKeyDown(Keycode::Z) || GameInput::IsKeyDown(Keycode::ESCAPE);
}

nlohmann::json NotebookScreen::State() const {
    return {{"page", m_People ? "people" : "clues"},
            {"entry", m_Entries.empty() ? "" : m_Entries[static_cast<size_t>(m_List.Selected())].id}};
}
