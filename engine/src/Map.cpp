#include <algorithm>
#include <cmath>
#include <limits>
#include "ResourcePaths.hpp"
#include "Map.hpp"
#include "MapGrid.hpp"
#include "MapLayout.hpp"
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

const std::string RES        = ResourcePaths::Root();
const std::string TILE_DIR   = RES + "/tiles/";
const std::string MAP_DIR    = RES + "/maps/";
const std::string DATA_DIR   = RES + "/data/";

static constexpr float HALF_W = 640.0f;
static constexpr float HALF_H = 360.0f;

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

// What each id looks like, where it is drawn and whether it blocks comes from
// MapCatalog, which the map preview uses too; this adds what only the game needs.
void Map::LoadCatalog() {
    std::vector<std::string> errors;
    m_Catalog = MapCatalog::Load(RES, errors);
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
    catch (const json::parse_error& e) {
        LOG_ERROR("PropRegistry: JSON parse error in '{}': {}", path, e.what());
        return;
    }

    if (!root.contains("props") || !root["props"].is_array()) {
        LOG_ERROR("PropRegistry: '{}' missing \"props\" array", path);
        return;
    }

    int loaded = 0;
    for (const auto& entry : root["props"]) {
        if (!entry.contains("id")) { LOG_WARN("PropRegistry: entry missing id"); continue; }
        const int id = entry["id"];

        PropProperties props;
        props.animMode       = ParseAnimMode(entry.value("animMode", "STATIC"));
        props.animFrameDelay = entry.value("frameDelay", 100);
        props.interaction    = entry.value("interaction", "");

        m_PropRegistry[id] = std::move(props);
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
    catch (const json::parse_error& e) {
        LOG_ERROR("ItemRegistry: JSON parse error in '{}': {}", path, e.what());
        return;
    }

    if (!root.contains("items") || !root["items"].is_array()) {
        LOG_ERROR("ItemRegistry: '{}' missing \"items\" array", path);
        return;
    }

    int loaded = 0;
    for (const auto& entry : root["items"]) {
        if (!entry.contains("id")) { LOG_WARN("ItemRegistry: entry missing id"); continue; }
        const int id = entry["id"];

        m_ItemRegistry[id] = {
            RES + "/items/" + entry.value("shopTexture", ""),
            entry["name"].get<std::string>(),
            StringToCategory(entry.value("category", "GENERAL")),
            entry.value("buyPrice", 0),         
            entry.value("sellPrice", 0)        
        };
        ++loaded;
    }
    LOG_INFO("ItemRegistry: loaded {} items from '{}'", loaded, path);
}


std::vector<std::string> Map::SetGame(const Rules& rules, GameContext& game) {
    m_Rules = &rules;
    m_Game = &game;
    return LoadNPCsFromJSON(DATA_DIR + "npcs.json");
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
void Map::InitPropRegistry()   { LoadPropsFromJSON(DATA_DIR + "props.json"); }
void Map::InitItemRegistry()   { LoadItemsFromJSON(DATA_DIR + "items.json"); }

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
    catch (const json::parse_error& e) {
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
        if (!entry.contains("id")) {
            LOG_WARN("NPCRegistry: entry missing \"id\", skipping");
            continue;
        }
        const int id = entry["id"].get<int>();
        NPCProperties props;

        props.flagOnInteract = entry.value("flagOnInteract","");
        props.rules = std::make_shared<const NpcRules>(
            ParseNpcRules(entry, rules, "npcs.json: NPC " + std::to_string(id), errors));
        props.visible      = entry.value("visible",       true);
        // ── Sight (NPC spots the player and walks up) ──────────────────────────────
        props.sightRange     = entry.value("sightRange", 0);
        props.sightDirection = entry.value("sightDirection", "Down");
        props.initialFacing = entry.value("facing", "Down");
        // ── Movement ────────────────────────────────────────────────────────
        if (entry.contains("movement") && entry["movement"].is_object()) {
            const auto& mov = entry["movement"];
            props.movementType = StringToMovement(mov.value("type",         "STILL"));
            props.moveInterval = mov.value("moveInterval", 2.0f);
            props.wanderRadius = mov.value("wanderRadius", 3);

            if (mov.contains("patrolPoints") && mov["patrolPoints"].is_array()) {
                for (const auto& pt : mov["patrolPoints"]) {
                    if (!pt.contains("x") || !pt.contains("y")) {
                        LOG_WARN("NPCRegistry: NPC id={} patrol point missing x or y, "
                                 "skipping point", id);
                        continue;
                    }
                    props.patrolPoints.push_back({ pt["x"].get<int>(), pt["y"].get<int>() });
                }
            }
        }

        m_NPCRegistry[id] = std::move(props);
        ++loaded;
    }
    for (const auto& error : errors) LOG_ERROR("{}", error);
    LOG_INFO("NPCRegistry: loaded {} NPCs from '{}'", loaded, path);
    return errors;
}

void Map::LoadConnections(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "ERROR: Could not open connections file at " << filepath << "!\n";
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

// The one animation every water tile draws: made the first time a map has water, and
// kept for the next maps (it is paused; Update sets its frame).
std::shared_ptr<Util::Animation> Map::Water() {
    static const int FRAMES = 7;
    if (!m_FollowerWater) {
        std::vector<std::string> paths;
        for (int i = 1; i <= FRAMES; ++i) paths.push_back(TILE_DIR + "/Water" + std::to_string(i) + ".png");
        m_FollowerWater = std::make_shared<Util::Animation>(ResourcePaths::Fallback(paths), false, 500, true, 0);
    }
    m_WaterFrameCount = FRAMES;
    return m_FollowerWater;
}

void Map::SpawnTilesAndProps() {
    // ── Water animation: starts again on each map; only a map with water runs it ──
    m_WaterFrameCount = 0;        // Water() sets it when a tile needs it
    m_WaterFrameDelay = 500.0f;   // ms between frames
    m_WaterFrameTimer = 0.0f;
    m_WaterCurrentFrame = 0;
    if (m_FollowerWater) m_FollowerWater->SetCurrentFrame(0);

    // ── Spawn ground tiles ──────────────────────────────────────────
    for (size_t y = 0; y < m_LevelData.size(); y++) {
        for (size_t x = 0; x < m_LevelData[y].size(); x++) {
            int tileID = m_LevelData[y][x];
            const CatalogEntry* tile = m_Catalog.Find(tileID, true);
            if (!tile) continue;
            auto newTile = std::make_shared<Util::GameObject>();

            newTile->m_Transform.scale         = { GameConfig::SCALE, GameConfig::SCALE };
            newTile->m_Transform.translation = DrawnAt(*tile, static_cast<int>(x), static_cast<int>(y));
            newTile->SetZIndex(tile->baseZ);

            // All water tiles share the same follower animation.
            if (tileID == GameConfig::TILE_WATER_SOLID) {
                newTile->SetDrawable(Water());
            } else {
                newTile->SetDrawable(m_TileImages[tileID]);
            }

            m_Tiles.push_back(newTile);
            m_TileVisible.push_back(true);
            AddToRenderer(newTile);
        }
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
                if (!npc->IsActive()) npc->SetVisible(false);

                m_NPCs.push_back(npc);
                AddToRenderer(npc);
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
                AddToRenderer(vehicle);
            }

            if (m_PropRegistry.count(propID) > 0 && propID != GameConfig::PROP_CAR_MOVE) {
                const PropProperties& props = m_PropRegistry[propID];
                auto prop = std::make_shared<Prop>(entry->images, at, GameConfig::SCALE, entry->baseZ, x, y);
                prop->SetDynamicZ(entry->dynamicZ);
                prop->SetAnimMode(props.animMode, props.animFrameDelay);
                m_Props.push_back(prop);
                if (!entry->images.empty()) AddToRenderer(prop);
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
                            itemProps.name, itemProps.category, x, y
                        );
                        m_Items.push_back(item);
                        AddToRenderer(item);
                    }
                }
            }
        }
    }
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
    EmitMapEntered();
}

void Map::LoadLevel(const std::string& mapName) {
    ClearMap();
    m_CurrentLevelPath = mapName;
    m_LevelData = MapGrid::LoadCsv(mapName + "_ground.csv");
    m_PropData  = MapGrid::LoadCsv(mapName + "_props.csv");
    if (m_LevelData.empty()) return;
    SpawnTilesAndProps();
    EmitMapEntered();
}

void Map::Update() {
    // ── Water animation – completely independent of tile visibility ──
    if (m_FollowerWater && m_WaterFrameCount > 0) {
        // Fixed delta ≈ 60 FPS. Replace with your actual frame delta if available.
        const float deltaMs = 16.666f;
        m_WaterFrameTimer += deltaMs;
        if (m_WaterFrameTimer >= m_WaterFrameDelay) {
            m_WaterFrameTimer -= m_WaterFrameDelay;
            m_WaterCurrentFrame = (m_WaterCurrentFrame + 1) % m_WaterFrameCount;
            m_FollowerWater->SetCurrentFrame(m_WaterCurrentFrame);
        }
    }

    // ── Tile culling ─────────────────────────────────────────────────
    if (!m_Tiles.empty()) {
        const float margin = GameConfig::EFFECTIVE_TILE_SIZE * 2.0f;
        const float minX = -(HALF_W + margin), maxX = (HALF_W + margin);
        const float minY = -(HALF_H + margin), maxY = (HALF_H + margin);

        for (size_t i = 0; i < m_Tiles.size(); i++) {
            float tx = m_Tiles[i]->m_Transform.translation.x;
            float ty = m_Tiles[i]->m_Transform.translation.y;
            bool inView = tx > minX && tx < maxX && ty > minY && ty < maxY;
            if (inView != m_TileVisible[i]) {
                m_TileVisible[i] = inView;
                m_Tiles[i]->SetVisible(inView);
            }
        }
    }

    // ── Prop culling & animation (pauses during dialogue) ────────────
    const float propMargin = GameConfig::EFFECTIVE_TILE_SIZE * 6.0f;
    const float propMinX = -(HALF_W + propMargin), propMaxX = (HALF_W + propMargin);
    const float propMinY = -(HALF_H + propMargin), propMaxY = (HALF_H + propMargin);

    for (auto& prop : m_Props) {
        float px = prop->m_Transform.translation.x;
        float py = prop->m_Transform.translation.y;
        bool inView = px > propMinX && px < propMaxX &&
                      py > propMinY && py < propMaxY;
        prop->SetVisible(inView);
        if (inView && !m_Paused) prop->Update();
    }

    // Vehicle culling
    for (auto& vehicle : m_Vehicles) {
        float vx = vehicle->m_Transform.translation.x;
        float vy = vehicle->m_Transform.translation.y;
        bool inView = vx > propMinX && vx < propMaxX &&
                      vy > propMinY && vy < propMaxY;
        vehicle->SetVisible(inView);
    }
 
    // NPCs freeze entirely during dialogue — no movement decisions,
    // no animation advancement, no Z-sort updates.
    if (!m_Paused) {
        for (auto& npc : m_NPCs) npc->Update(shared_from_this());
        for (auto& vehicle : m_Vehicles) vehicle->Update(shared_from_this());
    }
}

void Map::Move(float dx, float dy) {
    m_WorldOffsetX += dx;
    m_WorldOffsetY += dy;
    for (auto& tile : m_Tiles) { tile->m_Transform.translation.x += dx; tile->m_Transform.translation.y += dy; }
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
    for (bool visible : m_TileVisible) n.tiles += visible ? 1 : 0;
    for (const auto& prop : m_Props) n.props += prop->Shown() ? 1 : 0;
    for (const auto& npc : m_NPCs) n.npcs += npc->Shown() ? 1 : 0;
    for (const auto& item : m_Items) n.items += item->Shown() ? 1 : 0;
    for (const auto& vehicle : m_Vehicles) n.vehicles += vehicle->Shown() ? 1 : 0;
    n.objects = static_cast<int>(m_Tiles.size() + m_Props.size() + m_NPCs.size() + m_Items.size() + m_Vehicles.size());
    return n;
}

std::vector<PlacedObject> Map::Placed() const {
    std::vector<PlacedObject> placed;
    auto add = [&](EntryKind kind, int id, int x, int y, const Util::GameObject& o, bool active = true) {
        const glm::vec2 at = o.m_Transform.translation;
        const glm::vec2 size = o.GetScaledSize();
        placed.push_back({kind, id, x, y, at.x - m_WorldOffsetX, at.y - m_WorldOffsetY, size.x, size.y,
                          active && std::fabs(at.x) < HALF_W && std::fabs(at.y) < HALF_H ? o.GetZIndex() : std::numeric_limits<float>::quiet_NaN(),
                          at.y, at.x});
    };
    size_t next = 0;   // tiles are in the order SpawnTilesAndProps made them
    for (size_t y = 0; y < m_LevelData.size(); ++y)
        for (size_t x = 0; x < m_LevelData[y].size(); ++x)
            if (m_Catalog.Find(m_LevelData[y][x], true) && next < m_Tiles.size())
                add(EntryKind::TILE, m_LevelData[y][x], static_cast<int>(x), static_cast<int>(y), *m_Tiles[next++]);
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

void Map::SetRenderer(std::weak_ptr<Util::Renderer> renderer) {
    m_Renderer = renderer;
}

void Map::AddToRenderer(std::shared_ptr<Util::GameObject> obj) {
    if (auto r = m_Renderer.lock()) r->AddChild(obj);
}

void Map::ClearMap() {
    m_WorldOffsetX = 0.0f;
    m_WorldOffsetY = 0.0f;
    if (auto r = m_Renderer.lock()) {
        // One pass over the renderer's list: removing them one by one went over it once
        // each, which took 17 s for a map of 40,000 tiles.
        std::vector<std::shared_ptr<Util::GameObject>> gone;
        gone.reserve(m_Tiles.size() + m_Props.size() + m_NPCs.size() + m_Vehicles.size() + m_Items.size());
        gone.insert(gone.end(), m_Tiles.begin(), m_Tiles.end());
        gone.insert(gone.end(), m_Props.begin(), m_Props.end());
        gone.insert(gone.end(), m_NPCs.begin(), m_NPCs.end());
        gone.insert(gone.end(), m_Vehicles.begin(), m_Vehicles.end());
        gone.insert(gone.end(), m_Items.begin(), m_Items.end());
        r->RemoveChildren(gone);
    }
    m_Tiles.clear();
    m_TileVisible.clear(); 
    m_LevelData.clear();
    m_PropData.clear();
    m_Props.clear();
    m_NPCs.clear();
    m_Vehicles.clear();
    m_Items.clear();
}

void Map::SetVisible(bool visible) {
    for (size_t i = 0; i < m_Tiles.size(); ++i) {
        if (m_Tiles[i]) {
            m_Tiles[i]->SetVisible(visible);
            m_TileVisible[i] = visible;   
        }
    }
    for (auto& prop : m_Props) if (prop) prop->SetVisible(visible);
    for (auto& npc  : m_NPCs)  if (npc)  npc->SetVisible(visible);
    for (auto& vehicle : m_Vehicles) if (vehicle) vehicle->SetVisible(visible);
    for (auto& item : m_Items) if (item) item->SetVisible(visible);
}

void Map::Draw() {
    // Intentionally empty — the Renderer handles all drawing.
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