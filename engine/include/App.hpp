#ifndef APP_HPP
#define APP_HPP

#include "pch.hpp"
#include <optional>
#include "Rules.hpp"
#include "ColorGradePass.hpp"
#include "ScreenTarget.hpp"
#include "Dialogue.hpp"
#include "DialogueScreen.hpp"
#include "EndingScreen.hpp"
#include "Story.hpp"
#include "Triggers.hpp"
#include "GameConfig.hpp"
#include "GameContext.hpp"
#include "GameDefinition.hpp"
#include "Zones.hpp"
#include "InventoryMenu.hpp"
#include "Item.hpp"
#include "KeptKey.hpp"
#include "Map.hpp"
#include "MapRenderer.hpp"
#include "MapEffectsPass.hpp"
#include "Lighting.hpp"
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

// App implements ActionScreen: the screen side of effects (Rules),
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
        SCREEN,     // one of the game's screens (m_Screen)
        END
    };

    State GetCurrentState() const { return m_CurrentState; }
    PlaytestHost& GetPlaytestHost() { return *this; }
    // For the developer overlay (DevOverlay): the game's state (null before
    // Start) and its rules.
    GameContext* Game() { return m_Game.get(); }
    const Rules& GetRules() const { return m_Rules; }
    // The colour grade drawn over each frame (main owns it); screenshots
    // check for missing textures in the frame before grading.
    void SetColorGradePass(const ColorGradePass* pass) { m_GradePass = pass; }
    // The virtual screen the frame is drawn into (main owns it); screenshots read it.
    void SetScreenTarget(const ScreenTarget* screen) { m_ScreenTarget = screen; }

    std::string Title() const { return m_Definition->Title(); }   // the game's
    void Start();
    // One frame as a script runs it: Step(), then Draw() unless the window was closed.
    void Update();
    // One fixed step of the game (1/60 s): input, the state machine, triggers,
    // NPCs and the map. False when the window was closed (nothing to draw).
    bool Step();
    // Draws the scene as the last step left it (any number of times).
    void Draw();
    void ProcessTitleState();
    void End();

    std::shared_ptr<StartMenu> m_StartMenu;

    void PlayBGM(const std::string& path, bool loop = true);
    std::string GetMapBGM(const std::string& mapPath);

private:
    std::shared_ptr<ShopMenu> m_ShopMenu;
    std::shared_ptr<SettingsMenu> m_SettingsMenu;
    ShopData m_CurrentShopData;   
    std::shared_ptr<Util::Renderer> m_Renderer;   // the screens, drawn over the map
    MapRenderer m_MapRenderer;                     // the map and the player (phase 36)
    MapEffectsPass m_MapEffects;                   // particles and lights over the map (phase 41)
    Lighting m_Lighting;                           // display.json "lighting": which maps are lit
    std::shared_ptr<Map> m_Map;
    State m_CurrentState = State::START;
    std::shared_ptr<Player> m_Character;
    // Game state for rules and actions (flags, inventory, modules); wraps m_Character.
    std::unique_ptr<GameContext> m_Game;
    // Conditions, effects and events by name; screen effects call back into
    // App through ActionScreen.
    Rules m_Rules;
    // triggers.json; a module of m_Game (which "once" triggers fired is saved).
    Triggers* m_Triggers = nullptr;
    Story* m_Story = nullptr;   // story.json's situations (SetUpGame adds the module)
    const ColorGradePass* m_GradePass = nullptr;
    const ScreenTarget* m_ScreenTarget = nullptr;
    // The NPC whose dialogue is open; its action runs when the dialogue closes.
    // Weak: Map owns NPCs, and loading a level destroys them.
    std::weak_ptr<NPC> m_ActiveNPC;
    // What the game adds to the engine, and its screens by name.
    std::unique_ptr<GameDefinition> m_Definition = MakeGame();
    std::map<std::string, std::unique_ptr<GameScreen>> m_Screens;
    static constexpr const char* ENDING_SCREEN = "ending";   // the engine's own among them
    std::string m_Screen;             // the open one
    bool m_ScreenFromMenu = false;    // closing it goes back to the start menu
    Zones m_Zones;   // zones.json
    KeptKey m_MenuKey, m_SaveKey;   // I and F, pressed in the middle of a step
    // Dialogue: the trees of dialogues.json, the one that is open, and its box.
    DialogueLibrary m_Dialogues;
    std::unique_ptr<DialogueRunner> m_Dialogue;
    std::unique_ptr<DialogueScreen> m_DialogueScreen;
    std::string m_NextDialogue;   // asked for by an effect that is still running
    std::vector<std::string> m_EndingsAsked;   // by the effect `ending`, in order
    EndingScreen* m_Endings = nullptr;         // one of m_Screens, for OpenAskedEndings

    // Submenus
    std::shared_ptr<InventoryMenu> m_InventoryMenu;

    std::shared_ptr<Util::BGM> m_BGM;
    std::string m_CurrentBGMPath;

    std::shared_ptr<TitleScreen> m_TitleScreen;
    int m_ActiveSaveSlot = -1;
    // The door the player went into a generated map by (GeneratedMaps::SafePlace).
    std::optional<GameConfig::WarpDestination> m_CameFrom;
    int m_StartMoney = 0;   // what a new player has


    // ==========================================
    // RESTRUCTURING HELPER FUNCTIONS
    // ==========================================
    void InitSystems();
    void InitGameLoad(int slot = -1);
    void InitUI();
    // Saves to the active slot (or the first free one); false if it failed.
    bool PerformQuickSave();

    // ---- Rules, effects and triggers (src/AppDialogue.cpp) ----
    // Registers the engine's and modules' rules, loads dialogues.json and triggers.json, and
    // gives the map its rules (which loads npcs.json). Logs content errors.
    void InitRules();
    // Runs effects (an NPC's "then", a script's "do"); sets m_CurrentState
    // (UPDATE unless an effect opens something) and shows any `say` lines.
    void RunEffects(const Effects& effects);
    // Runs triggers for the zones just entered and the events since the last call.
    // Only in the overworld: events from dialogue and menus wait until they close, and
    // so do those behind a trigger that opens a conversation, a shop or a screen.
    void ProcessEvents();
    // ActionScreen
    void OpenShop(const std::vector<ShopItem>& items) override;
    void Warp(const std::string& mapFile, int x, int y) override;
    void OpenScreen(const std::string& name) override;
    void StartDialogue(const std::string& id) override { m_NextDialogue = id; }   // opened when the effects are done
    void ShowEnding(const std::string& id) override { m_EndingsAsked.push_back(id); }   // opened when nothing else is
    // PlaytestHost (src/AppPlaytest.cpp)
    nlohmann::json Snapshot() const override;
    bool SaveScreenshot(const std::string& pngPath, int& missingTexturePixels) override;
    std::string Do(const nlohmann::json& effects) override;
    std::vector<std::string> CheckMap(const std::string& map) override;
    std::string Talk(int npc) override;
    std::string Interact(int x, int y) override;

    // State Processing Delegates
    void ProcessDialogueState();
    void ProcessStartMenuState();
    void ProcessInventoryMenuState();
    void ProcessScreenState();
    // The game is over: forgets the map and shows the title screen again.
    void ShowTitle();

    // The bag: items by category (view only).
    void OpenBag();
    // ---- Dialogue (src/AppDialogue.cpp) ----
    // Talks to an NPC: its lines or its dialogue tree; its "then" runs when it closes.
    void TalkTo(const std::shared_ptr<NPC>& npc);
    // A plain message (no NPC action afterwards). Ignores no lines.
    void ShowDialogue(const std::vector<std::string>& lines);
    // Shows what effects left to say, then the dialogue they asked for.
    void ShowResult(const EffectResult& result);
    // `tree`: the id of the dialogue that ended, "" for plain lines.
    void EndDialogue(const std::string& tree);
    // ProcessEvents, in the overworld at the start of a step. True if a trigger opened something.
    bool HandleWaitingEvents();
    void OpenAskedEndings();
    std::string WhyNotInOverworld() const;   // for the script's commands; "" in the overworld
    void ProcessOverworldUpdateState();
    void ProcessShopState();
    std::map<std::string, int> BagCounts() const;   // how many of each item the player has

    // Overworld sub-helpers
    void HandleOverworldInteraction(int checkX, int checkY);
    void HandleOverworldWarping();
    // After any map is loaded: the player stands at x,y of it, still, and its music plays.
    void ArriveAt(int x, int y);
    void ComeThroughDoor(int x, int y);   // ArriveAt, facing into the room
    void PlacePlayer(int x, int y);   // the same without the music (check_map only looks at maps)

    void HandleGlobalShortcuts();
    void OpenStartMenu();
    void CloseAllMenus();
    void ReturnToStartMenu();
};

#endif