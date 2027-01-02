#pragma once
// The pages of the endings asked for (story.json, the effect `ending`), on the
// paper page: Z turns them. After the last one the game is over, or the player
// goes on. App opens it, as soon as nothing else is open; no game names it.
#include "Endings.hpp"
#include "GameScreen.hpp"
#include "UiWidgets.hpp"

#include <memory>
#include <string>
#include <vector>

class EndingScreen : public GameScreen {
public:
    EndingScreen(std::shared_ptr<Util::Renderer> renderer, Story& story, const Rules& rules, const GameContext& game);

    // Chooses what Open will show of the endings asked for, by what holds now, and
    // remembers each `once` ending among them as shown. False: nothing is to be shown.
    bool Prepare(const std::vector<std::string>& asked);

    void Open() override;
    void Close() override;
    bool Update() override;
    bool EndsGame() const override { return !m_Sheets.empty() && m_Sheets.back().over; }
    // id, title, lines (the rows shown), page (from 0), pages, over (this ending ends the game).
    nlohmann::json State() const override;

private:
    void ShowPage();

    Story& m_Story;
    const Rules& m_Rules;
    const GameContext& m_Game;
    std::vector<EndingSheet> m_Sheets;
    size_t m_Page = 0;
    std::shared_ptr<Util::GameObject> m_Back;
    Ui::Label m_Title, m_Text, m_Keys;
};
