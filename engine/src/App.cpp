#include "App.hpp"
#include "Doorway.hpp"
#include "GameInput.hpp"
#include "GameConfig.hpp"
#include "GameSettings.hpp"
#include "GeneratedMaps.hpp"
#include "InventoryMenu.hpp"
#include "ItemDatabase.hpp"
#include "MapChecks.hpp"
#include "MapGenerator.hpp"
#include "Prop.hpp"
#include "ResourceManager.hpp"
#include "ResourcePaths.hpp"
#include "SaveSystem.hpp"
#include "StartMenu.hpp"
#include "TitleScreen.hpp"
#include "Util/Keycode.hpp"
#include "Util/Logger.hpp"
#include "Util/Text.hpp"
#include <climits>
#include <fstream>
#include <nlohmann/json.hpp>

// Not a constant: the folder must not be looked for before main has run (a tool
// names another one, and sends the log line elsewhere).
static std::string MapDir() { return ResourcePaths::Root() + "/maps/"; }

// ==========================================
// CORE LIFECYCLE
// ==========================================

void App::Start() {
    LOG_INFO("Start Game");

    // 1. Initialise engine and UI subsystems FIRST
    InitSystems();
    InitUI();

    // 2. The title / load-game screen; InitGameLoad() comes when the player has chosen a slot
    m_StartMoney = m_Character->GetMoney();
    ShowTitle();
}

void App::Update() {
    if (Step()) Draw();
}

bool App::Step() {
    if (GameInput::IfExit()) {
        m_CurrentState = State::END;
        return false;
    }

    // Zones just entered and events still waiting come before the keys below, and I and F wait until
    // the player stands: so nothing the overworld left waiting is missing from a save.
    const bool overworld = m_CurrentState == State::UPDATE;
    const bool opened = overworld && HandleWaitingEvents();

    HandleGlobalShortcuts();

    // Main State Machine routing (what a trigger just opened starts with the next step)
    if (!opened) switch (m_CurrentState) {
        case State::START:            break;
        case State::DIALOGUE:         ProcessDialogueState();       break;
        case State::START_MENU:       ProcessStartMenuState();      break;
        case State::TITLE:            ProcessTitleState();          break;
        case State::INVENTORY_MENU:   ProcessInventoryMenuState();  break;
        case State::UPDATE:           // back from a menu this step: its events haven't been handled yet
            if (overworld || !HandleWaitingEvents()) ProcessOverworldUpdateState();
            break;
        case State::SHOP:             ProcessShopState();           break;
        case State::SETTINGS:
            if (m_SettingsMenu->Update()) ReturnToStartMenu();
            break;
        case State::SCREEN:           ProcessScreenState();         break;
        case State::END:              break;
    }

    if (m_CurrentState != State::TITLE) {
        m_Map->SetPaused(m_CurrentState != State::UPDATE);   // the world stands still under menus and conversations
        m_Map->Update();
    }
    return true;
}

void App::Draw() {
    // The map and the player in a few batched calls, then the screens over them.
    m_MapRenderer.Draw(*m_Map, m_Character.get());
    // Particles and, on a lit map, the light map multiplied over it (phase 41); the screens
    // drawn next are never darkened.
    if (!m_Map->DrawOrder().empty()) {
        const int width = m_ScreenTarget ? m_ScreenTarget->Width() : static_cast<int>(WINDOW_WIDTH);
        const int height = m_ScreenTarget ? m_ScreenTarget->Height() : static_cast<int>(WINDOW_HEIGHT);
        m_MapEffects.Draw(*m_Map, m_Lighting.For(m_Map->Name()), width, height);
    }
    m_Renderer->Update();
}

void App::ShowTitle() {
    m_EndingsAsked.clear();
    m_Map->ClearMap();
    if (!m_TitleScreen) m_TitleScreen = std::make_shared<TitleScreen>(m_Renderer, *m_Definition);
    m_TitleScreen->Load();
    m_CurrentState = State::TITLE;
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

    ItemDatabase::Load(ResourcePath("/data/items.json"));
    std::vector<std::string> lightingErrors;   // --check names them; the game only logs them
    m_Lighting = Lighting::Load(ResourcePath("/data/display.json"), lightingErrors);
    for (const auto& error : lightingErrors) LOG_ERROR("{}", error);
    
    m_Renderer = std::make_shared<Util::Renderer>();
    m_Map = std::make_shared<Map>();
    m_Map->SetInteractionCallback([this](const std::shared_ptr<NPC>& npc) {
        m_Character->StopMoving();
        TalkTo(npc);
    });
    m_Character = std::make_shared<Player>(0.0f, 0.0f, m_Definition->PlayerOffsetY());
    m_Game = std::make_unique<GameContext>(*m_Character);
    InitRules();
    m_Map->SetPlayer(m_Character.get());
    // The player isn't in PTSD's renderer: MapRenderer draws it with the map, first in the
    // order, as it was added to the renderer before any map.

    m_BGM = std::make_shared<Util::BGM>(ResourcePaths::Root() + "/audio/bgm/Route 1.mp3");
    m_CurrentBGMPath = "";
    GameSettings::Load();   // restores + applies the saved volume
    if (GameInput::IsScripted()) GameSettings::SetVolume(0);   // silent (not saved)

    m_SettingsMenu = std::make_shared<SettingsMenu>(m_Renderer);
    m_InventoryMenu = std::make_shared<InventoryMenu>(m_Renderer);
}

// App.cpp — implementation
void App::InitGameLoad(int slot) {
    // Start from a clean slate; LoadGame fills these back in from the save.
    m_Game->ClearFlags();
    m_Game->TakeEvents();
    m_EndingsAsked.clear();
    m_Zones.Leave();
    m_CameFrom.reset();
    m_Character->SetInventory({});
    m_Character->SetMoney(m_StartMoney);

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

    if (loaded && GeneratedMaps::IsGenerated(loadedState.mapPath)) {
        // Saved inside a generated map by an older version: it wasn't kept, so
        // the player starts at its way out, or else where a new game starts.
        const auto place = GeneratedMaps::SafePlace(GameConfig::DoorRouting, loadedState.mapPath, std::nullopt);
        const StartPosition start = m_Definition->Start();
        loadedState.mapPath = place ? place->levelPath : MapDir() + start.map;
        loadedState.gridX   = place ? place->spawnX : start.x;
        loadedState.gridY   = place ? place->spawnY : start.y;
        LOG_WARN("The save was made in a generated map; starting at {} {} {}", loadedState.mapPath, loadedState.gridX, loadedState.gridY);
    }

    if (loaded) {
        GameConfig::LootedItems    = loadedState.lootedItems;
        m_Character->SetMoney(loadedState.money);
        m_Map->LoadLevel(loadedState.mapPath);
        ArriveAt(loadedState.gridX, loadedState.gridY);
        m_Character->SetDirection(
            static_cast<Character::Direction>(loadedState.direction));
        m_Character->SetInventory(loadedState.inventory);
        m_Game->LoadModules(loadedState.modules);
        m_Story->CarryOver(*m_Game);           // flags saved under a name they had before
        m_Story->CatchUp(*m_Game, m_Rules);   // situations the save's flags reach, without their events
        m_Zones.Place(m_Map->Name(), loadedState.gridX, loadedState.gridY);   // walked in before saving
        m_Game->MarkEventsLoaded();   // the player was on this map already
        m_ActiveSaveSlot  = slot;   // remember which file to overwrite on save
    } else {
        // New Game defaults
        GameConfig::LootedItems.clear();
        const StartPosition start = m_Definition->Start();
        m_Map->LoadLevel(MapDir() + start.map);
        ArriveAt(start.x, start.y);
        m_Game->ResetModules();
        m_ActiveSaveSlot = slot; // could be -1 until the player first saves
    }
}

void App::InitUI() {
    m_DialogueScreen = std::make_unique<DialogueScreen>(m_Renderer);
    m_StartMenu = std::make_shared<StartMenu>(m_Renderer, *m_Definition);
    for (const auto& s : m_Definition->Screens()) m_Screens[s.name] = m_Definition->MakeScreen(s.name, m_Renderer, m_Rules, *m_Game);
    auto endings = std::make_unique<EndingScreen>(m_Renderer, *m_Story, m_Rules, *m_Game);
    m_Endings = endings.get();
    m_Screens[ENDING_SCREEN] = std::move(endings);   // not one open_screen can name
    
    m_ShopMenu = std::make_shared<ShopMenu>(m_Renderer);
}

bool App::PerformQuickSave() {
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
    current.modules         = m_Game->SaveModules();
    // A generated map isn't kept: save the player at the door they came in by.
    if (GeneratedMaps::IsGenerated(current.mapPath)) {
        if (const auto place = GeneratedMaps::SafePlace(GameConfig::DoorRouting, current.mapPath, m_CameFrom)) {
            current.mapPath = place->levelPath;
            current.gridX   = place->spawnX;
            current.gridY   = place->spawnY;
        }
    }

    if (!SaveSystem::SaveGame(current, savePath)) return false;
    LOG_INFO("Game saved to slot {} → {}", m_ActiveSaveSlot, savePath);
    return true;
}

// ==========================================
// STATE MACHINE EXECUTION FUNCTIONS
// ==========================================

void App::ProcessStartMenuState() {
    StartMenu::Option selection = m_StartMenu->Update();

    switch (selection) {
        case StartMenu::Option::BAG: {
            LOG_TRACE("Selected: BAG");
            m_StartMenu->SetVisible(false);
            OpenBag();
            break;
        }

        case StartMenu::Option::SCREEN: {
            const std::string name = m_StartMenu->SelectedScreen();
            m_StartMenu->SetVisible(false);
            OpenScreen(name);
            m_ScreenFromMenu = true;
            break;
        }

        case StartMenu::Option::SAVE: {
            const bool saved = PerformQuickSave();
            CloseAllMenus();
            ShowDialogue({saved ? "The game is saved." : "The game could not be saved."});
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

bool App::HandleWaitingEvents() {
    ProcessEvents();
    OpenAskedEndings();
    return m_CurrentState != State::UPDATE;
}

// Once nothing else is open and the player stands: what was said and where a warp led came first,
// and nothing can be saved in between (Step handles the keys after this).
void App::OpenAskedEndings() {
    if (m_EndingsAsked.empty() || m_CurrentState != State::UPDATE || m_Character->IsMoving()) return;
    if (m_Endings->Prepare(std::exchange(m_EndingsAsked, {}))) OpenScreen(ENDING_SCREEN);
}

void App::ProcessOverworldUpdateState() {

    // A. INTERACTION (not while somebody walks up: the player is locked)
    if (GameInput::IsKeyDown(Util::Keycode::Z) && !m_Character->IsMoving() && !m_Character->IsLocked()) {
        int checkX = m_Character->GetGridX();
        int checkY = m_Character->GetGridY();

        Character::Direction facing = m_Character->GetFacingDirection();
        if (facing == Character::Direction::UP)    checkY -= 1;
        if (facing == Character::Direction::DOWN)  checkY += 1;
        if (facing == Character::Direction::LEFT)  checkX -= 1;
        if (facing == Character::Direction::RIGHT) checkX += 1;

        HandleOverworldInteraction(checkX, checkY);
        if (m_CurrentState != State::UPDATE) {   // it opened something: no step under it
            m_Character->Stand();
            m_Map->SetPlayerGridPosition(m_Character->GetGridX(), m_Character->GetGridY());   // a warp may have come first
            return;
        }
    }

    // B. PROCESSING MOVEMENT
    glm::vec2 movement = m_Character->Update(m_Map);
    m_Map->Move(-movement.x, -movement.y);

    // C. DOORS / WARPING
    if (m_Character->HasHitDoor()) {
        HandleOverworldWarping();
    }
    m_Map->SetPlayerGridPosition(m_Character->GetGridX(), m_Character->GetGridY());
}

// ==========================================
// OVERWORLD UPDATE DELEGATES
// ==========================================

void App::HandleOverworldInteraction(int checkX, int checkY) {
    auto targetNPC = m_Map->GetNPCAt(checkX, checkY);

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

        TalkTo(targetNPC);
    }
    else {
        std::string collectedItem = m_Map->CollectItemAt(checkX, checkY, *m_Character);
        if (!collectedItem.empty()) {
            m_Game->Emit({"ItemObtained", {{"item", collectedItem}, {"count", "1"}}});
            m_Character->StopMoving();
            ShowDialogue(ItemDatabase::GetProperties(collectedItem).FoundLines());
        } else if (const int prop = m_Map->GetPropType(checkX, checkY); prop > 0) {
            m_Game->Emit({"PropExamined", {{"map", m_Map->Name()}, {"prop", std::to_string(prop)}, {"x", std::to_string(checkX)}, {"y", std::to_string(checkY)}}});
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
    
    if (GeneratedMaps::IsGenerated(dest.levelPath)) {
        // The seed comes from the game's random numbers, so a scripted run makes the same cave every time.
        auto generated = MapGenerator::GenerateCave(40, 40, m_Game->Random().Below(INT_MAX));
        std::string exitKey = "GENERATED_CAVE_" + std::to_string(generated.spawnX) + "_" + std::to_string(generated.spawnY);
        
        GameConfig::DoorRouting[exitKey] = { m_Map->GetCurrentLevelPath(), m_Character->GetGridX(), m_Character->GetGridY() };
        m_CameFrom = GameConfig::DoorRouting[exitKey];
        
        m_Map->LoadGeneratedLevel("GENERATED_CAVE", generated.ground, generated.props);
        ComeThroughDoor(generated.spawnX, generated.spawnY);
    } 
    else {
        m_Map->LoadLevel(dest.levelPath); 
        ComeThroughDoor(dest.spawnX, dest.spawnY);
        LOG_INFO("Warped to prop ID: {}", m_Map->GetPropType(dest.spawnX, dest.spawnY));
    }
}

void App::PlacePlayer(int x, int y) {
    m_Character->SetGridPosition(x, y);
    m_Map->WarpTo(x, y);
    m_Character->StopMoving();
    m_Character->ClearDoorFlag();
}

void App::ArriveAt(int x, int y) {
    PlacePlayer(x, y);
    m_MenuKey.Forget();
    m_SaveKey.Forget();
    PlayBGM(GetMapBGM(m_Map->GetCurrentLevelPath()));
}

void App::ComeThroughDoor(int x, int y) {
    ArriveAt(x, y);
    using Direction = Character::Direction;
    const Direction now = m_Character->GetFacingDirection();
    const glm::ivec2 facing = now == Direction::UP ? glm::ivec2(0, -1) : now == Direction::DOWN ? glm::ivec2(0, 1)
                            : now == Direction::LEFT ? glm::ivec2(-1, 0) : glm::ivec2(1, 0);
    const glm::ivec2 way = Doorway::WayIn(
        [&](int dx, int dy) { return m_Map->GetPropType(x + dx, y + dy) == GameConfig::PROP_INVISIBLE_DOOR; }, facing);
    m_Character->ComeIn(way.y < 0 ? Direction::UP : way.y > 0 ? Direction::DOWN : way.x < 0 ? Direction::LEFT : Direction::RIGHT);
}

// ==========================================
// SYSTEM SHORTCUT / MENU ASSISTANCE HELPERS
// ==========================================

void App::HandleGlobalShortcuts() {
    const bool menuKey = GameInput::IsKeyDown(Util::Keycode::I);
    if (m_CurrentState == State::UPDATE) {
        const bool standing = !m_Character->IsMoving();
        const bool save = m_SaveKey.Acts(GameInput::IsKeyDown(Util::Keycode::F), standing);
        const bool menu = m_MenuKey.Acts(menuKey, standing);
        if (save && !PerformQuickSave()) ShowDialogue({"The game could not be saved."});
        else if (menu) OpenStartMenu();
    } else {
        m_MenuKey.Forget();
        m_SaveKey.Forget();
        if (menuKey && m_CurrentState == State::START_MENU) CloseAllMenus();
    }
    if (GameInput::IsKeyDown(Util::Keycode::X) || GameInput::IsKeyDown(Util::Keycode::ESCAPE)) {
        if (m_CurrentState == State::INVENTORY_MENU) ReturnToStartMenu();
    }
}

void App::OpenStartMenu() {
    m_StartMenu->SetPlayerInfo(m_Character->GetMoney());
    m_StartMenu->SetVisible(true);
    m_CurrentState = State::START_MENU;
}

void App::CloseAllMenus() {
    m_StartMenu->SetVisible(false);
    if (m_InventoryMenu) m_InventoryMenu->Hide();
    m_CurrentState = State::UPDATE;
}

void App::ReturnToStartMenu() {
    if (m_InventoryMenu) m_InventoryMenu->Hide();
    m_StartMenu->SetVisible(true);
    m_CurrentState = State::START_MENU;
}

void App::ProcessShopState() {
    const ShopMenu::Result result = m_ShopMenu->Update();
    const std::string itemName = m_ShopMenu->GetSelectedItemName();

    switch (result) {
        case ShopMenu::Result::BUY_ITEM: {   // its ItemObtained waits until the shop closes (ProcessEvents)
            if (BuyItem(m_CurrentShopData.items, itemName, ItemDatabase::GetProperties(itemName), *m_Game))
                m_ShopMenu->Refresh(m_CurrentShopData.items, BagCounts(), m_Character->GetMoney());
            else
                LOG_INFO("Not enough money!");   // what is sold out or has no price isn't listed
            break;
        }

        case ShopMenu::Result::SELL_ITEM: {
            if (SellItem(itemName, ItemDatabase::GetProperties(itemName), *m_Game))
                m_ShopMenu->Refresh(m_CurrentShopData.items, BagCounts(), m_Character->GetMoney());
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

void App::PlayBGM(const std::string& asked, bool loop) {
    const std::string path = ResourcePaths::Fallback(asked);   // also from assets-from.txt's folder, as images
    if (m_CurrentBGMPath == path) return;
    if (path.empty()) {   // a map without music
        m_CurrentBGMPath.clear();
        Mix_HaltMusic();
        return;
    }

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
        std::string configPath = ResourcePaths::Root() + "/data/bgm_mapping.json";
        std::ifstream file(configPath);

        if (file.is_open()) {
            try {
                nlohmann::json jsonConfig;
                file >> jsonConfig;
                std::vector<std::string> errors;
                for (const auto& [map, music] : MapChecks::ReadMusic(jsonConfig, errors)) s_MapBGM[map] = music;
                for (const auto& error : errors) LOG_ERROR("{}", error);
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
        return s_MapBGM[cleanKey].empty() ? "" : ResourcePaths::Root() + s_MapBGM[cleanKey];   // "" = silence
    }

    // 4. Fallback sequence if no specific match is found
    if (s_MapBGM.find("DEFAULT") != s_MapBGM.end()) {
        return s_MapBGM["DEFAULT"].empty() ? "" : ResourcePaths::Root() + s_MapBGM["DEFAULT"];
    }
    
    return ResourcePaths::Root() + "/audio/bgm/Route 1.mp3"; 
}
// ==========================================
// THE GAME'S SCREENS
// ==========================================

void App::OpenScreen(const std::string& name) {
    const auto it = m_Screens.find(name);
    if (it == m_Screens.end() || !it->second) {
        LOG_ERROR("There is no screen \"{}\"", name);
        return;
    }
    m_Screen = name;
    m_ScreenFromMenu = false;
    m_CurrentState = State::SCREEN;
    it->second->Open();
}

void App::ProcessScreenState() {
    GameScreen& screen = *m_Screens.at(m_Screen);
    if (!screen.Update()) return;
    const bool over = screen.EndsGame();
    screen.Close();
    m_Screen.clear();
    if (over) {
        ShowTitle();
        return;
    }
    if (m_ScreenFromMenu) ReturnToStartMenu();
    else m_CurrentState = State::UPDATE;
}

// ==========================================
// BAG (view only)
// ==========================================

void App::OpenBag() {
    std::map<ItemCategory, std::vector<std::pair<std::string, int>>> sorted;
    sorted[ItemCategory::GENERAL]   = {};
    sorted[ItemCategory::KEY_ITEMS] = {};

    for (const auto& [itemName, invData] : m_Character->GetInventory()) {
        sorted[invData.category].push_back({itemName, invData.quantity});
    }
    m_InventoryMenu->Show(sorted, ItemDatabase::GetProperties);
    m_CurrentState = State::INVENTORY_MENU;
}

void App::ProcessInventoryMenuState() {
    m_InventoryMenu->Update();
}
