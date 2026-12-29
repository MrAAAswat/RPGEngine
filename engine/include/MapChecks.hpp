#pragma once
// Checks of how maps are joined (every warp in connections.txt), of what the
// player can't get to and of things a map probably forgot. The map preview, the
// viewer and --check all use these, so they say the same.
#include "ContentTools.hpp"
#include "GameDefinition.hpp"
#include "MapPreview.hpp"
#include "Sight.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace MapChecks {

class Walk;   // every cell of a map the player can walk to

// The maps on disk, each read once and only when asked for.
class MapSet {
public:
    // `start`: where a new game begins (the game's own; tests say another).
    explicit MapSet(const MapCatalog& catalog, StartPosition start = MakeGame()->Start());
    // Forgets what changed on disk since it was read: a map whose CSVs have
    // another time, and what came from a data file whose bytes changed. The map
    // editor keeps one MapSet and calls this before each rebuild, so only those
    // are read again. (The catalog must not change; make a new MapSet for a new one.)
    void Refresh();
    // The layers of `map` as just read (MapPreview::Build gives the map it builds).
    void Put(const std::string& map, MapPreview::MapLayers layers);
    // The catalog was moved to `moved` (the same entries): what was read stays.
    void Rebind(const MapCatalog& moved) { m_Catalog = &moved; }
    bool Exists(const std::string& map) const;
    const MapPreview::MapLayers& Get(const std::string& map);   // only for a map that exists
    const std::vector<std::string>& Names() const { return m_Names; }
    const MapCatalog& Catalog() const { return *m_Catalog; }
    const StartPosition& Start() const { return m_Start; }
    void SetStart(StartPosition start) { m_Start = std::move(start); }   // the map editor changed it
    // Cells that a "warp" effect in npcs.json, triggers.json or dialogues.json can put the player on.
    const std::vector<glm::ivec2>& EffectLandings(const std::string& map);
    // The walk of `map`, whose layers must be sound; walked again only when they or its ways in change.
    const Walk& WalkOf(const std::string& map, const std::vector<ContentTools::Warp>& warps);
    // For each cell of `map` (y * width + x), whose layers must be sound: which part of the map it is
    // in, the same number for cells the player can walk between; -1 where they can never stand.
    const std::vector<int>& PartsOf(const std::string& map);
    // bgm_mapping.json: map -> file, and "DEFAULT" for the maps it leaves out. Empty if it can't be read.
    const std::map<std::string, std::string>& Music();

    // The zones of zones.json that are well formed.
    const std::vector<Zone>& AllZones();
    // data/<file> parsed (null if it can't be read), read once until Refresh finds it changed.
    const nlohmann::json& Data(const std::string& file);

private:
    const MapCatalog* m_Catalog;
    StartPosition m_Start;
    std::vector<std::string> m_Names;
    std::map<std::string, MapPreview::MapLayers> m_Maps;
    std::map<std::string, std::shared_ptr<const Walk>> m_Walks;
    std::map<std::string, std::vector<int>> m_Parts;
    std::map<std::string, nlohmann::json> m_Data;
    std::map<std::string, std::string> m_DataBytes;                   // each data file read, as it was then
    std::map<std::string, std::filesystem::file_time_type> m_Times;   // each map CSV read, as it was then
    std::map<std::string, std::vector<glm::ivec2>> m_EffectLandings;
    std::map<std::string, std::string> m_Music;
    std::vector<Zone> m_Zones;
    bool m_ReadEffects = false, m_ReadMusic = false, m_ReadZones = false;
};

// bgm_mapping.json's music: map -> file, "DEFAULT" for the maps it leaves out. The game reads it with
// this too. A value that isn't text is named ("bgm_mapping.json: Cave: must be text") and left out.
std::map<std::string, std::string> ReadMusic(const nlohmann::json& file, std::vector<std::string>& errors);

// zones.json: maps that don't exist, zones outside their map or where nobody can walk.
// (Its format is judged by Zones::Define.)
std::vector<Diagnostic> ZoneErrors(MapSet& maps);

// What the player can't get to on `map` from where they enter it (where a warp or a
// warp effect lands, or a new game begins). Only what nothing in the data can take
// away is in the way: people who can be away or walk, and items, are not. Errors: what
// the story needs, that is an item, a person who does something when talked to or whom a
// trigger waits for, and a zone or a cell to examine that a trigger waits at. Warnings:
// people who only talk, and a person or an item that can be reached at another place,
// on this map or another. Nothing for a map nobody can enter, but for a trigger that
// waits at a cell outside it.
// Also a warp whose standing cell the player can't walk to, from a new game's start on: an
// error if no other warp they can use, nor a warp effect, leads to its map (or to the part of
// it that it lands in), else a warning. Only on a map they can enter, and once for doors side by side.
std::vector<Diagnostic> Unreached(const std::string& map, const std::vector<ContentTools::Warp>& warps, MapSet& maps);
std::vector<Diagnostic> ReachErrors(MapSet& maps);   // the errors of every map
// Why a new game can't begin where the game says: no such map, a cell outside it, or one nobody can
// stand on. At its place in game.json, if the game has one.
std::vector<Diagnostic> StartErrors(MapSet& maps);

// The cells somebody at x,y looks over (Sight::Cells), up to the first that never
// opens: a wall, or a person who always stands there. Empty without "sightRange".
std::vector<Sight::Cell> SightOf(const MapPreview::MapLayers& map, int x, int y, const CatalogEntry& npc, const MapCatalog& catalog);

// Who could ever see the player, for the checks that play the story from the data files. Reads the
// maps when first asked.
class Watchers {
public:
    explicit Watchers(std::string root) : m_Root(std::move(root)) {}
    // Whether the NPC `id` sees a cell from a place they have on `map`: always if they walk about, and
    // if they face a cell the player can arrive on. Also true where it can't be judged (a map without
    // files or with errors).
    bool See(int id, const std::string& map);

private:
    std::string m_Root;
    std::unique_ptr<MapCatalog> m_Catalog;
    std::vector<ContentTools::Warp> m_Warps;
    std::unique_ptr<MapSet> m_Maps;
};

// Something about one warp. Each mistake is one finding, however many rules it breaks.
struct WarpFinding {
    bool error = true;
    bool atSource = true;   // the end it is about
    std::string text;       // "T 0 0 -> X 1 1: T 0 0 has no door (990) next to it, ..."
};
// Why `warp` can't work; empty if it can. Cells of a map whose layers are
// broken aren't judged: that map's own errors come first.
std::vector<WarpFinding> WarpErrors(const ContentTools::Warp& warp, MapSet& maps);

// The finding as a message at its line of connections.txt. Seen from `map`,
// which the warp starts or lands on, it has a cell of that map to go to.
Diagnostic AtWarp(const WarpFinding& finding, const ContentTools::Warp& warp, const std::string& map, MapSet& maps);

// Mistakes that break nothing but are probably not meant, seen from `map`: a
// door no warp uses, two warps from one cell, a warp with no way back, music
// that changes to DEFAULT on the way in, and somebody who watches but looks
// straight at a wall. Never errors.
std::vector<Diagnostic> Warnings(const std::string& map, const std::vector<ContentTools::Warp>& warps, MapSet& maps);

// What refers to cells of `map` by their numbers, outside its own CSVs: "2 warps
// in connections.txt, a warp effect"; "" if nothing does. `props` is its props layer.
std::string NamesOfCells(const std::string& map, const MapLayer& props, const std::vector<ContentTools::Warp>& warps, MapSet& maps);

// Out of a generated map the game sends the player back where they came in
// (App::HandleOverworldWarping), so that landing in connections.txt is never used.
bool LandingUnused(const ContentTools::Warp& warp);
bool IsGenerated(const std::string& map);

}  // namespace MapChecks
