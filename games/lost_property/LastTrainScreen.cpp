#include "LastTrainScreen.hpp"

#include "GameInput.hpp"
#include "Util/Keycode.hpp"

namespace {
constexpr float Z = 80.0f, WINDOW_X = -370.0f, WINDOW_Y = 10.0f, TEXT_X = -90.0f;
}

LastTrainScreen::LastTrainScreen(std::shared_ptr<Util::Renderer> renderer, const LostProperty& lost)
    : m_Renderer(renderer), m_Lost(lost),
      m_Back(Ui::Picture(*renderer, "/UI/PaperPage.png", 0, 0, Z)),
      m_Window(Ui::Picture(*renderer, "/UI/TrainWindow.png", WINDOW_X, WINDOW_Y, Z + 1)),
      m_Title(*renderer, 44, Z + 3),
      m_Text(*renderer, 32, Z + 3, 640, 46),
      m_Keys(*renderer, 22, Z + 3) {
    m_Title.Place(-560, 310);
    m_Text.Place(TEXT_X, 170);
    m_Keys.Place(-560, -288);
}

void LastTrainScreen::Open() {
    m_Page = 0;
    m_Back->SetVisible(true);
    m_Window->SetVisible(true);
    for (Ui::Label* label : {&m_Title, &m_Text, &m_Keys}) label->SetVisible(true);
    ShowPage();
}

void LastTrainScreen::Close() {
    m_Back->SetVisible(false);
    m_Window->SetVisible(false);
    for (Ui::Label* label : {&m_Title, &m_Text, &m_Keys}) label->SetVisible(false);
    if (m_Portrait) m_Renderer->RemoveChild(m_Portrait);
    m_Portrait = nullptr;
}

void LastTrainScreen::ShowPage() {
    if (m_Portrait) m_Renderer->RemoveChild(m_Portrait);
    m_Portrait = nullptr;
    std::string picture;
    if (m_Page < m_Lost.People().size()) {
        const WaitingPerson& person = m_Lost.People()[m_Page];
        const std::string held = m_Lost.HeldBy(person.id);
        const LostThing* thing = m_Lost.Thing(held);
        if (held.empty() || held != person.away) picture = "/npcs/" + person.texture + (thing ? "_" + thing->look : "") + "_Down.png";
        m_Title.Set("The 11:56");
        m_Text.Set(thing ? person.leaves.at(held) : "...");
        m_Keys.Set("Z: go on");
    } else if (const LostThing* left = m_Lost.Left()) {
        std::string text;
        for (const auto& line : left->kept) text += line + "\n\n";
        picture = "/props/" + left->look + ".png";
        m_Title.Set("Left over: " + left->item);
        m_Text.Set(text);
        m_Keys.Set("Z: the end");
    }
    if (picture.empty()) return;
    m_Portrait = Ui::Picture(*m_Renderer, picture, WINDOW_X, WINDOW_Y - 6, Z + 2);
    m_Portrait->m_Transform.scale = {10.0f, 10.0f};
    m_Portrait->SetVisible(true);
}

bool LastTrainScreen::Update() {
    if (!GameInput::IsKeyDown(Util::Keycode::Z)) return false;
    if (m_Page >= m_Lost.People().size()) return true;
    ++m_Page;
    ShowPage();
    return false;
}

nlohmann::json LastTrainScreen::State() const {
    const bool last = m_Page >= m_Lost.People().size();
    const LostThing* left = m_Lost.Left();
    return {{"page", m_Page}, {"empty_window", m_Portrait == nullptr}, {"left", last && left ? nlohmann::json(left->item) : nlohmann::json()}};
}
