#include "LedgerScreen.hpp"

#include "GameInput.hpp"
#include "Util/Keycode.hpp"

namespace {
constexpr float Z = 80.0f, LEFT = -560.0f, RIGHT = 60.0f, TOP = 300.0f;
const char* const BLANK = "...";
}  // namespace

LedgerScreen::LedgerScreen(std::shared_ptr<Util::Renderer> renderer, const LostProperty& lost, const GameContext& game)
    : m_Lost(lost), m_Game(game),
      m_Page(Ui::Picture(*renderer, "/UI/PaperPage.png", 0, 0, Z)),
      m_Title(*renderer, 44, Z + 1),
      m_Name(*renderer, 34, Z + 1, 500),
      m_Text(*renderer, 28, Z + 1, 500, 40),
      m_Keys(*renderer, 22, Z + 1),
      m_List(*renderer, 28, Z + 1, 8, 40) {
    m_Title.Place(LEFT, TOP + 10);
    m_Name.Place(RIGHT, TOP - 72);
    m_Text.Place(RIGHT, TOP - 114);
    m_Keys.Place(LEFT, -288);
    m_List.Place(LEFT + 34, TOP - 74);
    m_Title.Set("Night ledger");
    m_Keys.Set("Up / Down: choose     X: close");
}

std::string LedgerScreen::Where(const LostThing& thing) const {
    if (const WaitingPerson* p = m_Lost.Person(m_Lost.HolderOf(thing.item))) return "With " + p->name + ".";
    return m_Game.ItemCount(thing.item) > 0 ? "With you." : "";
}

void LedgerScreen::Open() {
    m_Page->SetVisible(true);
    for (Ui::Label* label : {&m_Title, &m_Name, &m_Text, &m_Keys}) label->SetVisible(true);
    std::vector<std::string> rows;
    for (const auto& t : m_Lost.Things()) rows.push_back(Where(t).empty() ? BLANK : t.item);
    m_List.Show(rows);
    ShowSelected();
}

void LedgerScreen::Close() {
    m_Page->SetVisible(false);
    for (Ui::Label* label : {&m_Title, &m_Name, &m_Text, &m_Keys}) label->SetVisible(false);
    m_List.Hide();
}

void LedgerScreen::ShowSelected() {
    const LostThing& thing = m_Lost.Things()[static_cast<size_t>(m_List.Selected())];
    const std::string where = Where(thing);
    m_Name.Set(where.empty() ? "Not found yet." : thing.item);
    m_Text.Set(where.empty() ? "The line has been ruled. Nobody has filled it in." : thing.about + "\n\n" + where);
}

bool LedgerScreen::Update() {
    using Util::Keycode;
    if (m_List.Update()) ShowSelected();
    return GameInput::IsKeyDown(Keycode::X) || GameInput::IsKeyDown(Keycode::Z) || GameInput::IsKeyDown(Keycode::ESCAPE);
}

nlohmann::json LedgerScreen::State() const {
    nlohmann::json where = nlohmann::json::array();
    for (const auto& t : m_Lost.Things()) where.push_back(Where(t));
    return {{"row", m_List.Selected()}, {"where", where}};
}
