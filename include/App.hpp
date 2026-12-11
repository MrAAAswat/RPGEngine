#ifndef APP_HPP
#define APP_HPP

#include "pch.hpp"
#include "ActionRegistry.hpp"
#include "GameConfig.hpp"
#include "GameContext.hpp"
#include "InventoryMenu.hpp"
#include "Item.hpp"
#include "Map.hpp"
#include "Playtest.hpp"
#include "NPC.hpp"
#include "Player.hpp"
#include "SettingsMenu.hpp"
#include "ShopData.hpp"
#include "ShopMenu.hpp"
#include "StartMenu.hpp"
#include "TitleScreen.hpp"
#include "Util/BGM.hpp"
#include "Util/Text.hpp"

// One line of overworld dialogue.
struct DialogueLine {
    std::string text;

    DialogueLine(std::string line) : text(std::move(line)) {}   // implicit: plain text
    DialogueLine(const char* line) : text(line) {}
};

// App implements ActionScreen: the screen side of NPC actions (ActionRegistry),
// and PlaytestHost: what a play script can see and do (src/AppPlaytest.cpp).
class App : private ActionScreen, private PlaytestHost {
public:
    enum class State {
        START,
        UPDATE,
        TITLE,
        DIALOGUE,
        START_MENU,
        INVENTORY_MENU,
        SHOP,
        SETTINGS,
        END
    };

    State GetCurrentState() const { return m_CurrentState; }
    PlaytestHost& GetPlaytestHost() { return *this; }

    void Start();
    void Update();
    void ProcessTitleState();
    void End();

    std::vector<DialogueLine> m_CurrentDialogueLines;
    size_t m_CurrentDialogueIndex = 0;
    std::shared_ptr<StartMenu> m_StartMenu;

    void PlayBGM(const std::string& path, bool loop = true);
    std::string GetMapBGM(const std::string& mapPath);

private:
    std::shared_ptr<ShopMenu> m_ShopMenu;
    std::shared_ptr<SettingsMenu> m_SettingsMenu;
    ShopData m_CurrentShopData;   
    std::shared_ptr<Util::Renderer> m_Renderer;
    std::shared_ptr<Map> m_Map;
    std::shared_ptr<Util::GameObject> m_DialogueBoxUI;
    
    State m_CurrentState = State::START;
    std::shared_ptr<Player> m_Character;
    // Game state for rules and actions (flags, inventory, modules); wraps m_Character.
    std::unique_ptr<GameContext> m_Game;
    // NPC actions by name; handlers call back into App
    // through ActionScreen.
    ActionRegistry m_Actions;
    // The NPC whose dialogue is open; its action runs when the dialogue closes.
    // Weak: Map owns NPCs, and loading a level destroys them.
    std::weak_ptr<NPC> m_ActiveNPC;
    // --- Your UI components ---
    std::shared_ptr<Util::GameObject> m_DialogueUI;
    std::shared_ptr<Util::Text> m_DialogueText;
    
    // Submenus
    std::shared_ptr<InventoryMenu> m_InventoryMenu;

    std::shared_ptr<Util::BGM> m_BGM;
    std::string m_CurrentBGMPath;

    std::shared_ptr<TitleScreen> m_TitleScreen;
    int m_ActiveSaveSlot = -1;


    // ==========================================
    // RESTRUCTURING HELPER FUNCTIONS
    // ==========================================
    void InitSystems();
    void InitGameLoad(int slot = -1);
    void InitUI();
    void PerformQuickSave();

    // ---- NPC actions (src/AppDialogue.cpp) ----
    // Registers every action and reports npcs.json actions nobody handles.
    void InitActions();
    // Runs the action an NPC's dialogue ended with; sets m_CurrentState
    // (UPDATE unless the action opens something).
    void RunNpcAction(const ActionCall& call);
    // ActionScreen
    void OpenShop(const std::vector<ShopItem>& items) override;
    void Warp(const std::string& mapFile, int x, int y) override;
    // PlaytestHost (src/AppPlaytest.cpp)
    nlohmann::json Snapshot() const override;
    bool SaveScreenshot(const std::string& pngPath) override;
    std::string SetFlag(const std::string& name) override;
    std::string GiveItem(const std::string& name, int count) override;
    std::string RunAction(const ActionCall& call) override;

    // State Processing Delegates
    void ProcessDialogueState();
    void ProcessStartMenuState();
    void ProcessInventoryMenuState();

    // The bag: items by category (view only).
    void OpenBag();
    // ---- Dialogue (src/AppDialogue.cpp) ----
    // Opens the dialogue box on `lines`; `npc` runs its action when it closes
    // (nullptr: none). Shows the first line if there is one.
    void OpenDialogue(const std::vector<DialogueLine>& lines, std::shared_ptr<NPC> npc);
    // A plain message from a menu (no NPC action afterwards). Ignores no lines.
    void ShowDialogue(const std::vector<DialogueLine>& lines);
    void ShowDialogueLine();
    void SetDialogueText(const std::string& text);
    void ProcessOverworldUpdateState();
    void ProcessShopState();

    // Overworld sub-helpers
    void HandleOverworldInteraction(int checkX, int checkY);
    void HandleOverworldWarping();

    void HandleGlobalShortcuts();
    void OpenStartMenu();
    void CloseAllMenus();
    void ReturnToStartMenu();
};

#endif