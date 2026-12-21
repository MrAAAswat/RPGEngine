#pragma once
// The accusation: pick a suspect, pick the clues that prove it, read what
// comes of it. Made of Accusation (the steps, no SDL) and its picture.
#include "CaseFile.hpp"
#include "GameScreen.hpp"
#include "UiWidgets.hpp"

class Accusation {
public:
    enum class Step { SUSPECT, CLUES, VERDICT, DONE };

    Accusation(CaseFile& caseFile, const Casebook& casebook, const Rules& rules, GameContext& game)
        : m_Case(caseFile), m_Casebook(casebook), m_Rules(rules), m_Game(game) {}

    void Begin();
    Step Where() const { return m_Step; }
    std::vector<std::string> Rows() const;   // what can be chosen now
    std::string About(size_t row) const;     // what is known about a row
    void Choose(size_t row);                 // a suspect; a clue (on or off) or "Accuse"; the verdict's one row
    void Back();                             // one step back; from the first, out
    size_t Chosen() const { return m_Clues.size(); }
    const Suspect* Accused() const { return m_Suspect; }
    const Ending* Verdict() const { return m_Verdict; }

private:
    CaseFile& m_Case;
    const Casebook& m_Casebook;
    const Rules& m_Rules;
    GameContext& m_Game;
    Step m_Step = Step::SUSPECT;
    std::vector<const Suspect*> m_Suspects;
    const Suspect* m_Suspect = nullptr;
    std::vector<std::string> m_Clues;   // chosen
    const Ending* m_Verdict = nullptr;
};

class AccusationScreen : public GameScreen {
public:
    AccusationScreen(std::shared_ptr<Util::Renderer> renderer, CaseFile& caseFile, const Casebook& casebook, const Rules& rules,
                     GameContext& game);
    void Open() override;
    void Close() override;
    bool Update() override;
    bool EndsGame() const override { return m_Accusation.Verdict() && !m_Accusation.Verdict()->goOn; }
    nlohmann::json State() const override;

private:
    void Refresh(int selected);
    Accusation m_Accusation;
    int m_MaxClues;
    std::shared_ptr<Util::GameObject> m_Page;
    Ui::Label m_Title, m_Hint, m_Text, m_Verdict, m_Keys;
    Ui::List m_List;
};
