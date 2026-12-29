#include "SettingsMenu.hpp"
#include "ResourcePaths.hpp"
#include "UiWidgets.hpp"
#include "GameSettings.hpp"
#include "ResourceManager.hpp"
#include "GameInput.hpp"
#include "Util/Keycode.hpp"
#include "Util/Color.hpp"

// Not a constant: see App.cpp.
static std::string Font() { return ResourcePaths::Font("menu"); }

SettingsMenu::SettingsMenu(std::shared_ptr<Util::Renderer> renderer)
    : m_Renderer(std::move(renderer))
{
    m_Box = std::make_shared<Util::GameObject>();
    m_Box->SetDrawable(ResourceManager::GetImageStore().Get(ResourcePath("/UI/MenuBoxUI.png")));
    m_Box->m_Transform.scale = {1.4f, 0.6f};    // 480x560 -> 672x336
    m_Box->SetZIndex(Z_BOX);
    m_Renderer->AddChild(m_Box);

    m_TitleObj = MakeText(std::make_shared<Util::Text>(
        Font(), 36, "SETTINGS", Util::Color(50, 50, 50)), 0.0f, 120.0f);

    m_HintObj = MakeText(std::make_shared<Util::Text>(
        Font(), 18, "<- / -> : Adjust     Z / X : Close",
        Util::Color(110, 110, 110)), 0.0f, -125.0f);

    m_CursorObj = std::make_shared<Util::GameObject>();
    m_CursorObj->SetDrawable(ResourceManager::GetImageStore().Get(ResourcePath("/UI/Cursor.png")));
    m_CursorObj->m_Transform.scale = {2.5f, 2.5f};
    m_CursorObj->SetZIndex(Z_TEXT);
    m_Renderer->AddChild(m_CursorObj);

    // Add new settings here; give each a case in ChangeSetting/ValueString.
    m_Rows.push_back({Setting::VOLUME, "Volume", nullptr, nullptr});
    m_Rows.push_back({Setting::FULLSCREEN, "Fullscreen", nullptr, nullptr});
    m_Rows.push_back({Setting::VSYNC, "Vsync", nullptr, nullptr});
    m_Rows.push_back({Setting::SCALE, "Picture", nullptr, nullptr});

    for (size_t i = 0; i < m_Rows.size(); ++i) {
        auto& row = m_Rows[i];
        row.text = std::make_shared<Util::Text>(Font(), 28, " ", Util::Color(50, 50, 50));
        row.obj  = MakeText(row.text, 0.0f, ROW_START_Y - i * ROW_SPACING);
    }

    SetAllVisible(false);
}

std::shared_ptr<Util::GameObject> SettingsMenu::MakeText(std::shared_ptr<Util::Text> text,
                                                         float x, float y) {
    auto obj = std::make_shared<Util::GameObject>();
    obj->SetDrawable(text);
    obj->SetZIndex(Z_TEXT);
    obj->m_Transform.translation = Ui::TextAt("menu", x, y, text->GetSize());
    m_Renderer->AddChild(obj);
    return obj;
}

void SettingsMenu::Open() {
    m_Open = true;
    m_Cursor = 0;
    m_SkipFirstFrame = true;
    RefreshRows();
    SetAllVisible(true);
}

void SettingsMenu::Close() {
    m_Open = false;
    SetAllVisible(false);
    GameSettings::Save();
}

void SettingsMenu::SetAllVisible(bool visible) {
    m_Box->SetVisible(visible);
    m_TitleObj->SetVisible(visible);
    m_HintObj->SetVisible(visible);
    m_CursorObj->SetVisible(visible);
    for (auto& row : m_Rows) row.obj->SetVisible(visible);
}

bool SettingsMenu::Update() {
    if (!m_Open) return false;
    if (m_SkipFirstFrame) { m_SkipFirstFrame = false; return false; }

    namespace Input = GameInput;
    using Util::Keycode;
    const int count = static_cast<int>(m_Rows.size());

    if (Input::IsKeyDown(Keycode::UP) || Input::IsKeyDown(Keycode::W)) {
        m_Cursor = (m_Cursor - 1 + count) % count;
        RefreshRows();
    } else if (Input::IsKeyDown(Keycode::DOWN) || Input::IsKeyDown(Keycode::S)) {
        m_Cursor = (m_Cursor + 1) % count;
        RefreshRows();
    }

    if (Input::IsKeyDown(Keycode::LEFT) || Input::IsKeyDown(Keycode::A)) {
        ChangeSetting(m_Rows[m_Cursor].id, -1);
        RefreshRows();
    } else if (Input::IsKeyDown(Keycode::RIGHT) || Input::IsKeyDown(Keycode::D)) {
        ChangeSetting(m_Rows[m_Cursor].id, +1);
        RefreshRows();
    }

    if (Input::IsKeyDown(Keycode::Z) || Input::IsKeyDown(Keycode::RETURN) ||
        Input::IsKeyDown(Keycode::X) || Input::IsKeyDown(Keycode::ESCAPE)) {
        Close();
        return true;
    }
    return false;
}

void SettingsMenu::ChangeSetting(Setting id, int direction) {
    switch (id) {
        case Setting::VOLUME:
            GameSettings::SetVolume(GameSettings::GetVolume() + direction * VOLUME_STEP);
            break;
        case Setting::FULLSCREEN:
        case Setting::VSYNC:
        case Setting::SCALE: {   // two values each: either arrow switches
            DisplaySettings d = GameSettings::Display();
            if (id == Setting::FULLSCREEN) d.fullscreen = !d.fullscreen;
            else if (id == Setting::VSYNC) d.vsync = !d.vsync;
            else d.scale = d.scale == ScaleMode::FIT ? ScaleMode::INTEGER : ScaleMode::FIT;
            GameSettings::SetDisplay(d);
            break;
        }
    }
}

std::string SettingsMenu::ValueString(Setting id) const {
    switch (id) {
        case Setting::VOLUME: {
            int vol = GameSettings::GetVolume();
            int filled = vol / VOLUME_STEP;
            std::string bar = "[" + std::string(filled, '#') +
                              std::string(100 / VOLUME_STEP - filled, '-') + "]";
            return "< " + bar + " " + std::to_string(vol) + "% >";
        }
        case Setting::FULLSCREEN: return GameSettings::Display().fullscreen ? "< On >" : "< Off >";
        case Setting::VSYNC:      return GameSettings::Display().vsync ? "< On >" : "< Off >";
        case Setting::SCALE:
            return GameSettings::Display().scale == ScaleMode::FIT ? "< Fill the window >" : "< Sharp pixels >";
    }
    return "";
}

void SettingsMenu::RefreshRows() {
    for (size_t i = 0; i < m_Rows.size(); ++i) {
        auto& row = m_Rows[i];
        row.text->SetText(row.label + "     " + ValueString(row.id));
        const glm::vec2 size = row.text->GetSize();
        row.obj->m_Transform.translation = Ui::TextAt("menu", ROW_LEFT_X + size.x / 2.0f, ROW_START_Y - static_cast<float>(i) * ROW_SPACING, size);
    }
    float y = m_Rows[m_Cursor].obj->m_Transform.translation.y;
    m_CursorObj->m_Transform.translation = {ROW_LEFT_X - 30.0f, y + 3.0f};
}
