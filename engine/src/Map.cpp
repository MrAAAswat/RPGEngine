#include <algorithm>
#include <cmath>
#include <limits>
#include "ResourcePaths.hpp"
#include "Fields.hpp"
#include "Map.hpp"
#include "MapGrid.hpp"
#include "MapLayout.hpp"
#include "ViewCull.hpp"
#include "GameInput.hpp"
#include "Prop.hpp"
#include "GameConfig.hpp" 
#include <cstdio> 
#include "Item.hpp"
#include <fstream>  
#include <sstream>  
#include <iostream> 
#include "ResourceManager.hpp"
#include "GameFlags.hpp"
#include "nlohmann/json.hpp"

using json = nlohmann::json;

// Not constants: see App.cpp.
static std::string TileDir() { return ResourcePaths::Root() + "/tiles/"; }
static std::string DataDir() { return ResourcePaths::Root() + "/data/"; }


// ─────────────────────────── string‑to‑enum helpers ───────────────────────────

static PropAnimMode ParseAnimMode(const std::string& s) {
    if (s == "LOOP")   return PropAnimMode::LOOP;
    if (s == "STATIC") return PropAnimMode::STATIC;
    LOG_WARN("PropRegistry: unknown animMode '{}', defaulting to STATIC", s);
    return PropAnimMode::STATIC;
}

MovementType Map::StringToMovement(const std::string& s) {
    if (s == "LOOK_AROUND") return MovementType::LOOK_AROUND;
    if (s == "WANDER")      return MovementType::WANDER;
    if (s == "PATROL")      return MovementType::PATROL;
    if (s != "STILL" && !s.empty())
        LOG_WARN("NPCRegistry: unknown movement '{}', defaulting to STILL", s);
    return MovementType::STILL;
}
 
ItemCategory Map::StringToCategory(const std::string& s) {
    if (s == "KEY_ITEMS") return ItemCategory::KEY_ITEMS;
    if (s != "GENERAL" && !s.empty())
        LOG_WARN("NPCRegistry: unknown itemCategory '{}', defaulting to GENERAL", s);
    return ItemCategory::GENERAL;
}

// ──────────────────────────── JSON LOADERS ─────────────────────────────────────
// They read each value with its default if it has the wrong type: LoadCatalog has logged it by then.

// What each id looks like, where it is drawn and whether it blocks comes from
// MapCatalog, which the map preview uses too; this adds what only the game needs.
void Map::LoadCatalog() {
    std::vector<std::string> errors;
    m_Catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    for (const auto& error : errors) LOG_ERROR("{}", error);
    for (const auto& e : m_Catalog.Entries())
        if (e.kind == EntryKind::TILE && !e.images.empty())
            m_TileImages[e.id] = ResourceManager::GetImageStore().Get(e.images[0]);
}

void Map::LoadPropsFromJSON(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        LOG_ERROR("PropRegistry: could not open '{}'", path);
        return;
    }
    json root;
    try { file >> root; }
    catch (const json::exception& e) {
        LOG_ERROR("PropRegistry: JSON parse error in '{}': {}", path, e.what());
        return;
    }

    if (!root.contains("props") || !root["props"].is_array()) {
        LOG_ERROR("PropRegistry: '{}' missing \"props\" array", path);
        return;
    }

    int loaded = 0;
    for (const auto& entry : root["props"]) {
        const Fields f(entry);
        const auto id = f.Id();
        if (!id) continue;

        PropProperties props;
        props.animMode       = ParseAnimMode(f.Text("animMode", "STATIC"));
        props.animFrameDelay = f.Whole("frameDelay", 100);
        props.interaction    = f.Text("interaction", "");

        m_PropRegistry[*id] = std::move(props);
        ++loaded;
    }
    LOG_INFO("PropRegistry: loaded {} props from '{}'", loaded, path);
}

void Map::LoadItemsFromJSON(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        LOG_ERROR("ItemRegistry: could not open '{}'", path);
        return;
    }
    json root;
    try { file >> root; }
    catch (const json::exception& e) {
        LOG_ERROR("ItemRegistry: JSON parse error in '{}': {}", path, e.what());
        return;
    }

    if (!root.contains("items") || !root["items"].is_array()) {
        LOG_ERROR("ItemRegistry: '{}' missing \"items\" array", path);
        return;
    }

    int loaded = 0;
    for (const auto& entry : root["items"]) {
        const Fields f(entry);
        const auto id = f.Id();
        const std::string name = f.Text("name", "");
        if (!id || name.empty()) continue;   // without a name: not in the ItemDatabase either

        m_ItemRegistry[*id] = {
            ResourcePaths::Root() + "/items/" + f.Text("shopTexture", ""),
            name,
            StringToCategory(f.Text("category", "GENERAL")),
            f.Whole("buyPrice", 0),
            f.Whole("sellPrice", 0)
        };
        ++loaded;
    }
    LOG_INFO("ItemRegistry: loaded {} items from '{}'", loaded, path);
}


std::vector<std::string> Map::SetGame(const Rules& rules, GameContext& game) {
    m_Rules = &rules;
    m_Game = &game;
    return LoadNPCsFromJSON(DataDir() + "npcs.json");
}

bool Map::Holds(const Conditions& conditions) const {
    if (conditions.empty()) return true;
    return m_Rules && m_Game && m_Rules->Holds(conditions, *m_Game);
}

void Map::EmitMapEntered() {
    if (!m_Game) return;
    m_Game->Emit({"MapEntered", {{"map", Name()}}});
}

std::string Map::Name() const {
    const size_t slash = m_CurrentLevelPath.find_last_of("/\\");
    return slash == std::string::npos ? m_CurrentLevelPath : m_CurrentLevelPath.substr(slash + 1);
}
void Map::InitPropRegistry()   { LoadPropsFromJSON(DataDir() + "props.json"); }
void Map::InitItemRegistry()   { LoadItemsFromJSON(DataDir() + "items.json"); }

Map::Map() { 
    LoadCatalog();   // NPCs: SetGame
    InitPropRegistry();
    InitItemRegistry();
}

std::vector<std::string> Map::LoadNPCsFromJSON(const std::string& path) {
    std::vector<std::string> errors;
    m_NPCRegistry.clear();
    std::ifstream file(path);
    if (!file.is_open()) {
        errors.push_back("npcs.json: cannot open " + path);
        LOG_ERROR("{}", errors.back());
        return errors;
    }

    json root;
    try { file >> root; }
    catch (const json::exception& e) {
        errors.push_back(std::string("npcs.json: ") + e.what());
        LOG_ERROR("{}", errors.back());
        return errors;
    }

    if (!root.contains("npcs") || !root["npcs"].is_array()) {
        errors.push_back("npcs.json: missing the top-level \"npcs\" array");
        LOG_ERROR("{}", errors.back());
        return errors;
    }
    static const Rules noRules;   // before SetGame: rules can't be read
    const Rules& rules = m_Rules ? *m_Rules : noRules;

    int loaded = 0;
    for (const auto& entry : root["npcs"]) {
        const Fields f(entry);
        const auto id = f.Id();
        if (!id) continue;
        NPCProperties props;

        props.flagOnInteract = f.Text("flagOnInteract", "");
        props.rules = std::make_shared<const NpcRules>(
            ParseNpcRules(entry, rules, "npcs.json: NPC " + std::to_string(*id), errors));
        props.visible      = f.Bool("visible", true);
        // ── Sight (NPC spots the player and walks up) ──────────────────────────────
        props.sightRange     = f.Whole("sightRange", 0);
        props.sightDirection = f.Text("sightDirection", "Down");
        props.initialFacing = f.Text("facing", "Down");
        // ── Movement ────────────────────────────────────────────────────────
        const Fields mov = f.Object("movement");
        props.movementType = StringToMovement(mov.Text("type", "STILL"));
        props.moveInterval = mov.Number("moveInterval", 2.0f);
        props.wanderRadius = mov.Whole("wanderRadius", 3);
        for (const auto& pt : mov.Objects("patrolPoints")) {
            const auto x = pt.Whole("x"), y = pt.Whole("y");
            if (x && y) props.patrolPoints.push_back({ *x, *y });
        }

        m_NPCRegistry[*id] = std::move(props);
        ++loaded;
    }
    for (const auto& error : errors) LOG_ERROR("{}", error);
    LOG_INFO("NPCRegistry: loaded {} NPCs from '{}'", loaded, path);
    return errors;
}

void Map::LoadConnections(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        LOG_ERROR("Could not open connections file at {}!", filepath);
        return;
    }
    const std::string BASE = ResourcePaths::Root() + "/maps/";
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line.rfind("//", 0) == 0) continue;
        std::istringstream ss(line);
        std::string srcMap, arrow, destMap;
        int srcX, srcY, dstX, dstY;
        if (ss >> srcMap >> srcX >> srcY >> arrow >> destMap >> dstX >> dstY) {
            std::string key = BASE + srcMap + "_" + std::to_string(srcX) + "_" + std::to_string(srcY);
            GameConfig::DoorRouting[key] = { BASE + destMap, dstX, dstY };
        }
    }
}

static glm::vec2 DrawnAt(const CatalogEntry& e, int x, int y) {
    const WorldRect r = MapLayout::Place(e, x, y, 0, 0);
    return {r.cx, r.cy};
}

// The one animation every water tile draws, 500 ms a frame: made the first time a map has
// water, and kept for the next maps.
std::shared_ptr<SpriteAnimation> Map::Water() {
    if (!m_FollowerWater) {
        std::vector<std::string> paths;
        for (int i = 1; i <= 7; ++i) paths.push_back(TileDir() + "/Water" + std::to_string(i) + ".png");
        m_FollowerWater = std::make_shared<SpriteAnimation>(paths, 500, true);
    }
    m_MapHasWater = true;
    return m_FollowerWater;
}

void Map::SpawnTilesAndProps() {
    // ── Water animation: starts again on each map; only a map with water runs it ──
    m_MapHasWater = false;   // Water() sets it when a tile needs it
    if (m_FollowerWater) m_FollowerWater->Restart();

    // ── Ground tiles: one mesh, drawn by MapRenderer from a buffer made once (phase 37) ──
    m_Ground = MapGroundMesh::Build(m_LevelData, m_Catalog, GameConfig::TILE_WATER_SOLID);
    for (const GroundTile& tile : m_Ground.Tiles())
        if (tile.water) {
            Water();   // all water tiles share the same follower animation
            break;
        }

    if (m_PropData.empty()) return;

    // ── Spawn props, NPCs and items ──────────────────────────────────
    for (size_t y = 0; y < m_PropData.size(); y++) {
        for (size_t x = 0; x < m_PropData[y].size(); x++) {
            int propID = m_PropData[y][x];
            if (propID <= 0) continue;
            const CatalogEntry* entry = m_Catalog.Find(propID, false);
            if (!entry) continue;
            const glm::vec2 at = DrawnAt(*entry, static_cast<int>(x), static_cast<int>(y));
            const std::string image = entry->images.empty() ? "" : entry->images[0];
            if (entry->kind == EntryKind::PROP) {   // lights and smoke, as the map preview has them
                if (entry->light)
                    m_Lights.push_back({at, *entry->light, LightMaths::SeedOf(static_cast<int>(x), static_cast<int>(y))});
                if (entry->particles) m_Particles.AddEmitter(*entry->particles, at);
            }

            // ── NPC spawning ──────────────────────────────────────────
            if (m_NPCRegistry.count(propID) > 0) {
                const NPCProperties& npcProps = m_NPCRegistry[propID];

                auto npc = std::make_shared<NPC>(at.x, at.y - MapLayout::CHARACTER_LIFT, image, npcProps.visible);

                npc->SetGridPosition(x, y);
                npc->SetSpawnPoint(x, y);
                static const std::unordered_map<std::string, Character::Direction> facingMap = {
                    {"Down",  Character::Direction::DOWN},
                    {"Up",    Character::Direction::UP},
                    {"Left",  Character::Direction::LEFT},
                    {"Right", Character::Direction::RIGHT}
                };
                auto it = facingMap.find(npcProps.initialFacing);
                if (it != facingMap.end()) npc->SetDirection(it->second);
                npc->SetZIndex(entry->baseZ);
                npc->SetBaseZIndex(entry->baseZ);
                npc->SetDynamicZ(entry->dynamicZ);
            
                if (npcProps.sightRange > 0) {
                    npc->SetSight(npcProps.sightRange, npcProps.sightDirection);
                }
                npc->SetId(propID);
                npc->SetRules(npcProps.rules);

                npc->SetMovementType(npcProps.movementType);
                npc->SetMoveInterval(npcProps.moveInterval);
                npc->SetWanderRadius(npcProps.wanderRadius);
                for (const auto& point : npcProps.patrolPoints)
                    npc->AddPatrolPoint(point.gridX, point.gridY);

                npc->SetInteractFlag(npcProps.flagOnInteract);

                npc->RefreshActive(*this);
                npc->ApplyVisibility();

                m_NPCs.push_back(npc);
                AddToDrawOrder(npc);
                continue;  // NPCs are not processed as props/items
            }

            if (propID == GameConfig::PROP_CAR_MOVE) {
                auto vehicle = std::make_shared<Vehicle>(at.x, at.y - MapLayout::CHARACTER_LIFT, image);
                vehicle->SetGridPosition(x, y);
                vehicle->SetSpawnPoint(x, y);
                vehicle->SetResetY(-1);
                vehicle->SetZIndex(entry->baseZ);
                vehicle->SetBaseZIndex(entry->baseZ);

                m_Vehicles.push_back(vehicle);
                AddToDrawOrder(vehicle);
            }

            if (m_PropRegistry.count(propID) > 0 && propID != GameConfig::PROP_CAR_MOVE) {
                const PropProperties& props = m_PropRegistry[propID];
                auto prop = std::make_shared<Prop>(entry->images, at, GameConfig::SCALE, entry->baseZ, x, y);
                prop->SetDynamicZ(entry->dynamicZ);
                prop->SetAnimMode(props.animMode, props.animFrameDelay);
                m_Props.push_back(prop);
                if (!entry->images.empty()) AddToDrawOrder(prop);
                continue;
            }

            // ── Item spawning ─────────────────────────────────────────
            if (m_ItemRegistry.count(propID) > 0) {
                std::string uniqueID = m_CurrentLevelPath + "_" + std::to_string(x) + "_" + std::to_string(y);
                if (GameConfig::LootedItems.count(uniqueID) > 0) {
                    m_PropData[y][x] = 0;
                } else {
                    const ItemProperties& itemProps = m_ItemRegistry[propID];
                    if (!image.empty()) {
                        auto item = std::make_shared<Item>(
                            image, at,
                            itemProps.name, itemProps.category, x, y, entry->baseZ
                        );
                        m_Items.push_back(item);
                        AddToDrawOrder(item);
                    }
                }
            }
        }
    }
}

// Particles: seeded from the game's random numbers (only on a map that has some, so the others
// take none), then three seconds run at once, so the smoke is there when the map shows.
void Map::StartParticles() {
    if (m_Particles.Emitters() == 0) return;
    m_Particles.Seed(static_cast<uint32_t>(Random().Below(0x7FFFFFFF)));
    for (int i = 0; i < 60; ++i) m_Particles.Step(50.0f);
}

void Map::LoadGeneratedLevel(const std::string& mapName, 
                             std::vector<std::vector<int>> groundData, 
                             std::vector<std::vector<int>> propData) {
    ClearMap();
    m_CurrentLevelPath = mapName;
    m_LevelData = std::move(groundData);
    m_PropData  = std::move(propData);
    if (m_LevelData.empty()) return;
    SpawnTilesAndProps();
    StartParticles();
    EmitMapEntered();
}

void Map::LoadLevel(const std::string& mapName) {
    ClearMap();
    m_CurrentLevelPath = mapName;
    m_LevelData = MapGrid::LoadCsv(mapName + "_ground.csv");
    m_PropData  = MapGrid::LoadCsv(mapName + "_props.csv");
    if (m_LevelData.empty()) return;
    SpawnTilesAndProps();
    StartParticles();
    EmitMapEntered();
}

// What is drawn of the map as it is now, and in front of what: paused or not, before anybody
// moves, and again when somebody who spoke may have loaded another map.
void Map::PlaceForDrawing() {
    // ── Culling: only what is near the screen is drawn (ViewCull) ────
    const ViewCull::ViewRect view = ViewCull::Window();
    const glm::vec2 centreOnly{0.0f, 0.0f};
    m_Ground.Cull(view, ViewCull::MARGIN_TILES);   // tiles by their centre, a column and a row at a time

    // Props by their centre
    for (auto& prop : m_Props) {
        const bool inView = ViewCull::InView(view, prop->m_Transform.translation, centreOnly, ViewCull::MARGIN_PROPS);
        prop->SetVisible(inView);
        if (inView) prop->UpdateDepth();
    }

    // Vehicle culling
    for (auto& vehicle : m_Vehicles)
        vehicle->SetVisible(ViewCull::InView(view, vehicle->m_Transform.translation, centreOnly, ViewCull::MARGIN_PROPS));

    // Who is there, how they look and everybody's depth
    if (m_Player) m_Player->UpdateDepth();
    for (auto& npc : m_NPCs) npc->Refresh(*this);
    for (auto& vehicle : m_Vehicles) vehicle->UpdateDepth();
}

void Map::Update() {
    // ── Water animation – completely independent of tile visibility, on the game's frame
    // time (it was a fixed 16.666 ms a frame, too fast above 60 frames a second) ──
    if (m_FollowerWater && m_MapHasWater) m_FollowerWater->Advance(GameInput::DeltaMs());
    // ── Lights flicker and particles move on the game's frame time, as the water does ──
    m_EffectMs += GameInput::DeltaMs();
    m_Particles.Step(GameInput::DeltaMs());

    PlaceForDrawing();
    if (!m_Paused)
        for (auto& prop : m_Props)
            if (prop->IsVisible()) prop->Update();

    // Under a menu or a conversation nobody moves, decides or sees.
    if (!m_Paused) MoveEverybody();

    // People and things on the ground by their size, where they are now. Off the screen an
    // NPC still walks and looks; only its drawing stops.
    const ViewCull::ViewRect view = ViewCull::Window();
    auto sizeOf = [](const Util::GameObject& o) { return o.HasDrawable() ? o.GetScaledSize() : glm::vec2{0.0f, 0.0f}; };
    for (auto& npc : m_NPCs)
        npc->SetInView(ViewCull::InView(view, npc->m_Transform.translation, sizeOf(*npc), ViewCull::MARGIN_PEOPLE));
    for (auto& item : m_Items)
        item->SetVisible(!item->IsCollected() &&
                         ViewCull::InView(view, item->m_Transform.translation, sizeOf(*item), ViewCull::MARGIN_PEOPLE));
}

// One step of everybody. Somebody who reaches the player speaks at once, and what they say or do
// may open a conversation or load another map (which destroys everybody here): nobody after them
// moves in this step.
void Map::MoveEverybody() {
    m_SomebodySpoke = false;
    const auto people = m_NPCs;   // a copy: they live to the end of the step
    for (const auto& npc : people) {
        npc->Update(shared_from_this());
        if (m_SomebodySpoke) break;
    }
    if (m_SomebodySpoke) {
        PlaceForDrawing();   // the flags or the map may be others now
        return;
    }
    for (auto& vehicle : m_Vehicles) vehicle->Update(shared_from_this());
}

// Everything on the map keeps its place on the screen, moved by each step as the camera is: an
// offset added when drawing gives other floats after a walk, and other pixels where a picture's
// edge falls on a pixel's centre (phase 36 measured 7,600-9,100 pixels on NTUT).
void Map::Move(float dx, float dy) {
    m_Camera.Move(dx, dy);
    m_Ground.Move(dx, dy);   // each column's x and row's y, as each tile's was
    for (auto& prop : m_Props) { prop->m_Transform.translation.x += dx; prop->m_Transform.translation.y += dy; }
    for (auto& npc  : m_NPCs)  { npc->m_Transform.translation.x  += dx; npc->m_Transform.translation.y  += dy; }
    for (auto& vehicle : m_Vehicles) { vehicle->m_Transform.translation.x += dx; vehicle->m_Transform.translation.y += dy; }
    for (auto& item : m_Items) { item->m_Transform.translation.x += dx; item->m_Transform.translation.y += dy; }
}

void Map::WarpTo(int gridX, int gridY) {
    float shiftX = GameConfig::CAMERA_START_X + (gridX * GameConfig::EFFECTIVE_TILE_SIZE);
    float shiftY = GameConfig::CAMERA_START_Y - (gridY * GameConfig::EFFECTIVE_TILE_SIZE);
    Move(-shiftX, -shiftY);
    SetPlayerGridPosition(gridX,gridY);
    //player->SnapToGrid();
}

bool Map::IsWalkable(int x, int y) {
    // 1. Bounds (the ground layer decides what is inside the map)
    if (MapGrid::CellAt(m_LevelData, x, y, -1) == -1) return false;

    // 2, 3. The tile, the prop and an item lying here (a props layer smaller than the ground has none there)
    if (m_Catalog.StaticSolid(m_LevelData[y][x], GetPropType(x, y))) return false;

    // 4. Active NPCs — inactive NPCs (hidden by flag)
    //    are skipped so the player and other NPCs can pass through them.
    for (const auto& npc : m_NPCs) {
        if (!npc->IsActive()) continue;
        if (npc->GetGridX() == x && npc->GetGridY() == y) {
            //printf("WALK FAILED: Blocked by an active NPC at (%d, %d)!\n", x, y);
            return false;
        }
    }

    // 4b. Vehicles
    for (const auto& vehicle : m_Vehicles) {
        if (vehicle->GetGridX() == x && vehicle->GetGridY() == y) {
            return false;
        }
    }
 
    // 5. Player tile — NPCs cannot walk through the player.
    //    Sentinel -1,-1 is never a valid tile so this is a no-op until
    //    SetPlayerGridPosition() has been called at least once.
    //printf("IsWalkable(%d,%d) player at (%d,%d)\n", x, y, m_PlayerGridX, m_PlayerGridY);

    if (m_PlayerGridX == x && m_PlayerGridY == y) {
        //printf("WALK FAILED: Blocked by player!\n");
        return false;
    }
 
    return true;
}

int Map::GetTileType(int gridX, int gridY) {
    return MapGrid::CellAt(m_LevelData, gridX, gridY, -1);
}

int Map::GetPropType(int gridX, int gridY) {
    return MapGrid::CellAt(m_PropData, gridX, gridY, 0);
}

std::string Map::GetPropInteraction(int gridX, int gridY) {
    auto it = m_PropRegistry.find(GetPropType(gridX, gridY));
    return (it != m_PropRegistry.end()) ? it->second.interaction : "";
}

Map::DrawCounts Map::DrawnCounts() const {
    DrawCounts n;
    n.tiles = static_cast<int>(m_Ground.ShownCount());
    for (const auto& prop : m_Props) n.props += prop->Shown() ? 1 : 0;
    for (const auto& npc : m_NPCs) n.npcs += npc->Shown() ? 1 : 0;
    for (const auto& item : m_Items) n.items += item->Shown() ? 1 : 0;
    for (const auto& vehicle : m_Vehicles) n.vehicles += vehicle->Shown() ? 1 : 0;
    n.objects = static_cast<int>(m_Ground.Tiles().size() + m_Props.size() + m_NPCs.size() + m_Items.size() + m_Vehicles.size());
    return n;
}

std::vector<PlacedObject> Map::Placed() const {
    std::vector<PlacedObject> placed;
    auto place = [&](EntryKind kind, int id, int x, int y, glm::vec2 at, glm::vec2 size, float z, bool active) {
        const glm::vec2 onMap = m_Camera.ToMap(at);   // the camera taken out
        placed.push_back({kind, id, x, y, onMap.x, onMap.y, size.x, size.y,
                          active && ViewCull::InView(ViewCull::Window(), at, {0.0f, 0.0f}, 0.0f) ? z : std::numeric_limits<float>::quiet_NaN(),
                          at.y, at.x});
    };
    auto add = [&](EntryKind kind, int id, int x, int y, const Util::GameObject& o, bool active = true) {
        place(kind, id, x, y, o.m_Transform.translation, o.GetScaledSize(), o.GetZIndex(), active);
    };
    for (const GroundTile& t : m_Ground.Tiles()) {   // in the order SpawnTilesAndProps made them
        const auto picture = GroundPicture(t);
        const glm::vec2 size = picture ? picture->GetSize() * GameConfig::SCALE : glm::vec2{0.0f, 0.0f};
        place(EntryKind::TILE, t.id, t.x, t.y, m_Ground.At(t), size, t.z, true);
    }
    for (const auto& p : m_Props) {
        const int id = MapGrid::CellAt(m_PropData, p->GetGridX(), p->GetGridY(), 0);
        const CatalogEntry* e = m_Catalog.Find(id, false);
        if (e && !e->images.empty())   // walls and doors have no image
            add(EntryKind::PROP, id, p->GetGridX(), p->GetGridY(), *p);
    }
    for (const auto& v : m_Vehicles)
        add(EntryKind::PROP, GameConfig::PROP_CAR_MOVE, v->GetGridX(), v->GetGridY(), *v);
    for (const auto& n : m_NPCs)
        if (n->IsVisibleFromConfig()) add(EntryKind::NPC, n->GetId(), n->GetGridX(), n->GetGridY(), *n, n->IsActive());
    for (const auto& i : m_Items)
        add(EntryKind::ITEM, MapGrid::CellAt(m_PropData, i->GetGridX(), i->GetGridY(), 0), i->GetGridX(), i->GetGridY(), *i);
    return placed;
}

bool Map::SomeoneAt(int gridX, int gridY) const {
    auto at = [&](const auto& who) { return who->GetGridX() == gridX && who->GetGridY() == gridY; };
    return std::any_of(m_NPCs.begin(), m_NPCs.end(), at) || std::any_of(m_Vehicles.begin(), m_Vehicles.end(), at);
}

std::shared_ptr<NPC> Map::GetNPCAt(int x, int y) {
    for (auto& npc : m_NPCs) {
        if (npc->IsActive() && npc->GetGridX() == x && npc->GetGridY() == y) {
            return npc;
        }
    }
    return nullptr;
}

std::shared_ptr<NPC> Map::FindNPC(int id) const {
    for (const auto& npc : m_NPCs)
        if (npc->IsActive() && npc->GetId() == id) return npc;
    return nullptr;
}

std::string Map::CollectItemAt(int gridX, int gridY, Character& player) {
    int propID = GetPropType(gridX, gridY);
    if (m_ItemRegistry.count(propID) == 0) return "";

    std::string  itemName = m_ItemRegistry[propID].name;
    ItemCategory itemCat  = m_ItemRegistry[propID].category;

    player.AddItem(itemName, itemCat, 1);
    m_PropData[gridY][gridX] = 0;

    for (auto& item : m_Items) {
        if (item->GetGridX() == gridX && item->GetGridY() == gridY && !item->IsCollected()) {
            item->Collect();
            break;
        }
    }

    std::string uniqueID = m_CurrentLevelPath + "_" + std::to_string(gridX) + "_" + std::to_string(gridY);
    GameConfig::LootedItems.insert(uniqueID);

    return itemName;
}

void Map::UpdateSteppedProps(int playerGridX, int playerGridY) {
    for (auto& prop : m_Props) {
        if (prop->GetGridX() == -1 || prop->GetGridY() == -1) continue;
        prop->SetSteppedOn(prop->GetGridX() == playerGridX && prop->GetGridY() == playerGridY);
    }
}

std::shared_ptr<Core::Drawable> Map::GroundPicture(const GroundTile& tile) const {
    if (tile.water) return m_FollowerWater;
    const auto it = m_TileImages.find(tile.id);
    return it == m_TileImages.end() ? nullptr : it->second;
}

std::vector<LitPoint> Map::LightsOnScreen() const {
    std::vector<LitPoint> lights;
    const ViewCull::ViewRect view = ViewCull::Window();
    for (const MapLight& l : m_Lights) {
        const LitPoint p = LightMaths::Place(l.light, m_Camera.ToScreen(l.at), m_EffectMs, l.seed);
        if (std::fabs(p.x - view.cx) >= view.halfW + p.radius || std::fabs(p.y - view.cy) >= view.halfH + p.radius) continue;
        lights.push_back(p);
        if (lights.size() == static_cast<size_t>(LightMaths::MAX_LIGHTS)) break;
    }
    return lights;
}

void Map::AddToDrawOrder(std::shared_ptr<MapObject> obj) { m_DrawOrder.push_back(std::move(obj)); }

void Map::ClearMap() {
    EndNPCApproach();   // whoever walked up goes with the map; the player is free
    m_Camera.Reset();
    m_DrawOrder.clear();   // MapRenderer draws the map from it; PTSD's renderer never holds the map
    m_Ground = MapGroundMesh{};
    m_LevelData.clear();
    m_PropData.clear();
    m_Props.clear();
    m_NPCs.clear();
    m_Vehicles.clear();
    m_Items.clear();
    m_Lights.clear();
    m_Particles.Clear();
    m_EffectMs = 0;
}

void Map::SetVisible(bool visible) {
    m_Ground.ShowAll(visible);   // until the next Update culls
    for (auto& prop : m_Props) if (prop) prop->SetVisible(visible);
    for (auto& npc  : m_NPCs)  if (npc)  npc->SetVisible(visible);
    for (auto& vehicle : m_Vehicles) if (vehicle) vehicle->SetVisible(visible);
    for (auto& item : m_Items) if (item) item->SetVisible(visible);
}

void Map::Draw() {
    // Intentionally empty — MapRenderer draws the map (DrawOrder).
}

void Map::StartNPCApproach(const std::shared_ptr<NPC>& npc, int targetX, int targetY) {
    m_NPCApproachActive = true;
    m_ApproachNPC = npc;   // remember who's chasing
    if (auto player = GetPlayer()) {
        player->SetLocked(true);
    }
    for (auto& other : m_NPCs) {
        if (other != npc) other->SetLocked(true);
    }
    npc->SetChaseTarget(targetX, targetY);
}

void Map::EndNPCApproach() {
    m_NPCApproachActive = false;
    m_ApproachNPC.reset();
    if (auto player = GetPlayer()) player->SetLocked(false);
    for (auto& npc : m_NPCs) npc->SetLocked(false);
}

void Map::TriggerInteraction(const std::shared_ptr<NPC>& npc) {
    m_SomebodySpoke = true;
    if (m_InteractionCallback) {
        m_InteractionCallback(npc);
    } else {
        LOG_WARN("Map::TriggerInteraction - no interaction callback set");
    }
}

void Map::UpdateApproachTarget() {
    auto npc = m_ApproachNPC.lock();
    if (npc && m_NPCApproachActive && GetPlayer()) {
        npc->SetChaseTarget(GetPlayerGridX(), GetPlayerGridY());
    }
}