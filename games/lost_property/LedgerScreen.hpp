#pragma once
// The ledger: the five things, where each is now, and what is known about it.
#include "GameScreen.hpp"
#include "LostProperty.hpp"
#include "UiWidgets.hpp"

class LedgerScreen : public GameScreen {
public:
    LedgerScreen(std::shared_ptr<Util::Renderer> renderer, const LostProperty& lost, const GameContext& game);
    void Open() override;
    void Close() override;
    bool Update() override;   // X, Z or Esc closes it
    nlohmann::json State() const override;

private:
    // Where a thing is, for the reader: "with the boy", "on you", or "" if it hasn't turned up.
    std::string Where(const LostThing& thing) const;
    void ShowSelected();

    const LostProperty& m_Lost;
    const GameContext& m_Game;
    std::shared_ptr<Util::GameObject> m_Page;
    Ui::Label m_Title, m_Name, m_Text, m_Keys;
    Ui::List m_List;
};
