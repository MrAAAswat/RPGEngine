#pragma once
// The title page: the saves, a new game, and the settings.
#include "GameDefinition.hpp"
#include "UiWidgets.hpp"

#include <memory>
#include <string>
#include <vector>

class TitleScreen {
public:
    TitleScreen(std::shared_ptr<Util::Renderer> renderer, const GameDefinition& game);   // `game` outlives it

    void Load();     // reads the save files and shows the page
    void Update();   // once per frame while it is open
    void Hide();

    bool IsConfirmed() const { return m_Confirmed; }
    int GetSelectedSlot() const;   // -1 = new game
    bool IsSettingsRequested() const { return m_SettingsRequested; }

private:
    struct Slot {
        bool exists = false;
        std::string path, map, about;
    };
    Slot Read(const std::string& path) const;
    void Show(int selected);
    void Refresh();   // the texts for the chosen row

    const GameDefinition& m_Game;
    std::vector<Slot> m_Slots;
    bool m_Confirmed = false, m_SettingsRequested = false, m_Deleting = false;
    std::shared_ptr<Util::GameObject> m_Page;
    Ui::Label m_Title, m_Name, m_Text, m_Keys;
    Ui::List m_List;
};
