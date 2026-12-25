#ifndef SETTINGS_MENU_HPP
#define SETTINGS_MENU_HPP

#include "Util/GameObject.hpp"
#include "Util/Renderer.hpp"
#include "Util/Text.hpp"
#include <memory>
#include <string>
#include <vector>

// Overlay panel for adjusting GameSettings. Usable from the title screen and
// from the in-game start menu.
//   UP/DOWN : pick a setting      LEFT/RIGHT : change it
//   Z / X / ESC : close (settings are saved on close)
class SettingsMenu {
public:
    explicit SettingsMenu(std::shared_ptr<Util::Renderer> renderer);

    void Open();
    void Close();
    bool IsOpen() const { return m_Open; }

    // Call every frame while open. Returns true on the frame the menu closes.
    bool Update();

private:
    enum class Setting { VOLUME, FULLSCREEN, VSYNC, SCALE };

    struct Row {
        Setting id;
        std::string label;
        std::shared_ptr<Util::Text>       text;
        std::shared_ptr<Util::GameObject> obj;
    };

    void RefreshRows();
    void ChangeSetting(Setting id, int direction);
    std::string ValueString(Setting id) const;
    void SetAllVisible(bool visible);
    std::shared_ptr<Util::GameObject> MakeText(std::shared_ptr<Util::Text> text,
                                               float x, float y);

    // Engine clips z outside [-100, 100]; stay above the start menu (90-93).
    static constexpr float Z_BOX  = 97.0f;
    static constexpr float Z_TEXT = 98.0f;
    static constexpr float ROW_START_Y  = 66.0f;
    static constexpr float ROW_SPACING  = 42.0f;
    static constexpr float ROW_LEFT_X   = -260.0f;
    static constexpr int   VOLUME_STEP  = 10;

    std::shared_ptr<Util::Renderer> m_Renderer;
    bool m_Open = false;
    int  m_Cursor = 0;
    bool m_SkipFirstFrame = false;   // ignore the key press that opened us

    std::shared_ptr<Util::GameObject> m_Box;
    std::shared_ptr<Util::GameObject> m_TitleObj;
    std::shared_ptr<Util::GameObject> m_HintObj;
    std::shared_ptr<Util::GameObject> m_CursorObj;
    std::vector<Row> m_Rows;
};

#endif
