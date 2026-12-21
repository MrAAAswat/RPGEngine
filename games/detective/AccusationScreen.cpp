#include "AccusationScreen.hpp"

#include "GameInput.hpp"
#include "Util/Keycode.hpp"

#include <algorithm>

// ---- The steps ----

void Accusation::Begin() {
    m_Step = Step::SUSPECT;
    m_Suspects = m_Case.Suspects(m_Rules, m_Game);
    m_Suspect = nullptr;
    m_Verdict = nullptr;
    m_Clues.clear();
}

std::vector<std::string> Accusation::Rows() const {
    std::vector<std::string> rows;
    if (m_Step == Step::SUSPECT) {
        for (const Suspect* s : m_Suspects) rows.push_back(s->name);
    } else if (m_Step == Step::CLUES) {
        for (const auto& clue : m_Casebook.Clues()) {
            const bool chosen = std::find(m_Clues.begin(), m_Clues.end(), clue) != m_Clues.end();
            rows.push_back((chosen ? "[x] " : "[  ] ") + m_Casebook.Info(clue).name);
        }
        rows.push_back("Accuse. This is what I have.");
    }
    return rows;
}

std::string Accusation::About(size_t row) const {
    if (m_Step == Step::SUSPECT) return row < m_Suspects.size() ? m_Suspects[row]->description : "I don't know anyone well enough to accuse them.";
    if (m_Step == Step::CLUES)
        return row < m_Casebook.Clues().size() ? m_Casebook.Info(m_Casebook.Clues()[row]).description
                                               : m_Suspect->name + ". Once it's said, it's said.";
    return "";
}

void Accusation::Choose(size_t row) {
    if (m_Step == Step::SUSPECT && row < m_Suspects.size()) {
        m_Suspect = m_Suspects[row];
        m_Step = Step::CLUES;
    } else if (m_Step == Step::CLUES && row < m_Casebook.Clues().size()) {
        const std::string& clue = m_Casebook.Clues()[row];
        const auto it = std::find(m_Clues.begin(), m_Clues.end(), clue);
        if (it != m_Clues.end()) m_Clues.erase(it);
        else if (static_cast<int>(m_Clues.size()) < m_Case.Definition().maxClues) m_Clues.push_back(clue);
    } else if (m_Step == Step::CLUES) {
        m_Verdict = &m_Case.Accuse(m_Game, m_Suspect->id, m_Clues);
        m_Step = Step::VERDICT;
    } else if (m_Step == Step::VERDICT) {
        m_Step = Step::DONE;
    }
}

void Accusation::Back() {
    if (m_Step == Step::SUSPECT) m_Step = Step::DONE;
    if (m_Step != Step::CLUES) return;   // what is said stays said
    m_Clues.clear();
    m_Suspect = nullptr;
    m_Step = Step::SUSPECT;
}

// ---- The picture ----

namespace {
constexpr float Z = 80.0f, LEFT = -560.0f, RIGHT = 60.0f, TOP = 300.0f;
}

AccusationScreen::AccusationScreen(std::shared_ptr<Util::Renderer> renderer, CaseFile& caseFile, const Casebook& casebook,
                                   const Rules& rules, GameContext& game)
    : m_Accusation(caseFile, casebook, rules, game),
      m_MaxClues(caseFile.Definition().maxClues),
      m_Page(Ui::Picture(*renderer, "/UI/PaperPage.png", 0, 0, Z)),
      m_Title(*renderer, 44, Z + 1, 1100),
      m_Hint(*renderer, 28, Z + 1, 1100),
      m_Text(*renderer, 28, Z + 1, 500, 40),
      m_Verdict(*renderer, 30, Z + 1, 1080, 40),
      m_Keys(*renderer, 22, Z + 1),
      m_List(*renderer, 28, Z + 1, 10, 40) {
    m_Title.Place(LEFT, TOP + 10);
    m_Hint.Place(LEFT, TOP - 74);
    m_Text.Place(RIGHT, TOP - 114);
    m_Verdict.Place(LEFT, TOP - 74);
    m_Keys.Place(LEFT, -288);
    m_List.Place(LEFT + 34, TOP - 114);
}

void AccusationScreen::Open() {
    m_Accusation.Begin();
    m_Page->SetVisible(true);
    for (Ui::Label* label : {&m_Title, &m_Hint, &m_Text, &m_Verdict, &m_Keys}) label->SetVisible(true);
    Refresh(0);
}

void AccusationScreen::Close() {
    m_Page->SetVisible(false);
    for (Ui::Label* label : {&m_Title, &m_Hint, &m_Text, &m_Verdict, &m_Keys}) label->SetVisible(false);
    m_List.Hide();
}

void AccusationScreen::Refresh(int selected) {
    using Step = Accusation::Step;
    const Step step = m_Accusation.Where();
    const auto rows = m_Accusation.Rows();
    m_List.Show(rows, selected);
    m_Text.Set(m_Accusation.About(static_cast<size_t>(m_List.Selected())));
    m_Verdict.Set("");
    if (step == Step::SUSPECT) {
        m_Title.Set("Who did it?");
        m_Hint.Set(rows.empty() ? "Not yet." : "Choose one.");
        m_Keys.Set(rows.empty() ? "X: not now" : "Up / Down: choose     Z: this one     X: not now");
    } else if (step == Step::CLUES) {
        m_Title.Set(m_Accusation.Accused()->name);
        m_Hint.Set("What proves it? Up to " + std::to_string(m_MaxClues) + " clues, " + std::to_string(m_Accusation.Chosen()) + " chosen.");
        m_Keys.Set("Up / Down: choose     Z: take it or put it back     X: someone else");
    } else if (step == Step::VERDICT) {
        const Ending& ending = *m_Accusation.Verdict();
        std::string text;
        for (const auto& line : ending.lines) text += line + "\n\n";
        m_Title.Set(ending.title);
        m_Hint.Set("");
        m_Verdict.Set(text);
        m_Keys.Set(ending.goOn ? "Z: go on" : "Z: the end");
    }
}

bool AccusationScreen::Update() {
    if (m_List.Update()) m_Text.Set(m_Accusation.About(static_cast<size_t>(m_List.Selected())));
    const auto before = m_Accusation.Where();
    const bool choose = GameInput::IsKeyDown(Util::Keycode::Z);
    if (choose) m_Accusation.Choose(static_cast<size_t>(m_List.Selected()));
    else if (GameInput::IsKeyDown(Util::Keycode::X) || GameInput::IsKeyDown(Util::Keycode::ESCAPE)) m_Accusation.Back();
    else return false;
    if (m_Accusation.Where() == Accusation::Step::DONE) return true;
    Refresh(m_Accusation.Where() == before ? m_List.Selected() : 0);
    return false;
}

nlohmann::json AccusationScreen::State() const {
    static const char* const steps[] = {"suspect", "clues", "verdict", "done"};
    const auto rows = m_Accusation.Rows();
    nlohmann::json state = {{"step", steps[static_cast<int>(m_Accusation.Where())]}, {"rows", rows}, {"row", nullptr}, {"title", nullptr}};
    if (!rows.empty()) state["row"] = rows[static_cast<size_t>(m_List.Selected())];
    if (m_Accusation.Verdict()) state["title"] = m_Accusation.Verdict()->title;
    return state;
}
