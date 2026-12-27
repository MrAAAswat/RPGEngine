#ifndef MAP_HPP
#define MAP_HPP

#include "pch.hpp"
#include <functional>
#include "Vehicle.hpp"
#include "NPC.hpp"
#include "Character.hpp"
#include "Item.hpp"
#include "MapCatalog.hpp"
#include "MapParity.hpp"
#include "Camera.hpp"
#include "Lighting.hpp"
#include "ParticleSystem.hpp"
#include "MapObject.hpp"
#include "MapGroundMesh.hpp"
#include "Util/Renderer.hpp"
#include "Util/GameObject.hpp"
#include "Util/Image.hpp"
#include "Util/Time.hpp"
#include "SpriteAnimation.hpp"
#include "ShopData.hpp" 
#include <vector>
#include <string>
#include <memory>
#include <unordered_map> 

enum class PropAnimMode {
    STATIC,       // Default — never changes frame automatically
    LOOP,         // Cycles through all frames continuously  
    PING_PONG     // Plays forward then backward
};

// What only the game needs of an entry; the rest is in MapCatalog.
struct PropProperties {
    PropAnimMode animMode = PropAnimMode::STATIC;  
    int animFrameDelay = 8; 
    std::string interaction;   // props.json "interaction" (unused by the engine now); empty if none
};

struct PatrolPoint {
    int gridX;
    int gridY;
};


struct NPCProperties {
    std::string  flagOnInteract;   // set when it walks up to the player
    bool         visible = true;
    std::string initialFacing = "Down";
    MovementType             movementType = MovementType::STILL;
    float                    moveInterval = 2.0f;
    int                      wanderRadius = 3;
    std::vector<PatrolPoint> patrolPoints = {};
    int         sightRange     = 0;         
    std::string sightDirection = "Down";       

    // visibleIf, dialogue, then (shared by every NPC spawned from this entry)
    std::shared_ptr<const NpcRules> rules;
};

struct ItemProperties {
    std::string  shopTexturePath;
    std::string  name;
    ItemCategory category;
    int          buyPrice  = 0;   
    int          sellPrice = 0;  
    std::vector<std::string> found = {};   // items.json "found": said when it is picked up

    std::vector<std::string> FoundLines() const {
        return found.empty() ? std::vector<std::string>{"Obtained 1x " + name + "!"} : found;
    }
};

class Item;
class Prop;
class Player; 

class Map : public Util::GameObject, public std::enable_shared_from_this<Map> {
public:
    Map();
    // The rules NPC data is read with and the state it is checked against.
    // Loads the NPC registry (npcs.json); call once, before loading a level.
    // Returns the problems found in npcs.json (they are also logged).
    std::vector<std::string> SetGame(const Rules& rules, GameContext& game);
    GameContext* Game() const { return m_Game; }
    RandomService& Random() { return m_Game ? m_Game->Random() : m_OwnRandom; }
    // Conditions against the game state (true when empty or before SetGame).
    bool Holds(const Conditions& conditions) const;
    std::string Look(const NpcRules& npc) const { return m_Rules && m_Game ? LookNow(npc, *m_Rules, *m_Game) : ""; }
    void WarpTo(int gridX, int gridY);
    int GetPropType(int gridX, int gridY);
    // The "interaction" field of the prop at this tile in props.json, or "".
    std::string GetPropInteraction(int gridX, int gridY);
    void Move(float dx, float dy);
    void Draw(); 
    bool IsWalkable(int x, int y);
    void Update();
    int GetTileType(int gridX, int gridY);
    void LoadLevel(const std::string& mapName);
    std::shared_ptr<NPC> GetNPCAt(int gridX, int gridY);
    // The NPC with this id who is there now (visibleIf holds), wherever they stand; null if none.
    std::shared_ptr<NPC> FindNPC(int id) const;
    std::string GetCurrentLevelPath() const { return m_CurrentLevelPath; }
    std::string CollectItemAt(int gridX, int gridY, Character& player);
    // What the map draws, in the order it was added (MapRenderer draws it, phase 36), and the
    // camera's offset (Placed takes it out to give places on the map).
    const std::vector<std::shared_ptr<MapObject>>& DrawOrder() const { return m_DrawOrder; }
    // The ground tiles, made once a load (phase 37; they aren't in DrawOrder), and what one draws:
    // its picture, or the water animation (null for a tile without a picture).
    const MapGroundMesh& Ground() const { return m_Ground; }
    std::shared_ptr<Core::Drawable> GroundPicture(const GroundTile& tile) const;
    std::shared_ptr<SpriteAnimation> GroundWater() const { return m_MapHasWater ? m_FollowerWater : nullptr; }
    const Camera& GetCamera() const { return m_Camera; }
    void UpdateSteppedProps(int playerGridX, int playerGridY);
    // Lights and particles (phase 41). The lights of the map's props (props.json "light")
    // where the camera shows them now, flickering at the map's own clock: those that reach the
    // screen, at most LightMaths::MAX_LIGHTS, in the order the map has them. And the particles of
    // its props' emitters ("particles"), stepped in Update on the game's frame time.
    std::vector<LitPoint> LightsOnScreen() const;
    std::size_t LightCount() const { return m_Lights.size(); }
    const ParticleSystem& Particles() const { return m_Particles; }

    // Everything on the map as it is drawn now, for check_map.
    std::vector<PlacedObject> Placed() const;
    // How many of the map's objects this frame draws, by kind (after culling), and
    // how many it has: for play scripts (render.*) and --perf.
    struct DrawCounts {
        int tiles = 0, props = 0, npcs = 0, items = 0, vehicles = 0;
        int objects = 0;   // all of the map's objects, drawn or not
        int Drawn() const { return tiles + props + npcs + items + vehicles; }
    };
    DrawCounts DrawnCounts() const;
    // Is there something here that isn't always: an NPC or a vehicle?
    bool SomeoneAt(int gridX, int gridY) const;

    void SetVisible(bool visible);
    std::string Name() const;   // "NTUT"
    void ClearMap();   // no map: nothing is drawn
    void LoadConnections(const std::string& filepath);
    void LoadGeneratedLevel(const std::string& mapName,
                            std::vector<std::vector<int>> groundData,
                            std::vector<std::vector<int>> propData);

    void SetPlayerGridPosition(int x, int y) {
        m_PlayerGridX = x;
        m_PlayerGridY = y;
    }
    // Paused, nobody moves, decides or sees and no prop animates; who is there, how they look
    // and everybody's depth still follow the game. App sets it each step from its state.
    void SetPaused(bool paused) { m_Paused = paused; }
    bool IsPaused()       const { return m_Paused; }
    static MovementType StringToMovement(const std::string& s);
    static ItemCategory StringToCategory(const std::string& s);   
    float GetWorldOffsetX() const { return m_Camera.Offset().x; }   // the camera's offset
    float GetWorldOffsetY() const { return m_Camera.Offset().y; }
    void EndNPCApproach();
    void StartNPCApproach(const std::shared_ptr<NPC>& npc, int targetX, int targetY);
    bool IsNPCApproachActive() const { return m_NPCApproachActive; }
    // An NPC wants to talk (walked up to the player): calls the interaction callback.
    void TriggerInteraction(const std::shared_ptr<NPC>& npc);

    void SetPlayer(Player* player) { m_Player = player; }
    Player* GetPlayer() const { return m_Player; }

    // Player grid getters
    int GetPlayerGridX() const { return m_PlayerGridX; }
    int GetPlayerGridY() const { return m_PlayerGridY; }
    void SetInteractionCallback(std::function<void(const std::shared_ptr<NPC>&)> cb) {
        m_InteractionCallback = std::move(cb);
    }
    void UpdateApproachTarget();

private:

    Player* m_Player = nullptr;
    const Rules* m_Rules = nullptr;
    GameContext* m_Game = nullptr;
    RandomService m_OwnRandom;   // before SetGame
    bool    m_NPCApproachActive = false;
    // --- MAP DATA ---
    std::vector<std::shared_ptr<NPC>> m_NPCs;
    std::vector<std::shared_ptr<Vehicle>> m_Vehicles;
    std::vector<std::vector<int>> m_PropData;
    std::vector<std::vector<int>> m_LevelData;
    MapGroundMesh m_Ground;   // the ground tiles: where they are, which are drawn
    std::vector<std::shared_ptr<Prop>> m_Props;
    std::vector<std::shared_ptr<Item>> m_Items;
    std::string m_CurrentLevelPath;
    std::vector<std::shared_ptr<MapObject>> m_DrawOrder;   // everything with a picture, as added
    std::function<void(const std::shared_ptr<NPC>&)> m_InteractionCallback;

    Camera m_Camera;   // Move and WarpTo move it, and everything on the map with it

    struct MapLight {
        glm::vec2 at;   // the prop picture's middle on the map (MapLayout::Place)
        LightSource light;
        uint32_t seed;
    };
    std::vector<MapLight> m_Lights;
    ParticleSystem m_Particles;
    float m_EffectMs = 0;   // game time on this map, for flicker


    //
    int  m_PlayerGridX = -1;
    int  m_PlayerGridY = -1;
    bool m_Paused      = false;
    bool m_SomebodySpoke = false;   // in this step (TriggerInteraction)
    std::weak_ptr<NPC> m_ApproachNPC;   // empty once its level is unloaded
    // --- THE REGISTRY ---
    MapCatalog m_Catalog;   // looks, placement, what blocks
    std::unordered_map<int, std::shared_ptr<Util::Image>> m_TileImages;
    std::unordered_map<int, NPCProperties> m_NPCRegistry;
    std::unordered_map<int, PropProperties> m_PropRegistry; 
    std::unordered_map<int, ItemProperties> m_ItemRegistry;
    
    void LoadCatalog();
    void InitPropRegistry();
    void InitItemRegistry();
    void AddToDrawOrder(std::shared_ptr<MapObject> obj);
    void SpawnTilesAndProps();
    void StartParticles();
    void PlaceForDrawing();
    void MoveEverybody();
    std::shared_ptr<SpriteAnimation> Water();

    // --- WATER ANIMATION (independent of tile visibility) ---
    std::shared_ptr<SpriteAnimation> m_FollowerWater;   // the actual animation seen on all water tiles
    bool  m_MapHasWater = false;       // only then does Update run the water's clock

    // --- HELPER FUNCTIONS ---

    int m_OutOfBoundsPropID = -1;
    
    std::vector<std::string> LoadNPCsFromJSON(const std::string& path);
    void EmitMapEntered();
    void LoadPropsFromJSON(const std::string& path);
    void LoadItemsFromJSON(const std::string& path);
};

#endif // MAP_HPP