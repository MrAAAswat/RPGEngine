#ifndef SETTINGS_MENU_HPP
#define SETTINGS_MENU_HPP

#include "UiWidgets.hpp"
#include "Util/GameObject.hpp"
#include "Util/Renderer.hpp"
#include "Util/Text.hpp"
#include <memory>
#include <string>
#include <vector>

// Overlay panel for adjusting GameSettings. Usable from the title screen and
// from the in-game start menu.
//   UP/DOWN : pick a setting      LEFT/RIGHT : the choice to the left or right
//   Z / ENTER : the other choice  X / ESC : close (settings are saved on close)
// Every choice is on the screen, the one that holds filled in; under the rows
// is what the picked one does. The colours are the game's own: its panel
// (UI/MenuBoxUI.png) and its cursor's.
class SettingsMenu {
public:
    explicit SettingsMenu(std::shared_ptr<Util::Renderer> renderer);

    void Open();
    void Close();
    bool IsOpen() const { return m_Open; }

    // Call every frame while open. Returns true on the frame the menu closes.
    bool Update();

private:
    enum class Setting { VOLUME, FULLSCREEN, SCALE, VSYNC };

    struct Words {
        std::shared_ptr<Util::Text> text;
        std::shared_ptr<Util::GameObject> object;
    };
    struct Block {
        std::shared_ptr<Ui::Fill> fill;
        std::shared_ptr<Util::GameObject> object;
    };
    struct Row {
        Setting id;
        std::vector<std::string> about;   // under the rows while it is picked: one for each choice
        std::vector<Block> blocks;        // the volume's steps, or a box for each choice
        std::vector<Words> choices;       // the words in the boxes; the volume's percentage
    };

    void AddRow(Setting id, const std::string& label, const std::vector<std::string>& choices, const std::vector<std::string>& about);
    void Refresh();
    // Which choice holds: 0 (left) or 1 (right); the volume: 0.
    static int Chosen(Setting id);
    static void Choose(Setting id, int choice);
    void SetAllVisible(bool visible);
    Words MakeText(const std::string& words, int size, const Util::Color& color);
    void Put(const Words& words, float x, float y, int side);   // side -1: x is its left edge, 0: its middle
    Block MakeBlock(float x, float y, float width, float height, float z, const Util::Color& color);

    // Engine clips z outside [-100, 100]; stay above the start menu (90-93).
    static constexpr float Z_SHADE = 95.0f, Z_BOX = 96.0f, Z_BAND = 97.0f, Z_BLOCK = 98.0f, Z_TEXT = 99.0f;
    static constexpr float WIDTH = 840.0f, HEIGHT = 460.0f;
    static constexpr float LEFT = -360.0f, RIGHT = 360.0f, CHOICES = -110.0f;   // where the labels and the choices begin
    static constexpr float ROW_TOP = 88.0f, ROW_SPACING = 58.0f, ROW_HEIGHT = 40.0f;
    static constexpr int VOLUME_STEP = 10;

    std::shared_ptr<Util::Renderer> m_Renderer;
    bool m_Open = false;
    int m_Cursor = 0;
    bool m_SkipFirstFrame = false;   // ignore the key press that opened us

    Util::Color m_Accent, m_OnAccent;   // the cursor's colour, and what can be read on it
    std::vector<std::shared_ptr<Util::GameObject>> m_Objects;   // everything, to show and hide
    std::shared_ptr<Util::GameObject> m_CursorObj, m_Band;
    Words m_About;
    std::vector<Row> m_Rows;
};

#endif
