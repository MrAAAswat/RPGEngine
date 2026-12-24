#include "MapChecks.hpp"

#include "GameConfig.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <utility>

namespace fs = std::filesystem;

namespace MapChecks {
namespace {

using ContentTools::Warp;

constexpr std::pair<int, int> NEIGHBOURS[] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};

std::string Cell(int x, int y) { return std::to_string(x) + " " + std::to_string(y); }

std::string Name(const Warp& w) {   // as connections.txt writes it
    return w.from + " " + Cell(w.fx, w.fy) + " -> " + w.to + " " + Cell(w.tx, w.ty) + ": ";
}

// Why the player can't stand on a cell; "" if they can.
std::string WhySolid(const MapPreview::MapLayers& map, int x, int y, const MapCatalog& catalog) {
    const int ground = MapGrid::CellAt(map.ground.cells, x, y, -1), prop = MapGrid::CellAt(map.props.cells, x, y, -1);
    if (!catalog.StaticSolid(ground, prop)) return "";
    const CatalogEntry* tile = catalog.Find(ground, true);
    if (ground == -1) return "no ground tile";
    if (!tile) return "unknown ground tile " + std::to_string(ground);
    if (!tile->walkable) return "ground tile " + std::to_string(ground) + " " + tile->label;
    const CatalogEntry* e = catalog.Find(prop, false);
    return (e->kind == EntryKind::ITEM ? "item " : "prop ") + std::to_string(prop) + " " + e->label;
}

int PropAt(const MapPreview::MapLayers& map, int x, int y) { return MapGrid::CellAt(map.props.cells, x, y, -1); }

// "no such map" or "outside it"; "" if the cell is there.
std::string WhyNowhere(const std::string& map, int x, int y, MapSet& maps) {
    if (!maps.Exists(map)) {
        const std::string closest = ContentTools::ClosestName(map, maps.Names());
        return "there is no map \"" + map + "\"" + (closest.empty() ? "" : "; did you mean \"" + closest + "\"?");
    }
    const auto& layers = maps.Get(map);
    if (!layers.sound) return "";
    const int w = static_cast<int>(layers.ground.cells[0].size()), h = static_cast<int>(layers.ground.cells.size());
    if (x >= 0 && y >= 0 && x < w && y < h) return "";
    return Cell(x, y) + " is outside " + map + ", which is " + std::to_string(w) + "x" + std::to_string(h) + " cells (x 0-" +
           std::to_string(w - 1) + ", y 0-" + std::to_string(h - 1) + ")";
}

// The player stands on the source cell and bumps into a 990 next to it (Player.cpp:111).
std::string WhyNeverTriggers(const Warp& w, MapSet& maps) {
    const auto& map = maps.Get(w.from);
    const MapCatalog& catalog = maps.Catalog();
    const std::string here = w.from + " " + Cell(w.fx, w.fy);
    if (PropAt(map, w.fx, w.fy) == GameConfig::PROP_INVISIBLE_DOOR) {
        std::vector<std::string> stand;
        for (const auto& [dx, dy] : NEIGHBOURS)
            if (WhySolid(map, w.fx + dx, w.fy + dy, catalog).empty()) stand.push_back(Cell(w.fx + dx, w.fy + dy));
        std::string text = here + " is the door (990) itself; use the walkable cell in front of it, where the player stands";
        for (size_t i = 0; i < stand.size(); ++i)
            text += (i == 0 ? ": " : i + 1 == stand.size() ? " or " : ", ") + stand[i];
        return text;
    }
    if (const std::string why = WhySolid(map, w.fx, w.fy, catalog); !why.empty())
        return here + " is not walkable (" + why + "), so the warp can never trigger";
    for (const auto& [dx, dy] : NEIGHBOURS)
        if (PropAt(map, w.fx + dx, w.fy + dy) == GameConfig::PROP_INVISIBLE_DOOR) return "";
    return here + " has no door (990) next to it, so the warp can never trigger";
}

}  // namespace

bool IsGenerated(const std::string& map) { return map.rfind("GENERATED_", 0) == 0; }
bool LandingUnused(const Warp& warp) { return IsGenerated(warp.from); }

MapSet::MapSet(const MapCatalog& catalog) : m_Catalog(&catalog), m_Names(ContentTools::MapNames(catalog.root)) {}

namespace {
fs::file_time_type TimeOf(const std::string& path) {
    std::error_code ec;
    const auto time = fs::last_write_time(fs::u8path(path), ec);
    return ec ? fs::file_time_type::min() : time;
}
std::string LayerPath(const MapCatalog& catalog, const std::string& map, const char* layer) {
    return catalog.root + "/maps/" + map + layer;
}
}  // namespace

void MapSet::Refresh() {
    m_Names = ContentTools::MapNames(m_Catalog->root);   // maps may have been added
    auto changed = [&](const std::string& path) {
        const auto it = m_Times.find(path);
        return it == m_Times.end() || it->second != TimeOf(path);
    };
    for (auto it = m_Maps.begin(); it != m_Maps.end();)
        if (changed(LayerPath(*m_Catalog, it->first, "_ground.csv")) || changed(LayerPath(*m_Catalog, it->first, "_props.csv")))
            it = m_Maps.erase(it);
        else
            ++it;
    bool data = false;
    for (const auto& [file, bytes] : m_DataBytes) {
        std::string now;
        std::ifstream in(fs::u8path(m_Catalog->root + "/data/" + file), std::ios::binary);
        if (in) now.assign(std::istreambuf_iterator<char>(in), {});
        data = data || now != bytes;
    }
    if (data) {   // what was taken from them goes too
        m_DataBytes.clear();
        m_Data.clear();
        m_EffectLandings.clear();
        m_Music.clear();
        m_Zones.clear();
        m_ReadEffects = m_ReadMusic = m_ReadZones = false;
    }
}

bool MapSet::Exists(const std::string& map) const { return std::binary_search(m_Names.begin(), m_Names.end(), map); }

void MapSet::Put(const std::string& map, MapPreview::MapLayers layers) {
    for (const char* layer : {"_ground.csv", "_props.csv"}) {
        const std::string path = LayerPath(*m_Catalog, map, layer);
        m_Times[path] = TimeOf(path);
    }
    m_Maps[map] = std::move(layers);
}

const MapPreview::MapLayers& MapSet::Get(const std::string& map) {
    const auto it = m_Maps.find(map);
    if (it != m_Maps.end()) return it->second;
    for (const char* layer : {"_ground.csv", "_props.csv"}) {   // times first: a change while reading is seen next time
        const std::string path = LayerPath(*m_Catalog, map, layer);
        m_Times[path] = TimeOf(path);
    }
    return m_Maps.emplace(map, MapPreview::ReadLayers(map, *m_Catalog)).first->second;
}

std::vector<WarpFinding> WarpErrors(const Warp& w, MapSet& maps) {
    std::vector<WarpFinding> found;
    auto add = [&](bool atSource, const std::string& problem) {
        if (!problem.empty()) found.push_back({true, atSource, Name(w) + problem});
        return !problem.empty();
    };
    auto judged = [&](const std::string& map) { return maps.Exists(map) && maps.Get(map).sound; };
    if (!IsGenerated(w.from) && !add(true, WhyNowhere(w.from, w.fx, w.fy, maps)) && judged(w.from))
        add(true, WhyNeverTriggers(w, maps));
    if (!IsGenerated(w.to) && !add(false, WhyNowhere(w.to, w.tx, w.ty, maps)) && judged(w.to) && !LandingUnused(w) &&
        // Landing on a door (990) is how warps into buildings work: the player steps off it.
        PropAt(maps.Get(w.to), w.tx, w.ty) != GameConfig::PROP_INVISIBLE_DOOR) {
        const std::string why = WhySolid(maps.Get(w.to), w.tx, w.ty, maps.Catalog());
        if (!why.empty()) add(false, "it lands on a cell that is not walkable (" + why + ")");
    }
    return found;
}

Diagnostic AtWarp(const WarpFinding& finding, const Warp& w, const std::string& map, MapSet& maps) {
    Diagnostic d{maps.Catalog().root + "/maps/connections.txt", w.line, finding.atSource ? w.fromCol : w.toCol,
                 finding.error, finding.text};
    const bool source = w.from == map && (finding.atSource || w.to != map);
    if ((!source && w.to != map) || !maps.Exists(map)) return d;
    // A point outside the map: the nearest cell it has.
    const MapLayer& ground = maps.Get(map).ground.cells;
    if (ground.empty() || ground[0].empty()) return d;
    d.y = std::clamp(source ? w.fy : w.ty, 0, static_cast<int>(ground.size()) - 1);
    d.x = std::clamp(source ? w.fx : w.tx, 0, static_cast<int>(ground[0].size()) - 1);
    return d;
}

// ---- Warnings ----

namespace {

using json = nlohmann::json;

// Every {"warp": "MAP X Y"}, however deep.
void FindWarpEffects(const json& j, std::map<std::string, std::vector<glm::ivec2>>& out) {
    if (j.is_object() && j.contains("warp") && j["warp"].is_string()) {
        std::istringstream in(j["warp"].get<std::string>());
        std::string map;
        glm::ivec2 cell;
        if (in >> map >> cell.x >> cell.y) out[map].push_back(cell);
    }
    if (!j.is_structured()) return;
    for (const auto& child : j) FindWarpEffects(child, out);
}

// The map a name means: itself, or the map it is a typo of.
std::string Meant(const std::string& name, const MapSet& maps) {
    return maps.Exists(name) ? name : ContentTools::ClosestName(name, maps.Names());
}

// Misspelled names count as the map they mean: they have an error of their own.
bool LeadsBack(const std::string& from, const std::string& to, const std::vector<Warp>& warps, const MapSet& maps) {
    std::set<std::string> seen = {from};
    std::vector<std::string> open = {from};
    while (!open.empty()) {
        const std::string here = open.back();
        open.pop_back();
        if (here == to) return true;
        for (const auto& w : warps)
            if (Meant(w.from, maps) == here && seen.insert(Meant(w.to, maps)).second) open.push_back(Meant(w.to, maps));
    }
    return false;
}

class MapWarnings {
public:
    MapWarnings(const std::string& map, const std::vector<Warp>& warps, MapSet& maps)
        : m_Map(map), m_Warps(warps), m_Maps(maps), m_Layers(maps.Get(map)) {}

    std::vector<Diagnostic> Run() {
        CheckWarps();
        CheckMusic();
        if (!m_Layers.sound) return std::move(m_Found);
        CheckDoors();
        CheckReach();
        return std::move(m_Found);
    }

private:
    int Width() const { return static_cast<int>(m_Layers.ground.cells[0].size()); }
    int Height() const { return static_cast<int>(m_Layers.ground.cells.size()); }
    int Prop(int x, int y) const { return PropAt(m_Layers, x, y); }
    void AtCell(int x, int y, const std::string& text) {
        m_Found.push_back(MapPreview::CellDiagnostic(m_Layers.props, x, y, false, text));
    }

    void CheckWarps() {
        std::set<std::string> oneWay;   // maps already reported, so a room with two doors is said once
        for (size_t i = 0; i < m_Warps.size(); ++i) {
            const Warp& w = m_Warps[i];
            if ((w.from != m_Map && w.to != m_Map) || IsGenerated(w.from)) continue;
            auto warn = [&](const std::string& text) {
                m_Found.push_back(AtWarp({false, true, Name(w) + text}, w, m_Map, m_Maps));
            };
            // Map::LoadConnections keeps the last line for a cell.
            const auto later = std::find_if(m_Warps.rbegin(), m_Warps.rend() - static_cast<long>(i) - 1, [&](const Warp& o) {
                return o.from == w.from && o.fx == w.fx && o.fy == w.fy;
            });
            if (later != m_Warps.rend() - static_cast<long>(i) - 1) {
                warn("never used, because line " + std::to_string(later->line) + " starts from the same cell and replaces it");
                continue;
            }
            if (IsGenerated(w.to) || !WarpErrors(w, m_Maps).empty() || LeadsBack(w.to, w.from, m_Warps, m_Maps)) continue;
            if (!oneWay.insert(w.from + " " + w.to).second) continue;
            warn("there is no way back: no warps lead from " + w.to + " to " + w.from);
            m_NoWayOut |= w.to == m_Map;
        }
    }

    void CheckMusic() {
        const auto& music = m_Maps.Music();
        const auto fallback = music.find("DEFAULT");
        if (fallback == music.end() || music.count(m_Map)) return;
        // Only when it can be heard: a map that plays what the one before it plays is fine without an entry.
        for (const auto& w : m_Warps) {
            const auto before = music.find(w.from);
            if (w.to != m_Map || before == music.end() || before->second == fallback->second) continue;
            m_Found.push_back({m_Maps.Catalog().root + "/data/bgm_mapping.json", 1, 1, false,
                               "no music for " + m_Map + ": walking in from " + w.from + " changes the music to DEFAULT"});
            return;
        }
    }

    void CheckDoors() {
        if (m_NoWayOut) return;   // a door is waiting for the missing warp
        std::set<std::pair<int, int>> used;
        for (const auto& w : m_Warps) {
            if (Meant(w.from, m_Maps) != m_Map) continue;
            if (!WarpErrors(w, m_Maps).empty()) return;   // fixing that warp may well use the door
            for (const auto& [dx, dy] : NEIGHBOURS) used.insert({w.fx + dx, w.fy + dy});
        }
        auto canStandBeside = [&](int x, int y) {
            return std::any_of(std::begin(NEIGHBOURS), std::end(NEIGHBOURS), [&](const auto& n) {
                return WhySolid(m_Layers, x + n.first, y + n.second, m_Maps.Catalog()).empty();
            });
        };
        for (int y = 0; y < Height(); ++y)
            for (int x = 0; x < Width(); ++x)
                if (Prop(x, y) == GameConfig::PROP_INVISIBLE_DOOR && !used.count({x, y}) && canStandBeside(x, y))
                    AtCell(x, y, "door (990) at " + MapPreview::Where(m_Map, x, y) +
                                     ": no warp starts next to it, so it does nothing");
    }

    // Walks from every cell the player can enter on. NPCs that can be away and
    // items (they can be picked up) don't stop them.
    void CheckReach() {
        const MapCatalog& catalog = m_Maps.Catalog();
        std::vector<glm::ivec2> open = m_Maps.EffectLandings(m_Map);
        for (const auto& w : m_Warps)
            if (w.to == m_Map && !LandingUnused(w)) open.push_back({w.tx, w.ty});
        std::set<std::pair<int, int>> reached;
        auto enter = [&](int x, int y) {
            if (x >= 0 && y >= 0 && x < Width() && y < Height() && reached.insert({x, y}).second) open.push_back({x, y});
        };
        std::vector<glm::ivec2> start;
        start.swap(open);
        for (const auto& c : start) enter(c.x, c.y);
        if (reached.empty()) return;
        while (!open.empty()) {
            const glm::ivec2 c = open.back();
            open.pop_back();
            for (const auto& [dx, dy] : NEIGHBOURS) {
                const int x = c.x + dx, y = c.y + dy;
                const CatalogEntry* e = catalog.Find(Prop(x, y), false);
                const bool item = e && e->kind == EntryKind::ITEM;
                if (catalog.StaticSolid(MapGrid::CellAt(m_Layers.ground.cells, x, y, -1), item ? -1 : Prop(x, y))) continue;
                if (e && MapCatalog::AlwaysBlocks(*e)) continue;
                enter(x, y);
            }
        }
        for (int y = 0; y < Height(); ++y)
            for (int x = 0; x < Width(); ++x) {
                const CatalogEntry* e = catalog.Find(Prop(x, y), false);
                if (!e) continue;
                // An NPC that walks, or has nothing to say, is not missed.
                const bool npc = e->kind == EntryKind::NPC && e->talks && !e->moves && e->sightRange <= 0;
                if (!npc && e->kind != EntryKind::ITEM) continue;
                bool near = reached.count({x, y}) > 0;
                for (const auto& [dx, dy] : NEIGHBOURS) {
                    near |= reached.count({x + dx, y + dy}) > 0;
                    // Across a counter (App::HandleOverworldInteraction).
                    near |= npc && Prop(x + dx, y + dy) == GameConfig::PROP_INTERACTABLE_WALL && reached.count({x + 2 * dx, y + 2 * dy}) > 0;
                }
                if (!near)
                    AtCell(x, y, (npc ? "NPC " + std::to_string(e->id) + " \"" + e->label + "\"" : "item " + std::to_string(e->id) + " " + e->label) + " at " +
                                     MapPreview::Where(m_Map, x, y) + ": the player can't get to it from where they enter");
            }
    }

    const std::string& m_Map;
    const std::vector<Warp>& m_Warps;
    MapSet& m_Maps;
    const MapPreview::MapLayers& m_Layers;
    std::vector<Diagnostic> m_Found;
    bool m_NoWayOut = false;
};

}  // namespace

const json& MapSet::Data(const std::string& file) {
    const auto it = m_Data.find(file);
    if (it != m_Data.end()) return it->second;
    std::string bytes;   // "" if it can't be read
    std::ifstream in(fs::u8path(m_Catalog->root + "/data/" + file), std::ios::binary);
    if (in) bytes.assign(std::istreambuf_iterator<char>(in), {});
    m_DataBytes[file] = bytes;
    return m_Data.emplace(file, in ? json::parse(bytes, nullptr, false) : json()).first->second;
}

const std::vector<glm::ivec2>& MapSet::EffectLandings(const std::string& map) {
    if (!m_ReadEffects)
        for (const char* file : {"npcs.json", "triggers.json", "dialogues.json"}) FindWarpEffects(Data(file), m_EffectLandings);
    m_ReadEffects = true;
    return m_EffectLandings[map];
}

const std::map<std::string, std::string>& MapSet::Music() {
    if (!m_ReadMusic)
        if (const json& music = Data("bgm_mapping.json"); music.is_object())
            for (const auto& [map, file] : music.items())
                if (file.is_string()) m_Music[map] = file.get<std::string>();
    m_ReadMusic = true;
    return m_Music;
}

const std::vector<Zone>& MapSet::AllZones() {
    if (!m_ReadZones) {
        Zones zones;
        std::vector<std::string> formatErrors;   // the content checks report them
        zones.Define(Data("zones.json"), formatErrors);
        m_Zones = zones.All();
    }
    m_ReadZones = true;
    return m_Zones;
}

std::vector<Diagnostic> ZoneErrors(MapSet& maps) {
    std::vector<Diagnostic> found;
    const std::string path = maps.Catalog().root + "/data/zones.json";
    for (const auto& zone : maps.AllZones()) {
        std::string problem;
        if (IsGenerated(zone.map)) continue;
        if (!maps.Exists(zone.map)) {
            const std::string closest = ContentTools::ClosestName(zone.map, maps.Names());
            problem = "there is no map \"" + zone.map + "\"" + (closest.empty() ? "" : "; did you mean \"" + closest + "\"?");
        } else {
            const MapLayer &ground = maps.Get(zone.map).ground.cells, &props = maps.Get(zone.map).props.cells;
            if (!maps.Get(zone.map).sound) continue;   // that map's own errors come first
            const int w = static_cast<int>(ground[0].size()), h = static_cast<int>(ground.size());
            bool walkable = false;
            for (int y = zone.y; y < std::min(h, zone.y + zone.h); ++y)
                for (int x = zone.x; x < std::min(w, zone.x + zone.w); ++x)
                    walkable |= !maps.Catalog().StaticSolid(MapGrid::CellAt(ground, x, y, -1), MapGrid::CellAt(props, x, y, -1));
            if (zone.x + zone.w > w || zone.y + zone.h > h)
                problem = "reaches outside " + zone.map + " (" + std::to_string(w) + "x" + std::to_string(h) + ")";
            else if (!walkable) problem = "the player can't walk on any of it";
        }
        if (problem.empty()) continue;
        Diagnostic d{path, 1, 1, true, "zone \"" + zone.id + "\": " + problem};
        std::ifstream in(fs::u8path(path), std::ios::binary);
        int line = 1;
        for (std::string text; std::getline(in, text); ++line)
            if (const size_t at = text.find("\"" + zone.id + "\""); at != std::string::npos) {
                d.line = line;
                d.col = static_cast<int>(at) + 1;
                break;
            }
        found.push_back(std::move(d));
    }
    return found;
}

std::string NamesOfCells(const std::string& map, const MapLayer& props, const std::vector<Warp>& warps, MapSet& maps) {
    std::vector<std::string> names;
    auto count = [&](size_t n, const std::string& thing, const std::string& where) {
        if (n > 0) names.push_back(std::to_string(n) + " " + thing + (n == 1 ? "" : "s") + where);
    };
    count(static_cast<size_t>(std::count_if(warps.begin(), warps.end(), [&](const Warp& w) { return w.from == map || w.to == map; })),
          "warp", " in connections.txt");
    count(maps.EffectLandings(map).size(), "warp effect", " in the data files");
    const auto& zones = maps.AllZones();
    count(static_cast<size_t>(std::count_if(zones.begin(), zones.end(), [&](const Zone& z) { return z.map == map; })), "zone", " in zones.json");
    if (const json& file = maps.Data("triggers.json"); file.is_object() && file.contains("triggers") && file["triggers"].is_array())
        count(static_cast<size_t>(std::count_if(file["triggers"].begin(), file["triggers"].end(), [&](const json& t) {
                  return t.is_object() && t.contains("map") && t["map"] == map && (t.contains("x") || t.contains("y"));
              })),
              "trigger", " with x and y in triggers.json");
    std::set<int> placed;
    for (const auto& row : props) placed.insert(row.begin(), row.end());
    const json& data = maps.Data("npcs.json");
    if (data.is_object() && data.contains("npcs") && data["npcs"].is_array())
        for (const auto& npc : data["npcs"]) {
            if (!npc.is_object() || !npc.contains("id") || !npc["id"].is_number_integer() || !placed.count(npc["id"].get<int>())) continue;
            const json points = npc.value("movement", json::object());
            if (points.is_object() && points.contains("patrolPoints") && !points["patrolPoints"].empty())
                names.push_back("the patrol points of NPC " + std::to_string(npc["id"].get<int>()));
        }
    std::string text;
    for (const auto& name : names) text += (text.empty() ? "" : ", ") + name;
    return text;
}

std::vector<Diagnostic> Warnings(const std::string& map, const std::vector<Warp>& warps, MapSet& maps) {
    if (!maps.Exists(map) || IsGenerated(map)) return {};
    return MapWarnings(map, warps, maps).Run();
}

}  // namespace MapChecks
