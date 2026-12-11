#include "App.hpp"
#include "ResourcePaths.hpp"
#include <fstream>
#include <nlohmann/json.hpp>
#include "GameConfig.hpp"
#include "Prop.hpp"
#include "SaveSystem.hpp"
#include "TypeChart.hpp"
#include "Util/Input.hpp"
#include "Util/Keycode.hpp"
#include "Util/Logger.hpp"
#include "Util/Text.hpp"
#include <iostream>
#include "StartMenu.hpp"
#include "InventoryMenu.hpp"
#include "PokemonMenu.hpp"
#include "RandomEncounters.hpp"
#include "ResourceManager.hpp"
#include "PokemonDatabase.hpp"
#include "MapGenerator.hpp"
#include "BattleAnimation.hpp"
#include "ItemDatabase.hpp"
#include "ItemHelper.hpp"
#include "BattleManager.hpp"
#include <sstream>
#include "TitleScreen.hpp"
#include "GameSettings.hpp"

const std::string RES      = ResourcePaths::Root();
const std::string MAP_DIR  = RES + "/maps/";

// ==========================================
// CORE LIFECYCLE
// ==========================================

void App::Start() {
    LOG_INFO("Start Game");

    // 1. Initialise engine and UI subsystems FIRST
    InitSystems();
    InitUI();

    // 2. Create and show the title / load-game screen
    m_TitleScreen = std::make_shared<TitleScreen>(m_Renderer);
    m_TitleScreen->Load();
    m_Renderer->AddChild(m_TitleScreen);

    // 3. Start in TITLE state – InitGameLoad() will be called later after the player chooses a slot
    m_CurrentState = State::TITLE;
}

void App::Update() {
    if (Util::Input::IfExit()) {
        m_CurrentState = State::END;
        return;
    }

    HandleGlobalShortcuts();

    // Handle QuickSave trigger
    if (Util::Input::IsKeyDown(Util::Keycode::F) && m_CurrentState == State::UPDATE) {
        PerformQuickSave();
    }

    // Main State Machine routing
    switch (m_CurrentState) {
        case State::START:            break;
        case State::DIALOGUE:         ProcessDialogueState();       break;
        case State::START_MENU:       ProcessStartMenuState();      break;
        case State::TITLE:            ProcessTitleState();          break;
        case State::INVENTORY_MENU:   ProcessInventoryMenuState();  break;
        case State::POKEMON_MENU:     ProcessPokemonMenuState();    break;
        case State::UPDATE:           ProcessOverworldUpdateState(); break;
        case State::BATTLE:           ProcessBattleState();         break;
        case State::SHOP:             ProcessShopState();           break;
        case State::PC:
            if (m_PCMenu->Update()) m_CurrentState = State::UPDATE;
            break;
        case State::SETTINGS:
            if (m_SettingsMenu->Update()) ReturnToStartMenu();
            break;
        case State::END:              break;
    }

    if (m_CurrentState != State::TITLE) {
        m_Map->Update();
    }
    m_Renderer->Update();
}

void App::End() {
    LOG_TRACE("End");
}

// ==========================================
// INITIALIZATION HELPERS
// ==========================================

void App::InitSystems() {
    // Saves and settings now live in the per-user folder; bring over any
    // from the working directory (where older versions wrote them).
    ResourcePaths::MigrateLegacyUserFiles();

    MoveDatabase::Init();
    TypeChart::Init();
    PokemonDatabase::Init();
    TrainerDatabase::Init();
    ItemDatabase::Load(ResourcePath("/data/items.json"));
    srand(static_cast<unsigned int>(time(nullptr)));
    
    m_Renderer = std::make_shared<Util::Renderer>();
    m_Map = std::make_shared<Map>();
    m_Map->SetInteractionCallback([this](const std::shared_ptr<NPC>& npc) {
        m_Character->StopMoving();
        npc->FaceToward(m_Character->GetGridX(), m_Character->GetGridY());
        const auto lines = npc->Interact(*m_Character);
        OpenDialogue(std::vector<DialogueLine>(lines.begin(), lines.end()), npc);
    });
    m_Map->SetRenderer(m_Renderer); 
    m_PokemonMenu = std::make_shared<PokemonMenu>(m_Renderer);
    m_Character = std::make_shared<Player>(0.0f, 0.0f);
    m_Game = std::make_unique<GameContext>(*m_Character);
    InitActions();
    m_Map->SetPlayer(m_Character.get());
    m_Renderer->AddChild(m_Character); 

    m_BGM = std::make_shared<Util::BGM>(RES + "/audio/bgm/Route 1.mp3");
    m_CurrentBGMPath = "";
    GameSettings::Load();   // restores + applies the saved volume

    m_SettingsMenu = std::make_shared<SettingsMenu>(m_Renderer);

    m_BattleUI = std::make_shared<BattleUI>(m_Renderer);  
    
    try {
        AnimationLibrary::Get().LoadFromJson(RES + "/data/TEST.json"); 
    } catch (const std::exception& e) {
        LOG_ERROR("JSON Error: {}", e.what());
    }

    m_InventoryMenu = std::make_shared<InventoryMenu>(m_Renderer);
    m_BattleUI->SetInventoryMenu(m_InventoryMenu);
    m_BattleUI->SetPlayer(m_Character);
    
}

// App.cpp — implementation
void App::InitGameLoad(int slot) {
    // Start from a clean slate; LoadGame fills these back in from the save.
    m_Game->ClearFlags();

    m_Map->LoadConnections(ResourcePath("/maps/connections.txt"));

    // Build the save-file path for the selected slot.
    // slot == -1 means New Game (no file to load).
    std::string savePath = "";
    if (slot >= 0) {
        savePath = SaveSystem::SlotPath(slot);
    }

    SaveSystem::GameState loadedState;
    bool loaded = false;

    if (!savePath.empty()) {
        loaded = SaveSystem::LoadGame(loadedState, savePath);
    }

    if (loaded) {
        GameConfig::LootedItems    = loadedState.lootedItems;
        m_Character->SetMoney(loadedState.money);
        m_Map->LoadLevel(loadedState.mapPath);
        m_Character->SetGridPosition(loadedState.gridX, loadedState.gridY);
        m_Map->WarpTo(loadedState.gridX, loadedState.gridY);
        m_Character->SetDirection(
            static_cast<Character::Direction>(loadedState.direction));
        m_Character->SetInventory(loadedState.inventory);
        for (const auto& pkmn : loadedState.party) {
            m_Character->AddPokemon(pkmn);
        }
        m_Character->GetPCBox() = loadedState.pcBox;
        m_LastHealMapPath = loadedState.lastHealMapPath;
        m_LastHealX       = loadedState.lastHealX;
        m_LastHealY       = loadedState.lastHealY;
        m_Game->LoadModules(loadedState.modules);
        m_ActiveSaveSlot  = slot;   // remember which file to overwrite on save
    } else {
        // New Game defaults
        GameConfig::LootedItems.clear();
        m_Map->LoadLevel(MAP_DIR + "PlayerHouse2F");
        m_Character->SetGridPosition(3, 5);
        m_Map->WarpTo(3, 5);
        m_LastHealMapPath = "";
        m_LastHealX = m_LastHealY = -1;
        m_Game->ResetModules();
        m_ActiveSaveSlot = slot; // could be -1 until the player first saves
    }
    PlayBGM(GetMapBGM(m_Map->GetCurrentLevelPath()));
}

void App::InitUI() {
    m_DialogueBoxUI = std::make_shared<Util::GameObject>();
    auto boxImage = ResourceManager::GetImageStore().Get(ResourcePath("/UI/BWTextBox3.png"));    
    m_DialogueBoxUI->SetDrawable(boxImage);
    m_DialogueBoxUI->SetZIndex(9.0f); 
    m_DialogueBoxUI->SetVisible(false);
    m_DialogueBoxUI->m_Transform.scale = {1.0f, 1.0f};          
    m_DialogueBoxUI->m_Transform.translation = {0.0f, -288.0f};

    m_DialogueUI = std::make_shared<Util::GameObject>();
    m_DialogueText = std::make_shared<Util::Text>(
        ResourcePath("/Fonts/power clear.ttf"), 30, "...", Util::Color(50, 50, 50)
    );
    m_DialogueUI->SetDrawable(m_DialogueText);
    m_DialogueUI->SetZIndex(10.0f);  
    m_DialogueUI->SetVisible(false);
    m_DialogueUI->m_Transform.translation = {-600.0f, -260.0f};

    m_StartMenu = std::make_shared<StartMenu>(m_Renderer);
    
    m_Renderer->AddChild(m_DialogueBoxUI);
    m_Renderer->AddChild(m_DialogueUI);
    m_ShopMenu = std::make_shared<ShopMenu>(m_Renderer);
    m_PCMenu = std::make_shared<PCMenu>(m_Renderer);
}

void App::PerformQuickSave() {
    // If we started a New Game and never saved, auto‑pick a free slot.
    if (m_ActiveSaveSlot < 0) {
        // Find the first empty slot by checking file existence.
        for (int i = 0; i < SaveSystem::MAX_SAVE_SLOTS; ++i) {
            std::string path = SaveSystem::SlotPath(i);
            if (!std::filesystem::exists(path)) {
                m_ActiveSaveSlot = i;
                break;
            }
        }
        // If all slots are full, just overwrite slot 0.
        if (m_ActiveSaveSlot < 0)
            m_ActiveSaveSlot = 0;
    }

    // Build the correct file path for the current slot.
    std::string savePath = SaveSystem::SlotPath(m_ActiveSaveSlot);

    SaveSystem::GameState current;
    current.money           = m_Character->GetMoney();
    current.mapPath         = m_Map->GetCurrentLevelPath();
    current.gridX           = m_Character->GetGridX();
    current.gridY           = m_Character->GetGridY();
    current.direction       = static_cast<int>(m_Character->GetFacingDirection());
    current.inventory       = m_Character->GetInventory();
    current.lootedItems     = GameConfig::LootedItems;
    current.party           = m_Character->GetParty();
    current.pcBox           = m_Character->GetPCBox();
    current.lastHealMapPath = m_LastHealMapPath;
    current.lastHealX       = m_LastHealX;
    current.lastHealY       = m_LastHealY;
    current.modules         = m_Game->SaveModules();

    SaveSystem::SaveGame(current, savePath);   // <-- uses the slot path

    LOG_INFO("Game saved to slot {} → {}", m_ActiveSaveSlot, savePath);
}

// ==========================================
// STATE MACHINE EXECUTION FUNCTIONS
// ==========================================

void App::ProcessBattleState() {
    
    m_BattleUI->Update();

    
    if (!m_BattleUI->IsBattleOver() && !Util::Input::IsKeyDown(Util::Keycode::ESCAPE)) {
        return;   // Battle still ongoing – nothing to do
    }

    // If the player forced an exit via ESC, hide the battle UI
    if (Util::Input::IsKeyDown(Util::Keycode::ESCAPE)) {
        m_BattleUI->Hide();
    }

    if (m_BattleUI->PlayerWon() && !m_PendingBattleFlag.empty()) {
            std::string rewardFlag = m_PendingBattleFlag + "_rewarded";
            if (!GameFlags::Get(rewardFlag)) {
                if (!m_PendingRewardItem.empty()) {
                    m_Character->AddItem(m_PendingRewardItem, m_PendingRewardCategory, m_PendingRewardQty);
                    LOG_INFO("Received {} x{} (category {}) as battle reward.",
                            m_PendingRewardItem, m_PendingRewardQty, static_cast<int>(m_PendingRewardCategory));
                }
                if (m_PendingRewardMoney > 0) {
                    m_Character->AddMoney(m_PendingRewardMoney);
                    LOG_INFO("Received ${} as battle reward.", m_PendingRewardMoney);
                }
                GameFlags::Set(rewardFlag, true);
            }
        }

    // ----- 2. HANDLE WHITE‑OUT (all Pokémon fainted) -----
    if (!m_BattleUI->PlayerWon()) {
        bool allFainted = true;
        for (auto& p : m_Character->GetParty()) {
            if (p && !p->IsFainted()) {
                allFainted = false;
                break;
            }
        }

        if (allFainted) {
            // Heal the entire party
            for (auto& p : m_Character->GetParty()) {
                if (p) p->FullRestore();   // HP, PP and status
            }

            // Teleport to the last healing centre (or default starter house)
            if (!m_LastHealMapPath.empty()) {
                m_Map->LoadLevel(m_LastHealMapPath);
                m_Character->SetGridPosition(m_LastHealX, m_LastHealY);
                m_Map->WarpTo(m_LastHealX, m_LastHealY);
            } else {
                // No healing centre visited yet → default player’s house
                m_Map->LoadLevel(MAP_DIR + "PlayerHouse2F");
                m_Character->SetGridPosition(3, 5);
                m_Map->WarpTo(3, 5);
            }

            // Clear any leftover interaction state from before the battle
            m_ActiveNPC.reset();
            m_CurrentDialogueLines.clear();
            m_Map->SetPaused(false);

            // Reset the player’s facing direction
            m_Character->SetDirection(Character::Direction::DOWN);
        }
    }

    // ----- 3. CLEANUP AND RETURN TO OVERWORLD -----
    m_PendingBattleFlag.clear();
    m_PendingRewardItem.clear();
    m_PendingRewardQty = 0;
    m_PendingRewardMoney = 0;

    m_Map->SetVisible(true);
    m_Character->SetVisible(true);

    if (m_Map->IsNPCTrainerApproachActive()) {
        m_Map->EndNPCTrainerApproach();
    }
    PlayBGM(GetMapBGM(m_Map->GetCurrentLevelPath()));
    m_CurrentState = State::UPDATE;
}

void App::ProcessStartMenuState() {
    StartMenu::Option selection = m_StartMenu->Update();

    switch (selection) {
        case StartMenu::Option::POKEMON: {
            LOG_TRACE("Selected: POKEMON");
            m_CurrentState = State::POKEMON_MENU;
            m_StartMenu->SetVisible(false);
            m_PokemonMenu->Show(m_Character->GetParty());
            break;
        }

        case StartMenu::Option::BAG: {
            LOG_TRACE("Selected: BAG");
            m_StartMenu->SetVisible(false);
            OpenBag();
            break;
        }

        case StartMenu::Option::SAVE: {
            PerformQuickSave();
            CloseAllMenus();
            break;
        }

        case StartMenu::Option::SETTINGS: {
            m_StartMenu->SetVisible(false);
            m_SettingsMenu->Open();
            m_CurrentState = State::SETTINGS;
            break;
        }

        case StartMenu::Option::EXIT: {
            m_CurrentState = State::END;
            break;
        }

        case StartMenu::Option::CANCEL: {
            CloseAllMenus();
            break;
        }

        case StartMenu::Option::NONE:
        default:
            break;
    }
}

void App::ProcessPokemonMenuState() {
    // Choosing who gets an item from the overworld bag
    if (!m_PendingFieldItem.empty()) {
        if (m_PokemonMenu->Update() && m_PokemonMenu->IsActionSelected()) {
            UseFieldItem(m_PokemonMenu->GetSelectedIndex());
        }
        return;
    }

    if (m_PokemonMenu->Update()) {

        // 1. Returning from PREVIEW
        if (m_PokemonMenu->GetMode() == PokemonMenu::Mode::PREVIEW) {
            if (m_PokemonMenu->IsActionSelected()) {
                // Player confirmed the swap — do it
                int selectedIdx = m_PokemonMenu->GetSelectedIndex();
                auto& party = m_Character->GetParty();
                if (selectedIdx >= 0 && selectedIdx < static_cast<int>(party.size()) && party[selectedIdx]) {
                    // Swap selected pokemon to front
                    std::swap(party[0], party[selectedIdx]);
                    LOG_TRACE("Swapped party[0] with party[%d]", selectedIdx);
                }
            }
            // Either way, return to grid list
            m_PokemonMenu->Show(m_Character->GetParty());
            return;
        }

        // 2. Z on grid list — show preview
        if (m_PokemonMenu->IsActionSelected()) {
            int selectedIdx = m_PokemonMenu->GetSelectedIndex();
            auto party = m_Character->GetParty();
            if (selectedIdx >= 0 && selectedIdx < static_cast<int>(party.size()) && party[selectedIdx]) {
                m_SwapIndex = selectedIdx; // remember who we're swapping
                m_PokemonMenu->ShowPreview(*party[selectedIdx]);
            }
            return;
        }

        // 3. X — exit back to start menu
        LOG_TRACE("Exited POKEMON menu");
        m_PokemonMenu->Hide();
        m_StartMenu->SetVisible(true);
        m_CurrentState = State::START_MENU;
        m_SwapIndex = -1;
        return;
    }
}
void App::ProcessOverworldUpdateState() {
    // A. INTERACTION
    if (Util::Input::IsKeyDown(Util::Keycode::Z) && !m_Character->IsMoving()) {
        int checkX = m_Character->GetGridX();
        int checkY = m_Character->GetGridY();

        Character::Direction facing = m_Character->GetFacingDirection();
        if (facing == Character::Direction::UP)    checkY -= 1;
        if (facing == Character::Direction::DOWN)  checkY += 1;
        if (facing == Character::Direction::LEFT)  checkX -= 1;
        if (facing == Character::Direction::RIGHT) checkX += 1;

        HandleOverworldInteraction(checkX, checkY);
    }

    // B. PROCESSING MOVEMENT
    glm::vec2 movement = m_Character->Update(m_Map);
    m_Map->Move(-movement.x, -movement.y);

    // C. DOORS / WARPING
    if (m_Character->HasHitDoor()) {
        HandleOverworldWarping();
    }

    // D. RANDOM ENCOUNTERS
    HandleOverworldEncounters();
    m_Map->SetPlayerGridPosition(m_Character->GetGridX(), m_Character->GetGridY());
}

// ==========================================
// OVERWORLD UPDATE DELEGATES
// ==========================================

void App::HandleOverworldInteraction(int checkX, int checkY) {
    auto targetNPC = m_Map->GetNPCAt(checkX, checkY);
    
    if (!targetNPC && m_Map->GetPropInteraction(checkX, checkY) == "POKEMON_PC") {
        m_Character->StopMoving();
        m_PCMenu->Show(m_Character);
        m_CurrentState = State::PC;
        return;
    }

    if (!targetNPC) {
        int propID = m_Map->GetPropType(checkX, checkY); 
        if (propID == 24) {
            float extendedX = checkX;
            float extendedY = checkY;
            Character::Direction playerDir = m_Character->GetFacingDirection();
            
            if (playerDir == Character::Direction::UP)         extendedY -= 1.0f; 
            else if (playerDir == Character::Direction::DOWN)  extendedY += 1.0f;
            else if (playerDir == Character::Direction::LEFT)  extendedX -= 1.0f;
            else if (playerDir == Character::Direction::RIGHT) extendedX += 1.0f;

            targetNPC = m_Map->GetNPCAt(extendedX, extendedY);
        }
    }

    if (targetNPC) {
        m_Character->StopMoving();

        Character::Direction playerDir = m_Character->GetFacingDirection();
        if (playerDir == Character::Direction::UP)         targetNPC->SetDirection(Character::Direction::DOWN);
        else if (playerDir == Character::Direction::DOWN)  targetNPC->SetDirection(Character::Direction::UP);
        else if (playerDir == Character::Direction::LEFT)  targetNPC->SetDirection(Character::Direction::RIGHT);
        else if (playerDir == Character::Direction::RIGHT) targetNPC->SetDirection(Character::Direction::LEFT);

        const auto lines = targetNPC->Interact(*m_Character);
        OpenDialogue(std::vector<DialogueLine>(lines.begin(), lines.end()), targetNPC);
    }
    else {
        std::string collectedItem = m_Map->CollectItemAt(checkX, checkY, *m_Character);
        if (!collectedItem.empty()) {
            m_Character->StopMoving();
            OpenDialogue({"Obtained 1x " + collectedItem + "!"}, nullptr);
        }
    }
}

void App::HandleOverworldWarping() {
    std::string doorKey = m_Map->GetCurrentLevelPath() + "_" + std::to_string(m_Character->GetGridX()) + "_" + std::to_string(m_Character->GetGridY());
    LOG_INFO("Door key: {}", doorKey);

    auto it = GameConfig::DoorRouting.find(doorKey);
    if (it == GameConfig::DoorRouting.end()) {
        LOG_WARN("No door routing for key: {}", doorKey);
        m_Character->ClearDoorFlag();
        return;
    }
    
    GameConfig::WarpDestination dest = it->second;
    
    if (dest.levelPath.find("GENERATED_CAVE") != std::string::npos) {
        auto generated = MapGenerator::GenerateCave(40, 40);
        std::string exitKey = "GENERATED_CAVE_" + std::to_string(generated.spawnX) + "_" + std::to_string(generated.spawnY);
        
        GameConfig::DoorRouting[exitKey] = { m_Map->GetCurrentLevelPath(), m_Character->GetGridX(), m_Character->GetGridY() };
        
        m_Map->LoadGeneratedLevel("GENERATED_CAVE", generated.ground, generated.props);
        m_Character->SetGridPosition(generated.spawnX, generated.spawnY);
        m_Map->WarpTo(generated.spawnX, generated.spawnY);
    } 
    else {
        m_Map->LoadLevel(dest.levelPath); 
        m_Character->SetGridPosition(dest.spawnX, dest.spawnY);
        m_Map->WarpTo(dest.spawnX, dest.spawnY);
        LOG_INFO("Warped to prop ID: {}", m_Map->GetPropType(dest.spawnX, dest.spawnY));
    }
    m_Character->StopMoving();
    m_Character->ClearDoorFlag(); 
    PlayBGM(GetMapBGM(m_Map->GetCurrentLevelPath()));
}

void App::HandleOverworldEncounters() {
    static int lastGridX = -1;
    static int lastGridY = -1;
    int currentX = m_Character->GetGridX();
    int currentY = m_Character->GetGridY();

    if (!m_Character->IsMoving() && (currentX != lastGridX || currentY != lastGridY)) {
        lastGridX = currentX;
        lastGridY = currentY;

        int currentProp = m_Map->GetPropType(currentX, currentY);
        if (currentProp == GameConfig::PROP_TALLGRASS) {
            if (rand() % 100 < 10) { 
                m_CurrentState = State::BATTLE;
                m_Character->SetVisible(false);
                m_Map->SetVisible(false); 
                
                auto wildPokemon = GenerateWildPokemon(m_Map->GetCurrentLevelPath()); 
                PlayBGM(RES + "/audio/bgm/Battle Wild.mp3");
                m_BattleUI->Show(m_Character->GetParty(), wildPokemon);
            }
        } 
    }
}

// ==========================================
// SYSTEM SHORTCUT / MENU ASSISTANCE HELPERS
// ==========================================

void App::HandleGlobalShortcuts() {
    if (Util::Input::IsKeyDown(Util::Keycode::I)) {
        if (m_CurrentState == State::UPDATE) {
            OpenStartMenu();
        } else if (m_CurrentState == State::START_MENU) {
            CloseAllMenus();
        }
    }
    if (Util::Input::IsKeyDown(Util::Keycode::X) || Util::Input::IsKeyDown(Util::Keycode::ESCAPE)) {
        if (m_CurrentState == State::POKEMON_MENU && !m_PendingFieldItem.empty()) {
            // Cancelled choosing a target: back to the bag
            m_PendingFieldItem.clear();
            m_PokemonMenu->Hide();
            OpenBag();
        } else if (m_CurrentState == State::POKEMON_MENU || m_CurrentState == State::INVENTORY_MENU) {
            ReturnToStartMenu();
        }
    }
}

void App::OpenStartMenu() {
    m_StartMenu->SetPlayerInfo(m_Character->GetMoney(),
                               static_cast<int>(m_Character->GetParty().size()));
    m_StartMenu->SetVisible(true);
    m_CurrentState = State::START_MENU;
}

void App::CloseAllMenus() {
    m_PendingFieldItem.clear();
    m_StartMenu->SetVisible(false);
    if (m_PokemonMenu) m_PokemonMenu->Hide();
    if (m_InventoryMenu) m_InventoryMenu->Hide();
    m_CurrentState = State::UPDATE;
}

void App::ReturnToStartMenu() {
    m_PendingFieldItem.clear();
    if (m_PokemonMenu) m_PokemonMenu->Hide();
    if (m_InventoryMenu) m_InventoryMenu->Hide();
    m_StartMenu->SetVisible(true);
    m_CurrentState = State::START_MENU;
}

std::shared_ptr<Pokemon> App::GenerateWildPokemon(const std::string& mapPath) {
    // encounters.json keys look like "Resources/maps/level", whatever folder
    // the resources were actually loaded from.
    std::string mapKey = "Resources/" + SaveSystem::ToRelativeMapPath(mapPath);

    auto it = RandomEncounters::GetMapEncounters().find(mapKey);
    if (it == RandomEncounters::GetMapEncounters().end()) {
        return PokemonDatabase::CreatePokemon("Rattata", 2);
    }

    const auto& encounterList = it->second;
    int totalWeight = 0;

    for (const auto& entry : encounterList) {
        totalWeight += entry.weight;
    }

    int roll = rand() % totalWeight;
    int currentWeight = 0;
    for (const auto& entry : encounterList) {
        currentWeight += entry.weight;
        if (roll < currentWeight) {
            int levelRange = (entry.maxLevel - entry.minLevel) + 1;
            int randomLevel = entry.minLevel + (rand() % levelRange);
            return PokemonDatabase::CreatePokemon(entry.speciesName, randomLevel);
        }
    }
    return PokemonDatabase::CreatePokemon("Rattata", 2);
}

void App::ProcessShopState() {
    ShopMenu::Result result = m_ShopMenu->Update();

    auto getProps = [](const std::string& name) -> const ItemProperties& {
        return ItemDatabase::GetProperties(name);
    };

    switch (result) {
        case ShopMenu::Result::BUY_ITEM: {
            std::string itemName = m_ShopMenu->GetSelectedItemName();
            const auto& props = getProps(itemName);

            auto it = std::find_if(m_CurrentShopData.items.begin(), m_CurrentShopData.items.end(),
                [&](const ShopItem& si) { return si.itemName == itemName; });
            int stock = (it != m_CurrentShopData.items.end()) ? it->quantity : -1;

            if (stock == 0) {
                LOG_INFO("Item out of stock!");
                break;
            }

            if (m_Character->SpendMoney(props.buyPrice)) {
                m_Character->AddItem(itemName, props.category, 1);

                if (it != m_CurrentShopData.items.end() && stock > 0)
                    it->quantity--;

                m_ShopMenu->SetBuyData(m_CurrentShopData.items, getProps);

                std::map<std::string, int> inv;
                for (const auto& [name, data] : m_Character->GetInventory())
                    inv[name] = data.quantity;
                m_ShopMenu->SetPlayerInventory(inv);

                m_ShopMenu->LoadBuyItems(m_CurrentShopData.items, getProps);
                m_ShopMenu->Show(ShopMenu::Mode::BUY, m_Character->GetMoney());
            } else {
                LOG_INFO("Not enough money!");
            }
            break;
        }

        case ShopMenu::Result::SELL_ITEM: {
            std::string itemName = m_ShopMenu->GetSelectedItemName();
            const auto& props = getProps(itemName);

            if (m_Character->GetItemCount(itemName) > 0) {
                m_Character->RemoveItem(itemName, 1);
                m_Character->AddMoney(props.sellPrice);

                std::map<std::string, int> inv;
                for (const auto& [name, data] : m_Character->GetInventory())
                    inv[name] = data.quantity;
                m_ShopMenu->SetPlayerInventory(inv);

                m_ShopMenu->LoadSellItems(inv, getProps);
                m_ShopMenu->Show(ShopMenu::Mode::SELL, m_Character->GetMoney());
            }
            break;
        }

        case ShopMenu::Result::BACK: {
            m_ShopMenu->Hide();
            m_CurrentState = State::UPDATE;
            break;
        }

        default:
            break;
    }
}

void App::ProcessTitleState() {
    if (m_SettingsMenu->IsOpen()) {
        m_SettingsMenu->Update();
        return;
    }

    m_TitleScreen->Update();

    if (m_TitleScreen->IsSettingsRequested()) {
        m_SettingsMenu->Open();
        return;
    }

    if (!m_TitleScreen->IsConfirmed()) return;

    int slot = m_TitleScreen->GetSelectedSlot();
    // slot == -1  →  New Game
    // slot >= 0   →  Load slot N

    m_TitleScreen->Hide();
    InitGameLoad(slot);     // see section (c) below
    m_CurrentState = State::UPDATE;
}

void App::PlayBGM(const std::string& path, bool loop) {
    if (m_CurrentBGMPath == path) return;

    std::ifstream testFile(path);
    if (!testFile.is_open()) {
        LOG_ERROR("PlayBGM: file not found at '{}'", path);
        return;
    }
    testFile.close();

    m_CurrentBGMPath = path;
    
    // Construct a fresh BGM object instead of reusing LoadMedia,
    // which goes through the potentially-poisoned AssetStore cache
    m_BGM = std::make_shared<Util::BGM>(path);
    GameSettings::ApplyVolume();
    m_BGM->FadeIn(500, loop ? -1 : 0);

    const char* err = Mix_GetError();
    if (err && err[0] != '\0') {
        LOG_ERROR("PlayBGM: Mix_GetError = '{}'", err);
    }
    LOG_INFO("PlayBGM: playing '{}' Mix_PlayingMusic={}", path, Mix_PlayingMusic());
}


std::string App::GetMapBGM(const std::string& mapPath) {
    static std::unordered_map<std::string, std::string> s_MapBGM;
    static bool s_ConfigLoaded = false;

    if (!s_ConfigLoaded) {
        // 1. Try loading from your standard data folder first
        std::string configPath = RES + "/data/bgm_mapping.json"; 
        std::ifstream file(configPath);
        
        // Fallback to config folder if data folder isn't used
        if (!file.is_open()) {
            configPath = RES + "/config/bgm_mapping.json";
            file.open(configPath);
        }

        if (file.is_open()) {
            try {
                nlohmann::json jsonConfig;
                file >> jsonConfig;
                for (auto& [key, value] : jsonConfig.items()) {
                    s_MapBGM[key] = value.get<std::string>();
                }
                s_ConfigLoaded = true;
                LOG_INFO("Successfully loaded bgm_mapping.json");
            } catch (const std::exception& e) {
                LOG_ERROR("BGM JSON Parsing Error: {}", e.what());
            }
            file.close();
        } else {
            LOG_ERROR("Could not open bgm_mapping.json from /data/ or /config/ paths!");
        }
    }

    // 2. Sanitize incoming path string (extract pure filename/key)
    std::string cleanKey = mapPath;
    
    // Strip directories (removes "C:/.../Resources/maps/")
    size_t lastSlash = cleanKey.find_last_of("/\\");
    if (lastSlash != std::string::npos) {
        cleanKey = cleanKey.substr(lastSlash + 1);
    }
    
    // Strip extensions if present (removes ".json" or ".tmx")
    size_t lastDot = cleanKey.find_last_of(".");
    if (lastDot != std::string::npos) {
        cleanKey = cleanKey.substr(0, lastDot);
    }

    // 3. Direct Key Lookup (highly reliable and case-sensitive matching)
    if (s_MapBGM.find(cleanKey) != s_MapBGM.end()) {
        return RES + s_MapBGM[cleanKey];
    }

    // 4. Fallback sequence if no specific match is found
    if (s_MapBGM.find("DEFAULT") != s_MapBGM.end()) {
        return RES + s_MapBGM["DEFAULT"];
    }
    
    return RES + "/audio/bgm/Route 1.mp3"; 
}
// ==========================================
// OVERWORLD ITEM USE (bag -> Pokemon -> result)
// ==========================================

void App::OpenBag() {
    std::map<ItemCategory, std::vector<std::pair<std::string, int>>> sorted;
    sorted[ItemCategory::GENERAL]    = {};
    sorted[ItemCategory::POKEBALLS]  = {};
    sorted[ItemCategory::KEY_ITEMS]  = {};

    for (const auto& [itemName, invData] : m_Character->GetInventory()) {
        sorted[invData.category].push_back({itemName, invData.quantity});
    }
    m_InventoryMenu->Show(sorted, ItemDatabase::GetProperties);
    m_CurrentState = State::INVENTORY_MENU;
}

void App::ProcessInventoryMenuState() {
    if (Util::Input::IsKeyDown(Util::Keycode::Z)) {
        const std::string item = m_InventoryMenu->GetSelectedItem();
        // Only items with a field effect in items.json (heal, cure, level up)
        if (!item.empty() && ItemDatabase::IsUsableOutsideBattle(item) && !m_Character->GetParty().empty()) {
            m_PendingFieldItem = item;
            m_InventoryMenu->Hide();
            m_PokemonMenu->Show(m_Character->GetParty());
            m_CurrentState = State::POKEMON_MENU;
        }
        return;
    }
    m_InventoryMenu->Update();
}

void App::UseFieldItem(int partyIndex) {
    auto& party = m_Character->GetParty();
    const std::string item = m_PendingFieldItem;
    m_PendingFieldItem.clear();
    m_PokemonMenu->Hide();

    if (partyIndex < 0 || partyIndex >= static_cast<int>(party.size()) || !party[partyIndex]) {
        OpenBag();
        return;
    }
    std::shared_ptr<Pokemon> target = party[partyIndex];

    ItemHelper::UseResult used = ItemHelper::ApplyEffect(m_Character, target, item);
    std::vector<DialogueLine> lines = { used.message };

    if (used.success && !used.levelsGained.empty()) {
        // Same level-up text and move learning as in battle.
        for (const auto& e : BattleManager::LevelUpEvents(*target, used.levelsGained, partyIndex)) {
            if (e.type == BattleEvent::Type::Message)
                lines.push_back(e.text);
            else if (e.type == BattleEvent::Type::LearnMove)
                lines.push_back(DialogueLine::LearnMove(partyIndex, e.text));
            // LevelUp only refreshes battle panels: nothing to show here.
        }
        // Evolve after any new moves are settled, like after a battle.
        if (PokemonDatabase::GetEvolution(*target)) lines.push_back(DialogueLine::Evolve(partyIndex));
    }
    ShowDialogue(lines);
}
