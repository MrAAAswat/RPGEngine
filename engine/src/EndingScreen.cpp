#include "EndingScreen.hpp"

#include "GameInput.hpp"
#include "TextWrap.hpp"
#include "Util/Keycode.hpp"

namespace {
constexpr float Z = 80.0f, LEFT = -520.0f, TITLE_TOP = 310.0f, TEXT_TOP = 230.0f, KEYS_TOP = -288.0f;
constexpr float TEXT_WIDTH = 1040.0f, ROW = 40.0f;   // a row on each of PaperPage.png's ruled lines
constexpr int TITLE_SIZE = 44, TEXT_SIZE = 32, KEYS_SIZE = 22;
constexpr size_t ROWS = 12;   // from TEXT_TOP down to just above the keys
}  // namespace

EndingScreen::EndingScreen(std::shared_ptr<Util::Renderer> renderer, Story& story, const Rules& rules, const GameContext& game)
    : m_Story(story), m_Rules(rules), m_Game(game),
      m_Back(Ui::Picture(*renderer, "/UI/PaperPage.png", 0, 0, Z)),
      m_Title(*renderer, TITLE_SIZE, Z + 1, TEXT_WIDTH),
      m_Text(*renderer, TEXT_SIZE, Z + 1, 0, ROW),
      m_Keys(*renderer, KEYS_SIZE, Z + 1) {
    m_Title.Place(LEFT, TITLE_TOP);
    m_Text.Place(LEFT, TEXT_TOP);
    m_Keys.Place(LEFT, KEYS_TOP);
}

bool EndingScreen::Prepare(const std::vector<std::string>& asked) {
    const auto endings = Endings::ToShow(m_Story, asked);
    m_Sheets = Endings::Sheets(endings, m_Rules, m_Game, ROWS, [](const std::string& text) {
        return WrapText(text, TEXT_WIDTH, [](const std::string& s) { return Ui::TextWidth(s, TEXT_SIZE); });
    });
    for (const StoryEnding* e : endings) m_Story.MarkShown(e->id);
    return !m_Sheets.empty();
}

void EndingScreen::Open() {
    m_Page = 0;
    m_Back->SetVisible(true);
    for (Ui::Label* label : {&m_Title, &m_Text, &m_Keys}) label->SetVisible(true);
    ShowPage();
}

void EndingScreen::Close() {
    m_Back->SetVisible(false);
    for (Ui::Label* label : {&m_Title, &m_Text, &m_Keys}) label->SetVisible(false);
}

void EndingScreen::ShowPage() {
    if (m_Page >= m_Sheets.size()) return;
    const EndingSheet& sheet = m_Sheets[m_Page];
    std::string text;
    for (const auto& row : sheet.rows) text += (text.empty() ? "" : "\n") + (row.empty() ? " " : row);
    m_Title.Set(sheet.title);
    m_Text.Set(text);
    m_Keys.Set(sheet.over && m_Page + 1 == m_Sheets.size() ? "Z: the end" : "Z: go on");
}

bool EndingScreen::Update() {
    if (!GameInput::IsKeyDown(Util::Keycode::Z)) return false;
    if (m_Page + 1 >= m_Sheets.size()) return true;
    ++m_Page;
    ShowPage();
    return false;
}

nlohmann::json EndingScreen::State() const {
    if (m_Page >= m_Sheets.size()) return nlohmann::json::object();
    const EndingSheet& sheet = m_Sheets[m_Page];
    return {{"id", sheet.id}, {"title", sheet.title}, {"lines", sheet.rows}, {"page", m_Page}, {"pages", m_Sheets.size()}, {"over", sheet.over}};
}
