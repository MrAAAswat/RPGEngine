#pragma once
// The notebook: the clues found so far and, on a second page, the people in
// the case, with what is written about the chosen one.
#include "Casebook.hpp"
#include "CaseFile.hpp"
#include "GameScreen.hpp"
#include "UiWidgets.hpp"

class NotebookScreen : public GameScreen {
public:
    NotebookScreen(std::shared_ptr<Util::Renderer> renderer, const Casebook& casebook, const CaseFile& caseFile, const Rules& rules,
                   const GameContext& game);
    void Open() override;
    void Close() override;
    bool Update() override;   // X, Z or Esc closes it
    nlohmann::json State() const override;

private:
    struct Entry {
        std::string id, name, text;
    };
    void ShowPage(bool people);
    void ShowSelected();

    const Casebook& m_Casebook;
    const CaseFile& m_Case;
    const Rules& m_Rules;
    const GameContext& m_Game;
    bool m_People = false;
    std::vector<Entry> m_Entries;   // of the page that is open
    std::shared_ptr<Util::GameObject> m_Page;
    Ui::Label m_Title, m_Name, m_Text, m_Keys;
    Ui::List m_List;
};
