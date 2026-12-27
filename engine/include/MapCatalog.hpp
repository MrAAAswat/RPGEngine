#pragma once
// The map-facing fields of tiles.json, props.json, npcs.json and items.json,
// read once and without a window: what each id looks like, where the game
// draws it, its draw depth and whether it blocks. The game (Map)
// and the map preview both use it.
#include "Lighting.hpp"
#include "ParticleSystem.hpp"

#include <functional>
#include <map>
#include <optional>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

enum class EntryKind { TILE, PROP, NPC, ITEM };

struct CatalogEntry {
    EntryKind kind = EntryKind::PROP;
    int id = 0;
    std::string label;                // prop comment, NPC's name (else its opening line), item name; else the texture
    std::string name;                 // NPC: npcs.json's "name"; "" if it has none
    std::string opening;              // NPC: what it says the first time (NpcOpeningLine); "" if nothing
    std::vector<std::string> images;  // absolute paths; for an NPC, the base path without "_Down.png", then its other looks'
    float drawScale = 4.0f;           // GameConfig::SCALE; items 3
    float offsetX = 0, offsetY = 0;   // world units: props offset*SCALE/3, NPCs visualOffsetY*SCALE/3 + 24, tiles yOffset
    float baseZ = 0;
    bool dynamicZ = false;
    bool walkable = true;
    bool npcVisible = true;           // npcs.json "visible"
    nlohmann::json visibleIf;         // raw; null if none (the caller parses it with its Rules)
    std::vector<nlohmann::json> lookIf;   // NPC: each look's "if", raw, for images[1], images[2]...
    std::string facing = "Down";
    std::string sightDirection;
    int sightRange = 0;
    bool moves = false;               // an NPC that wanders or patrols
    bool patrols = false;             // an NPC that patrols: its cells in npcs.json are the map's, not its own
    bool talks = false;               // an NPC with something to say
    bool acts = false;                // an NPC who does something when talked to: "then", or a conversation tree
    std::optional<LightSource> light;           // prop: props.json "light" (phase 41)
    std::optional<ParticleSettings> particles;  // prop: props.json "particles"
    std::string file;                 // the JSON file and where its "id" is
    int line = 1, col = 1;
};

// What an npcs.json entry says the first time it is talked to: the first line of
// its last dialogue entry (the earlier ones wait for flags), or "(dialogue ID)". "" if it has none.
std::string NpcOpeningLine(const nlohmann::json& npc);

class MapCatalog {
public:
    // Reads <resourceRoot>/data/*.json. Problems go to `errors` naming file and
    // field ("props.json: prop 7: offsetX: must be a number"); a bad field
    // keeps its default and the entry stays. The values only the game reads (an
    // item's price, how an NPC moves) are judged here too.
    static MapCatalog Load(const std::string& resourceRoot, std::vector<std::string>& errors);

    // groundLayer: a tile id; otherwise a props-layer id (NPC, prop or item). nullptr if unknown.
    const CatalogEntry* Find(int id, bool groundLayer) const;
    const std::vector<CatalogEntry>& Entries() const { return m_Entries; }

    // The image the game shows for an NPC facing `facing`: "<base>_<Dir>.png",
    // with NPC::LoadSprites' borrowing between directions and its Grant
    // fallback; "" if even Grant is missing. `exists` is asked about full paths.
    static std::string NpcSprite(const std::string& base, const std::string& facing,
                                 const std::function<bool(const std::string&)>& exists);

    // Map::IsWalkable steps 1-3, inverted: a missing or solid tile, a solid prop
    // or an item makes the cell solid. NPCs, vehicles and the player are not static.
    bool StaticSolid(int groundId, int propId) const;
    // An NPC that is always there and stays on its cell, so its cell is as good as solid.
    static bool AlwaysBlocks(const CatalogEntry& e);

    std::string root;   // the resource root, with "/" and no trailing slash

private:
    std::vector<CatalogEntry> m_Entries;
    std::map<int, size_t> m_Tiles, m_PropsLayer;
};
