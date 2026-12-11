#ifndef APP_HPP
#define APP_HPP

#include "pch.hpp"
#include "Player.hpp"
#include "StartMenu.hpp"
#include "BattleUI.hpp"
#include "InventoryMenu.hpp"
#include "PokemonMenu.hpp"
#include "Map.hpp"
#include "GameConfig.hpp"
#include "Util/Text.hpp"
#include "ShopMenu.hpp"
#include "PCMenu.hpp"
#include "SettingsMenu.hpp"
#include "ShopData.hpp"
#include "TrainerDatabase.hpp"
#include "MoveDatabase.hpp"
#include "TitleScreen.hpp"
#include "Item.hpp"
#include "NPC.hpp"
#include "Util/BGM.hpp"
#include "GameContext.hpp"


// One line of overworld dialogue. Most are text; the other kinds run when the
// line is reached (after a Rare Candy outside battle).
struct DialogueLine {
    enum class Kind {
        Text,       // show `text`
        LearnMove,  // party member `partyIndex` wants to learn `text` but knows 4 moves
        Evolve,     // party member `partyIndex` evolves now
    };
    Kind kind = Kind::Text;
    std::string text;
    int partyIndex = -1;

    DialogueLine(std::string line) : text(std::move(line)) {}   // implicit: plain text
    DialogueLine(const char* line) : text(line) {}
    static DialogueLine LearnMove(int partyIndex, std::string move) {
        DialogueLine l(std::move(move));
        l.kind = Kind::LearnMove;
        l.partyIndex = partyIndex;
        return l;
    }
    static DialogueLine Evolve(int partyIndex) {
        DialogueLine l("");
        l.kind = Kind::Evolve;
        l.partyIndex = partyIndex;
        return l;
    }
};

struct InteractionResult {
    std::vector<std::string> dialogueLines; 
    std::string specialAction;              
};

class App {
public:
    enum class State {
        START,
        UPDATE,
        TITLE,
        DIALOGUE,         
        START_MENU,       
        POKEMON_MENU,     
        INVENTORY_MENU,
        BATTLE,
        SHOP,
        PC,
        SETTINGS,
        END
    };

    State GetCurrentState() const { return m_CurrentState; }
    
    std::shared_ptr<Util::GameObject> m_StartMenuBoxUI;
    std::shared_ptr<Util::GameObject> m_StartMenuCursorUI;
    std::shared_ptr<Util::GameObject> m_StartMenuTextUI;

    void Start();
    void Update();
    void ProcessTitleState();
    void End();

    std::vector<DialogueLine> m_CurrentDialogueLines;
    size_t m_CurrentDialogueIndex = 0;
    std::shared_ptr<StartMenu> m_StartMenu;
    bool JustFinishedMoving() const { return m_JustFinishedMoving; }
    bool IsUsableOverworld(const std::string& itemName) {
    static const std::unordered_set<std::string> usable = {
        "Potion", "Potion1", "Super Potion", "Hyper Potion", "Max Potion",
        "Antidote", "Paralyze Heal", "Burn Heal", "Ice Heal", "Awakening"
    };
    return usable.count(itemName) > 0;
    }

    void PlayBGM(const std::string& path, bool loop = true);
    std::string GetMapBGM(const std::string& mapPath);

private:
    void ValidTask();
    int m_SwapIndex = -1;

    // Item chosen in the overworld bag, waiting for a target Pokemon.
    std::string m_PendingFieldItem;
    // Overworld "forget a move?" prompt (Rare Candy outside battle).
    struct FieldLearnPrompt {
        bool active   = false;
        bool choosing = false;   // false: Yes/No question, true: picking a move
        std::shared_ptr<Pokemon> target;
        std::string move;
        int cursor = 0;
    } m_FieldLearn;
    
    std::shared_ptr<ShopMenu> m_ShopMenu;
    std::shared_ptr<PCMenu> m_PCMenu;
    std::shared_ptr<SettingsMenu> m_SettingsMenu;
    ShopData m_CurrentShopData;   
    std::shared_ptr<Util::Renderer> m_Renderer;
    std::shared_ptr<Map> m_Map;
    std::shared_ptr<Util::GameObject> m_DialogueBoxUI;
    
    State m_CurrentState = State::START;
    bool m_JustFinishedMoving = false;
    std::shared_ptr<Player> m_Character;
    // Game state for rules and actions (flags, inventory, modules); wraps m_Character.
    std::unique_ptr<GameContext> m_Game;
    // The NPC whose dialogue is open; its action runs when the dialogue closes.
    // Weak: Map owns NPCs, and loading a level destroys them.
    std::weak_ptr<NPC> m_ActiveNPC;
    // --- Your UI components ---
    std::shared_ptr<Util::GameObject> m_DialogueUI;
    std::shared_ptr<Util::Text> m_DialogueText;
    
    // Submenus
    std::shared_ptr<InventoryMenu> m_InventoryMenu;
    std::shared_ptr<PokemonMenu> m_PokemonMenu;
    std::shared_ptr<BattleUI> m_BattleUI;
    
    std::string m_PendingRewardItem;
    int         m_PendingRewardQty   = 0;
    int         m_PendingRewardMoney = 0;
    std::string m_PendingBattleFlag;
    ItemCategory m_PendingRewardCategory = ItemCategory::GENERAL;
    // NEW: Handles the in-dialogue starter selection
    bool m_PendingStarterConfirm = false;
    std::shared_ptr<Pokemon> m_StarterToGive;
    std::string m_PendingStarterSpecies;

    std::shared_ptr<Util::BGM> m_BGM;
    std::string m_CurrentBGMPath;


    std::string m_LastHealMapPath;
    int         m_LastHealX = -1;
    int         m_LastHealY = -1;
    bool        m_HasHealLocation = false;
    bool m_IsItemTargeting = false;
    std::string m_TargetItemName;
    std::shared_ptr<TitleScreen> m_TitleScreen;
    int m_ActiveSaveSlot = -1;


    // ==========================================
    // RESTRUCTURING HELPER FUNCTIONS
    // ==========================================
    void InitSystems();
    void InitGameLoad(int slot = -1);
    void InitUI();
    void PerformQuickSave();

    // What an NPC does after its dialogue, copied out of the NPC before
    // m_ActiveNPC is released.
    struct NpcActionRequest {
        NPCAction action = NPCAction::NONE;
        std::string data;           // item, starter species, warp "<map> <x> <y>", ...
        std::string flag;           // story flag the action sets
        ItemCategory category = ItemCategory::GENERAL;
        std::vector<std::shared_ptr<Pokemon>> party;   // BATTLE
        std::string rewardItem;                        // BATTLE
        ItemCategory rewardCategory = ItemCategory::GENERAL;
        int rewardQty = 0;
        int rewardMoney = 0;
        std::vector<ShopItem> shopItems;               // SHOP
    };
    static NpcActionRequest TakeNpcAction(NPC& npc);
    // Runs the action; sets m_CurrentState (UPDATE unless the action opens something).
    void RunNpcAction(const NpcActionRequest& request);
    void HandleHealAction(const NpcActionRequest& request);
    void HandleShopAction(const NpcActionRequest& request);
    void HandleGiveItemAction(const NpcActionRequest& request);
    void HandleBattleAction(const NpcActionRequest& request);
    void HandleCheckItemAction(const NpcActionRequest& request);
    void HandleWarpAction(const NpcActionRequest& request);
    void HandleSelectStarterAction(const NpcActionRequest& request);
    void HandleBuyPokemonAction(const NpcActionRequest& request);
    // "Do you want to choose X?" after SELECT_STARTER: Z gives it, X declines.
    void ProcessStarterConfirm();

    // State Processing Delegates
    void ProcessDialogueState();
    void ProcessStartMenuState();
    void ProcessPokemonMenuState();
    void ProcessInventoryMenuState();

    // Overworld item use: bag -> choose a Pokemon -> dialogue with the result.
    void OpenBag();
    void UseFieldItem(int partyIndex);
    // ---- Dialogue (src/AppDialogue.cpp) ----
    // Opens the dialogue box on `lines`; `npc` runs its action when it closes
    // (nullptr: none). Shows the first line if there is one.
    void OpenDialogue(const std::vector<DialogueLine>& lines, std::shared_ptr<NPC> npc);
    // A plain message from a menu (no NPC action afterwards). Ignores no lines.
    void ShowDialogue(const std::vector<DialogueLine>& lines);
    void ShowDialogueLine();
    void SetDialogueText(const std::string& text);
    void ShowFieldLearnPrompt();
    void ProcessFieldLearnPrompt();
    void ProcessOverworldUpdateState();
    void ProcessBattleState();
    void ProcessShopState();

    // Overworld sub-helpers
    void HandleOverworldInteraction(int checkX, int checkY);
    void HandleOverworldWarping();
    void HandleOverworldEncounters();

    std::shared_ptr<Pokemon> GenerateWildPokemon(const std::string& mapPath);
    
    void HandleGlobalShortcuts();
    void OpenStartMenu();
    void CloseAllMenus();
    void ReturnToStartMenu();
};

#endif