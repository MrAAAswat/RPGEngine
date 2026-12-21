#pragma once
// The notebook: the clues found so far, and what is written about the chosen one.
#include "Casebook.hpp"
#include "GameScreen.hpp"
#include "UiWidgets.hpp"

class NotebookScreen : public GameScreen {
public:
    NotebookScreen(std::shared_ptr<Util::Renderer> renderer, const Casebook& casebook);
    void Open() override;
    void Close() override;
    bool Update() override;   // X, Z or Esc closes it
    nlohmann::json State() const override;

private:
    void ShowSelected();
    std::string Selected() const;   // the clue under the cursor; "" if there are none

    const Casebook& m_Casebook;
    std::shared_ptr<Util::GameObject> m_Page;
    Ui::Label m_Title, m_Name, m_Text, m_Keys;
    Ui::List m_List;
};
