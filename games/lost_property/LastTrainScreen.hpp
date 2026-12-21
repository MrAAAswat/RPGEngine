#pragma once
// The ending: everybody goes past in a lit window with what they were given,
// and then there is the one thing left over.
#include "GameScreen.hpp"
#include "LostProperty.hpp"
#include "UiWidgets.hpp"

class LastTrainScreen : public GameScreen {
public:
    LastTrainScreen(std::shared_ptr<Util::Renderer> renderer, const LostProperty& lost);
    void Open() override;
    void Close() override;
    bool Update() override;   // Z turns the page
    bool EndsGame() const override { return true; }
    nlohmann::json State() const override;

private:
    void ShowPage();

    std::shared_ptr<Util::Renderer> m_Renderer;
    const LostProperty& m_Lost;
    size_t m_Page = 0;   // one per person, then the last one
    std::shared_ptr<Util::GameObject> m_Back, m_Window, m_Portrait;
    Ui::Label m_Title, m_Text, m_Keys;
};
