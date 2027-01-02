#include "SettingsMenu.hpp"
#include "GameInput.hpp"
#include "GameSettings.hpp"
#include "ResourcePaths.hpp"
#include "Util/Color.hpp"
#include "Util/Keycode.hpp"

namespace {
// Not constants: see App.cpp.
std::string Font() { return ResourcePaths::Font("menu"); }
Util::Color Ink() { return Util::Color(50, 50, 50); }
Util::Color Faint() { return Util::Color(105, 105, 105); }
Util::Color Empty() { return Util::Color(50, 50, 50, 36); }   // a choice or a step that doesn't hold
}  // namespace

SettingsMenu::SettingsMenu(std::shared_ptr<Util::Renderer> renderer)
    : m_Renderer(std::move(renderer)), m_Accent(Ui::MainColor("/UI/Cursor.png", Ink())) {
    const float light = 0.299f * m_Accent.r + 0.587f * m_Accent.g + 0.114f * m_Accent.b;
    m_OnAccent = light > 150.0f ? Ink() : Util::Color(255, 255, 255);

    MakeBlock(0, 0, 1280, 720, Z_SHADE, Util::Color(0, 0, 0, 120));   // the screen behind steps back
    for (auto& piece : Ui::Panel(*m_Renderer, "/UI/MenuBoxUI.png", 0, 0, WIDTH, HEIGHT, Z_BOX)) m_Objects.push_back(piece);
    Put(MakeText("Settings", 36, Ink()), LEFT, HEIGHT / 2 - 52, -1);
    MakeBlock(0, HEIGHT / 2 - 84, RIGHT - LEFT, 3, Z_BLOCK, Ink());

    m_Band = MakeBlock(0, 0, RIGHT - LEFT + 72, ROW_HEIGHT + 12, Z_BAND, Util::Color(50, 50, 50, 22)).object;
    m_CursorObj = Ui::Picture(*m_Renderer, "/UI/Cursor.png", 0, 0, Z_TEXT);
    m_CursorObj->m_Transform.scale = {2.0f, 2.0f};
    m_Objects.push_back(m_CursorObj);

    // Add new settings here; give each a case in Chosen and Choose.
    AddRow(Setting::VOLUME, "Volume", {}, {"Music and sounds."});
    AddRow(Setting::FULLSCREEN, "Screen", {"Window", "Fullscreen"},
           {"The game in a window. F11 switches too, at any time.", "The game on the whole screen. F11 switches too, at any time."});
    AddRow(Setting::SCALE, "Picture", {"Fill", "Sharp pixels"},
           {"As large as fits.", "Every pixel the same size, with black around the picture where it doesn't fit."});
    AddRow(Setting::VSYNC, "Vsync", {"On", "Off"},
           {"Waits for the screen, so the picture never tears.", "Doesn't wait for the screen. The picture may tear."});

    m_About = MakeText(" ", 20, Ink());
    MakeBlock(0, -HEIGHT / 2 + 66, RIGHT - LEFT, 1, Z_BLOCK, Faint());
    Put(MakeText("Up / Down: choose     Left / Right: change     X: back", 18, Faint()), LEFT, -HEIGHT / 2 + 42, -1);
    SetAllVisible(false);
}

void SettingsMenu::AddRow(Setting id, const std::string& label, const std::vector<std::string>& choices,
                          const std::vector<std::string>& about) {
    const float y = ROW_TOP - static_cast<float>(m_Rows.size()) * ROW_SPACING;
    Put(MakeText(label, 28, Ink()), LEFT, y, -1);
    Row row{id, about, {}, {}};
    if (choices.empty()) {   // ten steps, and the percentage after them
        for (int i = 0; i < 100 / VOLUME_STEP; ++i)
            row.blocks.push_back(MakeBlock(CHOICES + 14 + static_cast<float>(i) * 36, y, 28, 26, Z_BLOCK, Empty()));
        row.choices.push_back(MakeText(" ", 24, Ink()));
    }
    const float width = choices.empty() ? 0 : (RIGHT - CHOICES - 8) / static_cast<float>(choices.size());
    for (size_t i = 0; i < choices.size(); ++i) {
        const float x = CHOICES + width / 2 + static_cast<float>(i) * (width + 8);
        row.blocks.push_back(MakeBlock(x, y, width, ROW_HEIGHT, Z_BLOCK, Empty()));
        row.choices.push_back(MakeText(choices[i], 24, Ink()));
        Put(row.choices.back(), x, y, 0);
    }
    m_Rows.push_back(std::move(row));
}

SettingsMenu::Words SettingsMenu::MakeText(const std::string& words, int size, const Util::Color& color) {
    Words made{std::make_shared<Util::Text>(Font(), size, words, color), std::make_shared<Util::GameObject>()};
    made.object->SetDrawable(made.text);
    made.object->SetZIndex(Z_TEXT);
    m_Renderer->AddChild(made.object);
    m_Objects.push_back(made.object);
    return made;
}

void SettingsMenu::Put(const Words& words, float x, float y, int side) {
    const glm::vec2 size = words.text->GetSize();
    words.object->m_Transform.translation = Ui::OnPixels(side < 0 ? x + size.x / 2.0f : x, y, size);
}

SettingsMenu::Block SettingsMenu::MakeBlock(float x, float y, float width, float height, float z, const Util::Color& color) {
    Block made{std::make_shared<Ui::Fill>(color), std::make_shared<Util::GameObject>()};
    made.object->SetDrawable(made.fill);
    made.object->SetZIndex(z);
    made.object->m_Transform.scale = {width, height};
    made.object->m_Transform.translation = Ui::OnPixels(x, y, {width, height});
    m_Renderer->AddChild(made.object);
    m_Objects.push_back(made.object);
    return made;
}

void SettingsMenu::Open() {
    m_Open = true;
    m_Cursor = 0;
    m_SkipFirstFrame = true;
    Refresh();
    SetAllVisible(true);
}

void SettingsMenu::Close() {
    m_Open = false;
    SetAllVisible(false);
    GameSettings::Save();
}

void SettingsMenu::SetAllVisible(bool visible) {
    for (auto& object : m_Objects) object->SetVisible(visible);
}

bool SettingsMenu::Update() {
    if (!m_Open) return false;
    if (m_SkipFirstFrame) { m_SkipFirstFrame = false; return false; }

    using GameInput::IsKeyDown;
    using Util::Keycode;
    const int count = static_cast<int>(m_Rows.size());
    if (IsKeyDown(Keycode::X) || IsKeyDown(Keycode::ESCAPE)) {
        Close();
        return true;
    }

    if (IsKeyDown(Keycode::UP) || IsKeyDown(Keycode::W)) m_Cursor = (m_Cursor - 1 + count) % count;
    else if (IsKeyDown(Keycode::DOWN) || IsKeyDown(Keycode::S)) m_Cursor = (m_Cursor + 1) % count;

    const Setting id = m_Rows[m_Cursor].id;
    const int way = IsKeyDown(Keycode::LEFT) || IsKeyDown(Keycode::A) ? -1 : IsKeyDown(Keycode::RIGHT) || IsKeyDown(Keycode::D) ? 1 : 0;
    if (id == Setting::VOLUME) {
        if (way) GameSettings::SetVolume(GameSettings::GetVolume() + way * VOLUME_STEP);
    } else if (way) {
        Choose(id, way > 0 ? 1 : 0);
    } else if (IsKeyDown(Keycode::Z) || IsKeyDown(Keycode::RETURN)) {
        Choose(id, 1 - Chosen(id));
    }
    Refresh();   // also what F11 changed
    return false;
}

int SettingsMenu::Chosen(Setting id) {
    const DisplaySettings& d = GameSettings::Display();
    switch (id) {
        case Setting::VOLUME:     return 0;
        case Setting::FULLSCREEN: return d.fullscreen ? 1 : 0;
        case Setting::SCALE:      return d.scale == ScaleMode::INTEGER ? 1 : 0;
        case Setting::VSYNC:      return d.vsync ? 0 : 1;
    }
    return 0;
}

void SettingsMenu::Choose(Setting id, int choice) {
    if (choice == Chosen(id)) return;
    DisplaySettings d = GameSettings::Display();
    switch (id) {
        case Setting::VOLUME:     return;
        case Setting::FULLSCREEN: d.fullscreen = choice == 1; break;
        case Setting::SCALE:      d.scale = choice == 1 ? ScaleMode::INTEGER : ScaleMode::FIT; break;
        case Setting::VSYNC:      d.vsync = choice == 0; break;
    }
    GameSettings::SetDisplay(d);
}

void SettingsMenu::Refresh() {
    for (size_t r = 0; r < m_Rows.size(); ++r) {
        auto& row = m_Rows[r];
        const float y = ROW_TOP - static_cast<float>(r) * ROW_SPACING;
        const bool volume = row.id == Setting::VOLUME;
        const int on = volume ? GameSettings::GetVolume() / VOLUME_STEP : Chosen(row.id);
        for (size_t i = 0; i < row.blocks.size(); ++i)
            row.blocks[i].fill->SetColor((volume ? static_cast<int>(i) < on : static_cast<int>(i) == on) ? m_Accent : Empty());
        if (volume) {
            row.choices[0].text->SetText(std::to_string(GameSettings::GetVolume()) + "%");
            Put(row.choices[0], CHOICES + 372, y, -1);
        } else {
            for (size_t i = 0; i < row.choices.size(); ++i) row.choices[i].text->SetColor(static_cast<int>(i) == on ? m_OnAccent : Ink());
        }
        if (static_cast<int>(r) == m_Cursor) {
            m_Band->m_Transform.translation = {0, y};
            m_CursorObj->m_Transform.translation = {LEFT - 20, y};
            m_About.text->SetText(row.about[row.about.size() > 1 ? static_cast<size_t>(on) : 0]);
            Put(m_About, LEFT, -HEIGHT / 2 + 94, -1);
        }
    }
}
