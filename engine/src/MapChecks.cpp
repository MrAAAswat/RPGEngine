#include "MapChecks.hpp"

#include "Fields.hpp"
#include "GameFile.hpp"
#include "GameConfig.hpp"
#include "JsonEdit.hpp"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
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

// As the checks name what is on a cell: prop 999 WALL, item 300 Card, NPC 103 "Chief".
std::string Name(const CatalogEntry& e) {
    if (e.kind == EntryKind::NPC) return "NPC " + std::to_string(e.id) + " \"" + e.label + "\"";
    return (e.kind == EntryKind::ITEM ? "item " : "prop ") + std::to_string(e.id) + (e.label.empty() ? "" : " " + e.label);
}

// Why the player can't stand on a cell; "" if they can.
std::string WhySolid(const MapPreview::MapLayers& map, int x, int y, const MapCatalog& catalog) {
    const int ground = MapGrid::CellAt(map.ground.cells, x, y, -1), prop = MapGrid::CellAt(map.props.cells, x, y, -1);
    if (!catalog.StaticSolid(ground, prop)) return "";
    const CatalogEntry* tile = catalog.Find(ground, true);
    if (ground == -1) return "no ground tile";
    if (!tile) return "unknown ground tile " + std::to_string(ground);
    if (!tile->walkable) return "ground tile " + std::to_string(ground) + " " + tile->label;
    return Name(*catalog.Find(prop, false));
}

int PropAt(const MapPreview::MapLayers& map, int x, int y) { return MapGrid::CellAt(map.props.cells, x, y, -1); }

// Whether the player can ever stand on a cell. What can go is no wall: a person
// who can be away or walks leaves theirs, and an item can be picked up.
bool CanBeFree(const MapPreview::MapLayers& map, int x, int y, const MapCatalog& catalog) {
    const int prop = PropAt(map, x, y);
    const CatalogEntry* e = catalog.Find(prop, false);
    if (e && MapCatalog::AlwaysBlocks(*e)) return false;
    const bool item = e && e->kind == EntryKind::ITEM;
    return !catalog.StaticSolid(MapGrid::CellAt(map.ground.cells, x, y, -1), item ? -1 : prop);
}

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

MapSet::MapSet(const MapCatalog& catalog, StartPosition start)
    : m_Catalog(&catalog), m_Start(std::move(start)), m_Names(ContentTools::MapNames(catalog.root)) {}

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
        if (changed(LayerPath(*m_Catalog, it->first, "_ground.csv")) || changed(LayerPath(*m_Catalog, it->first, "_props.csv"))) {
            m_Walks.erase(it->first);
            m_Parts.erase(it->first);
            it = m_Maps.erase(it);
        } else {
            ++it;
        }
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
    m_Walks.erase(map);
    m_Parts.erase(map);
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

// ---- What the player can't get to ----

using json = nlohmann::json;

// Every cell of a map the player can ever walk to, from each cell they can enter it on.
class Walk {
public:
    Walk(const MapPreview::MapLayers& layers, std::vector<glm::ivec2> from, const MapCatalog& catalog)
        : m_Layers(layers), m_From(std::move(from)), m_W(static_cast<int>(m_Layers.ground.cells[0].size())),
          m_H(static_cast<int>(m_Layers.ground.cells.size())), m_Reached(static_cast<size_t>(m_W) * m_H, 0) {
        std::vector<glm::ivec2> open;
        auto enter = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= m_W || y >= m_H || Reaches(x, y)) return;
            m_Reached[static_cast<size_t>(y) * m_W + x] = 1;
            open.push_back({x, y});
        };
        for (const auto& c : m_From) enter(c.x, c.y);
        m_Entered = !open.empty();
        while (!open.empty()) {
            const glm::ivec2 c = open.back();
            open.pop_back();
            for (const auto& [dx, dy] : NEIGHBOURS)
                if (!Reaches(c.x + dx, c.y + dy) && CanBeFree(m_Layers, c.x + dx, c.y + dy, catalog))
                    enter(c.x + dx, c.y + dy);
        }
        for (int y = 0; y < m_H; ++y)
            for (int x = 0; x < m_W; ++x) {
                const CatalogEntry* e = catalog.Find(PropAt(m_Layers, x, y), false);
                if (!e || (e->kind != EntryKind::NPC && e->kind != EntryKind::ITEM) || m_Met.count(e->id)) continue;
                if (e->kind == EntryKind::NPC ? ReachesToTalk(x, y) : ReachesBeside(x, y)) m_Met.insert(e->id);
            }
    }

    const std::vector<glm::ivec2>& From() const { return m_From; }
    bool Meets(int id) const { return m_Met.count(id) > 0; }   // this person or item, at one of its places here
    bool Entered() const { return m_Entered; }   // false: there is no way onto the map
    bool Reaches(int x, int y) const {
        return x >= 0 && y >= 0 && x < m_W && y < m_H && m_Reached[static_cast<size_t>(y) * m_W + x];
    }
    // Near enough to pick up or examine what is on the cell...
    bool ReachesBeside(int x, int y) const {
        return Reaches(x, y) || std::any_of(std::begin(NEIGHBOURS), std::end(NEIGHBOURS),
                                            [&](const auto& n) { return Reaches(x + n.first, y + n.second); });
    }
    // ...or to talk to who is there: that goes across a counter too (App::HandleOverworldInteraction).
    bool ReachesToTalk(int x, int y) const {
        return ReachesBeside(x, y) || std::any_of(std::begin(NEIGHBOURS), std::end(NEIGHBOURS), [&](const auto& n) {
                   return PropAt(m_Layers, x + n.first, y + n.second) == GameConfig::PROP_INTERACTABLE_WALL &&
                          Reaches(x + 2 * n.first, y + 2 * n.second);
               });
    }

private:
    const MapPreview::MapLayers& m_Layers;   // MapSet's: it drops the walk when they change
    std::vector<glm::ivec2> m_From;
    int m_W, m_H;
    std::vector<char> m_Reached;   // w * h
    std::set<int> m_Met;
    bool m_Entered = false;
};

const Walk& MapSet::WalkOf(const std::string& map, const std::vector<Warp>& warps) {
    std::vector<glm::ivec2> from = EffectLandings(map);
    for (const auto& w : warps)
        if (w.to == map && !LandingUnused(w)) from.push_back({w.tx, w.ty});
    if (m_Start.map == map) from.push_back({m_Start.x, m_Start.y});
    auto& walk = m_Walks[map];
    if (!walk || walk->From() != from) walk = std::make_shared<const Walk>(Get(map), std::move(from), *m_Catalog);
    return *walk;
}

const std::vector<int>& MapSet::PartsOf(const std::string& map) {
    const auto [it, fresh] = m_Parts.try_emplace(map);
    std::vector<int>& part = it->second;
    if (!fresh) return part;
    const MapPreview::MapLayers& layers = Get(map);
    const int w = static_cast<int>(layers.ground.cells[0].size()), h = static_cast<int>(layers.ground.cells.size());
    part.assign(static_cast<size_t>(w) * h, -1);
    int count = 0;
    std::vector<glm::ivec2> open;
    const auto enter = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h || part[static_cast<size_t>(y) * w + x] != -1 || !CanBeFree(layers, x, y, *m_Catalog)) return false;
        part[static_cast<size_t>(y) * w + x] = count;
        open.push_back({x, y});
        return true;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!enter(x, y)) continue;
            while (!open.empty()) {
                const glm::ivec2 c = open.back();
                open.pop_back();
                for (const auto& [dx, dy] : NEIGHBOURS) enter(c.x + dx, c.y + dy);
            }
            ++count;
        }
    return part;
}

namespace {

// Where the player can get to, going through the warps they can walk to.
class Travel {
public:
    Travel(const std::vector<Warp>& warps, MapSet& maps) : m_Warps(warps), m_Maps(maps), m_Usable(warps.size(), 0) {
        Land(maps.Start().map, maps.Start().x, maps.Start().y);
        for (const auto& map : maps.Names())
            for (const auto& c : maps.EffectLandings(map)) Land(map, c.x, c.y);
        std::map<std::pair<std::string, std::pair<int, int>>, size_t> last;   // Map::LoadConnections keeps the last line for a cell
        for (size_t i = 0; i < warps.size(); ++i) last[{warps[i].from, {warps[i].fx, warps[i].fy}}] = i;
        for (bool grew = true; grew;) {
            grew = false;
            for (const auto& [from, i] : last) {
                const Warp& w = warps[i];
                if (m_Usable[i] || LandingUnused(w) || !Entered(w.from) || !CanStand(w)) continue;
                m_Usable[i] = 1;
                grew = true;
                Land(w.to, w.tx, w.ty);
            }
        }
    }

    bool Entered(const std::string& map) const { return m_Entered.count(map) > 0; }
    bool Usable(size_t warp) const { return m_Usable[warp] != 0; }
    // Whether something else gets the player to where this warp, which they can't use, leads.
    bool LeadsThereToo(const Warp& w) {
        bool leads = m_Maps.Exists(w.to) && !m_Maps.EffectLandings(w.to).empty();
        for (size_t i = 0; i < m_Warps.size(); ++i) leads = leads || (m_Usable[i] && m_Warps[i].to == w.to);
        if (!leads || !m_Maps.Exists(w.to) || !m_Maps.Get(w.to).sound) return leads;
        const std::set<int> parts = PartsAt(w.to, w.tx, w.ty);
        const std::set<int>& reached = m_Reached[w.to];
        return std::any_of(parts.begin(), parts.end(), [&](int part) { return reached.count(part) > 0; });
    }
    // The parts of a map the player can be in when they land on a cell: they can step off one they can't step on.
    std::set<int> PartsAt(const std::string& map, int x, int y) {
        std::set<int> parts{PartAt(map, x, y)};
        if (*parts.begin() != -1) return parts;
        for (const auto& [dx, dy] : NEIGHBOURS) parts.insert(PartAt(map, x + dx, y + dy));
        parts.erase(-1);
        return parts;
    }

private:
    int PartAt(const std::string& map, int x, int y) {
        const auto& ground = m_Maps.Get(map).ground.cells;
        const int w = static_cast<int>(ground[0].size()), h = static_cast<int>(ground.size());
        return x < 0 || y < 0 || x >= w || y >= h ? -1 : m_Maps.PartsOf(map)[static_cast<size_t>(y) * w + x];
    }
    void Land(const std::string& map, int x, int y) {
        if (!m_Maps.Exists(map)) return;
        m_Entered.insert(map);
        if (m_Maps.Get(map).sound) m_Reached[map].merge(PartsAt(map, x, y));
    }
    // A map with a broken layer is taken to be open all over: its own errors come first.
    bool CanStand(const Warp& w) {
        return !m_Maps.Get(w.from).sound || m_Reached[w.from].count(PartAt(w.from, w.fx, w.fy)) > 0;
    }

    const std::vector<Warp>& m_Warps;
    MapSet& m_Maps;
    std::vector<char> m_Usable;
    std::set<std::string> m_Entered;
    std::map<std::string, std::set<int>> m_Reached;   // the parts of each map they can be in
};

void FindClosedWarps(const std::string& map, const std::vector<Warp>& warps, MapSet& maps, std::vector<Diagnostic>& found) {
    if (!maps.Exists(maps.Start().map)) return;   // nowhere to walk from
    Travel travel(warps, maps);
    if (!travel.Entered(map)) return;
    std::set<std::string> said;
    for (size_t i = 0; i < warps.size(); ++i) {
        const Warp& w = warps[i];
        if (w.from != map || travel.Usable(i) || !WarpErrors(w, maps).empty()) continue;
        const bool replaced = std::any_of(warps.begin() + static_cast<long>(i) + 1, warps.end(), [&](const Warp& o) {
            return o.from == w.from && o.fx == w.fx && o.fy == w.fy;
        });
        if (replaced) continue;   // Warnings says so
        std::string way = w.to;   // from the same part of this map to the same part of that one
        for (const int part : travel.PartsAt(map, w.fx, w.fy)) way += " " + std::to_string(part);
        if (maps.Exists(w.to) && maps.Get(w.to).sound)
            for (const int part : travel.PartsAt(w.to, w.tx, w.ty)) way += "," + std::to_string(part);
        if (!said.insert(way).second) continue;
        const bool another = travel.LeadsThereToo(w);
        found.push_back(AtWarp({!another, true, Name(w) + "the player can't walk to " + w.from + " " + Cell(w.fx, w.fy) +
                                                     " from where they enter" +
                                                     (another ? ", but " + w.to + " can be reached another way"
                                                               : ", and nothing else leads to " + w.to + " " + Cell(w.tx, w.ty))},
                               w, map, maps));
    }
}

// A trigger's field as the game compares it (Triggers::Define): text, or a number as
// text. "" if it is missing or neither; the triggers' own check reports that.
std::string Field(const json& trigger, const char* key) {
    const auto field = trigger.find(key);
    if (field == trigger.end()) return "";
    return field->is_string() ? field->get<std::string>() : field->is_number_integer() ? field->dump() : "";
}

std::optional<int> Number(const std::string& text) {
    int number = 0;
    const char* end = text.data() + text.size();
    const auto [read, error] = std::from_chars(text.data(), end, number);
    return error == std::errc() && read == end ? std::optional<int>(number) : std::nullopt;
}

// What the triggers wait for on one map, each with the ids of those triggers.
struct WaitedFor {
    std::map<std::string, std::vector<std::string>> zones;           // by id
    std::map<std::pair<int, int>, std::vector<std::string>> cells;   // to be examined, by y and x
    std::map<int, std::vector<std::string>> people;                  // by NPC id
};

WaitedFor WhatTriggersWaitFor(const std::string& map, MapSet& maps) {
    WaitedFor waited;
    const json& file = maps.Data("triggers.json");
    if (!file.is_object() || !file.contains("triggers") || !file["triggers"].is_array()) return waited;
    for (const auto& t : file["triggers"]) {
        if (!t.is_object() || (t.contains("map") && Field(t, "map") != map)) continue;
        const std::string id = Field(t, "id"), on = Field(t, "on");
        if (id.empty()) continue;
        const auto x = Number(Field(t, "x")), y = Number(Field(t, "y")), npc = Number(Field(t, "npc"));
        if (on == "ZoneEntered") waited.zones[Field(t, "zone")].push_back(id);
        // Without a "map" it waits at that cell of every map: one of them is enough, so it isn't judged here.
        if (on == "PropExamined" && t.contains("map") && x && y) waited.cells[{*y, *x}].push_back(id);
        if ((on == "NpcTalkedTo" || on == "DialogueEnded") && npc) waited.people[*npc].push_back(id);
    }
    return waited;
}

// "; the trigger "a" waits for it"; "" if none does.
std::string WaitForIt(const std::vector<std::string>& triggers) {
    if (triggers.empty()) return "";
    std::string names;
    for (size_t i = 0; i < triggers.size(); ++i)
        names += (i == 0 ? "\"" : i + 1 < triggers.size() ? ", \"" : " and \"") + triggers[i] + "\"";
    return triggers.size() == 1 ? "; the trigger " + names + " waits for it" : "; the triggers " + names + " wait for it";
}

// At the zone's line of zones.json.
Diagnostic AtZone(const Zone& zone, const std::string& text, const MapSet& maps) {
    Diagnostic d{maps.Catalog().root + "/data/zones.json", 1, 1, true, text};
    std::ifstream in(fs::u8path(d.file), std::ios::binary);
    int line = 1;
    for (std::string read; std::getline(in, read); ++line)
        if (const size_t at = read.find("\"" + zone.id + "\""); at != std::string::npos) {
            d.line = line;
            d.col = static_cast<int>(at) + 1;
            break;
        }
    return d;
}

// A trigger that waits at a cell its map doesn't have, at its line of triggers.json.
Diagnostic WaitsOutside(const std::string& trigger, const std::string& why, const MapSet& maps) {
    Diagnostic d{maps.Catalog().root + "/data/triggers.json", 1, 1, true, "trigger \"" + trigger + "\": " + why};
    std::ifstream in(fs::u8path(d.file), std::ios::binary);
    const std::string text(std::istreambuf_iterator<char>(in), {});
    if (const auto at = JsonEdit::Locate(text, "triggers", trigger)) {
        d.line = at->line;
        d.col = at->col;
    }
    return d;
}

// Whether the player can get to this person or item at one of its places, on whatever map.
bool ReachedSomewhere(int id, const std::vector<Warp>& warps, MapSet& maps) {
    return std::any_of(maps.Names().begin(), maps.Names().end(), [&](const std::string& map) {
        return maps.Get(map).sound && maps.WalkOf(map, warps).Meets(id);
    });
}

// "3", or "3-4" for two cells.
std::string Range(int from, int count) {
    return std::to_string(from) + (count > 1 ? "-" + std::to_string(from + count - 1) : "");
}

}  // namespace

std::vector<Diagnostic> Unreached(const std::string& map, const std::vector<Warp>& warps, MapSet& maps) {
    std::vector<Diagnostic> found;
    if (!maps.Exists(map) || IsGenerated(map)) return found;
    const MapPreview::MapLayers& layers = maps.Get(map);
    if (!layers.sound) return found;   // its own errors come first
    FindClosedWarps(map, warps, maps, found);
    WaitedFor waited = WhatTriggersWaitFor(map, maps);
    for (auto it = waited.cells.begin(); it != waited.cells.end();) {
        const std::string why = WhyNowhere(map, it->first.second, it->first.first, maps);
        if (!why.empty())
            for (const auto& trigger : it->second) found.push_back(WaitsOutside(trigger, why, maps));
        it = why.empty() ? std::next(it) : waited.cells.erase(it);
    }
    const Walk& walk = maps.WalkOf(map, warps);
    if (!walk.Entered()) return found;
    const std::string away = ": the player can't get to it from where they enter";
    auto atCell = [&](int x, int y, bool error, const std::vector<std::string>& triggers) {
        const CatalogEntry* e = maps.Catalog().Find(PropAt(layers, x, y), false);
        const std::string text = (e ? Name(*e) : "the cell") + " at " + MapPreview::Where(map, x, y) + away + WaitForIt(triggers);
        found.push_back(MapPreview::CellDiagnostic(layers.props, x, y, error, text));
    };
    for (int y = 0; y < static_cast<int>(layers.props.cells.size()); ++y)
        for (int x = 0; x < static_cast<int>(layers.props.cells[y].size()); ++x) {
            const CatalogEntry* e = maps.Catalog().Find(PropAt(layers, x, y), false);
            if (e && e->kind == EntryKind::ITEM && !walk.ReachesBeside(x, y))
                atCell(x, y, !ReachedSomewhere(e->id, warps, maps), {});
            // A person who walks about or up to the player needn't be reached, nor one who has nothing to say.
            if (!e || e->kind != EntryKind::NPC || e->moves || e->sightRange > 0 || walk.ReachesToTalk(x, y)) continue;
            const auto& triggers = waited.people[e->id];
            const bool needed = e->acts || !triggers.empty();
            if (!needed && !e->talks) continue;
            // Talking to them at another place does the same.
            const bool error = needed && !ReachedSomewhere(e->id, warps, maps);
            atCell(x, y, error, error ? triggers : std::vector<std::string>());
        }
    for (const auto& [cell, triggers] : waited.cells)
        if (!walk.ReachesBeside(cell.second, cell.first)) atCell(cell.second, cell.first, true, triggers);
    for (const Zone& zone : maps.AllZones()) {
        const auto& triggers = waited.zones[zone.id];
        if (zone.map != map || triggers.empty()) continue;
        bool free = false, reached = false;   // without a free cell it has an error of its own (ZoneErrors)
        for (int y = zone.y; y < std::min(zone.y + zone.h, static_cast<int>(layers.props.cells.size())); ++y)
            for (int x = zone.x; x < std::min(zone.x + zone.w, static_cast<int>(layers.props.cells[y].size())); ++x) {
                free = free || CanBeFree(layers, x, y, maps.Catalog());
                reached = reached || walk.Reaches(x, y);
            }
        if (!free || reached) continue;
        found.push_back(AtZone(zone, "zone \"" + zone.id + "\" at " + map + " (x " + Range(zone.x, zone.w) + ", y " +
                                         Range(zone.y, zone.h) + ")" + away + WaitForIt(triggers), maps));
        found.back().x = zone.x;
        found.back().y = zone.y;
    }
    return found;
}

std::vector<Diagnostic> ReachErrors(MapSet& maps) {
    std::vector<Diagnostic> errors;
    const auto warps = ContentTools::ReadWarps(maps.Catalog().root, nullptr);   // CheckWarps reports its problems
    for (const auto& map : maps.Names())
        for (auto& d : Unreached(map, warps, maps))
            if (d.error) errors.push_back(std::move(d));
    return errors;
}

std::vector<Diagnostic> StartErrors(MapSet& maps) {
    const StartPosition& start = maps.Start();
    if (start.map.empty() || IsGenerated(start.map)) return {};   // none given: game.json's own errors say so
    std::string why = WhyNowhere(start.map, start.x, start.y, maps);
    if (why.empty() && maps.Get(start.map).sound) {
        const auto& layers = maps.Get(start.map);
        if (!CanBeFree(layers, start.x, start.y, maps.Catalog()))
            why = "nobody can stand at " + MapPreview::Where(start.map, start.x, start.y) + " (" +
                  WhySolid(layers, start.x, start.y, maps.Catalog()) + ")";
    }
    if (why.empty()) return {};
    Diagnostic d{maps.Catalog().root + "/data/game.json", 1, 1, true, "a new game can't start: " + why};
    std::ifstream in(fs::u8path(d.file), std::ios::binary);
    const std::string text(std::istreambuf_iterator<char>(in), {});
    if (const auto at = JsonEdit::LocatePointer(text, "/start")) {
        d.line = at->line;
        d.col = at->col;
    }
    return {d};
}

// ---- Warnings ----

namespace {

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
    std::vector<std::string> errors;   // the content checks report them
    if (!m_ReadMusic) m_Music = ReadMusic(Data("bgm_mapping.json"), errors);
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

std::map<std::string, std::string> ReadMusic(const json& file, std::vector<std::string>& errors) {
    std::map<std::string, std::string> music;
    if (!file.is_object()) {
        errors.push_back("bgm_mapping.json: expected an object: a map's name -> its music file");
        return music;
    }
    const Fields maps(file, "bgm_mapping.json", errors);
    for (const auto& [map, to] : file.items())
        if (to.is_string()) music[map] = to.get<std::string>();
        else maps.Error(map, "must be text");
    return music;
}

std::vector<Diagnostic> ZoneErrors(MapSet& maps) {
    std::vector<Diagnostic> found;
    for (const auto& zone : maps.AllZones()) {
        std::string problem;
        if (IsGenerated(zone.map)) continue;
        if (!maps.Exists(zone.map)) {
            const std::string closest = ContentTools::ClosestName(zone.map, maps.Names());
            problem = "there is no map \"" + zone.map + "\"" + (closest.empty() ? "" : "; did you mean \"" + closest + "\"?");
        } else {
            const MapLayer& ground = maps.Get(zone.map).ground.cells;
            if (!maps.Get(zone.map).sound) continue;   // that map's own errors come first
            const int w = static_cast<int>(ground[0].size()), h = static_cast<int>(ground.size());
            bool walkable = false;
            for (int y = zone.y; y < std::min(h, zone.y + zone.h); ++y)
                for (int x = zone.x; x < std::min(w, zone.x + zone.w); ++x)
                    walkable |= CanBeFree(maps.Get(zone.map), x, y, maps.Catalog());
            if (zone.x + zone.w > w || zone.y + zone.h > h)
                problem = "reaches outside " + zone.map + " (" + std::to_string(w) + "x" + std::to_string(h) + ")";
            else if (!walkable) problem = "the player can't walk on any of it";
        }
        if (!problem.empty()) found.push_back(AtZone(zone, "zone \"" + zone.id + "\": " + problem, maps));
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
    if (maps.Start().map == map && GameFile::Exists(maps.Catalog().root)) names.push_back("the start of a new game in game.json");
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

std::vector<Sight::Cell> SightOf(const MapPreview::MapLayers& map, int x, int y, const CatalogEntry& npc, const MapCatalog& catalog) {
    return Sight::Cells(x, y, npc.sightDirection, npc.sightRange,
                        [&](int cx, int cy) { return CanBeFree(map, cx, cy, catalog); });
}

namespace {

// Whether somebody with "sightRange" standing at x,y could ever see the player. Those who walk about
// look elsewhere later; and the game sees a player who arrives on the cell in front of them, such as a door.
bool CouldSee(const CatalogEntry& e, int x, int y, const std::string& map, const std::vector<Warp>& warps, MapSet& maps) {
    if (e.moves || !SightOf(maps.Get(map), x, y, e, maps.Catalog()).empty()) return true;
    const Sight::Cell front = Sight::Cells(x, y, e.sightDirection, 1, [](int, int) { return true; }).front();
    const auto& ways = maps.WalkOf(map, warps).From();
    return std::any_of(ways.begin(), ways.end(), [&](const auto& c) { return c.x == front.x && c.y == front.y; });
}

// People with "sightRange" who can't.
void AddBlindWatchers(std::vector<Diagnostic>& found, const std::string& map, const std::vector<Warp>& warps, MapSet& maps) {
    const MapPreview::MapLayers& layers = maps.Get(map);
    if (!layers.sound) return;   // its own errors come first
    for (int y = 0; y < static_cast<int>(layers.props.cells.size()); ++y)
        for (int x = 0; x < static_cast<int>(layers.props.cells[y].size()); ++x) {
            const CatalogEntry* e = maps.Catalog().Find(PropAt(layers, x, y), false);
            if (!e || e->kind != EntryKind::NPC || e->sightRange <= 0 || CouldSee(*e, x, y, map, warps, maps)) continue;
            const Sight::Cell front = Sight::Cells(x, y, e->sightDirection, 1, [](int, int) { return true; }).front();
            std::string what = "at a wall";
            const CatalogEntry* other = maps.Catalog().Find(PropAt(layers, front.x, front.y), false);
            if (front.x < 0 || front.y < 0 || front.y >= static_cast<int>(layers.ground.cells.size()) ||
                front.x >= static_cast<int>(layers.ground.cells[0].size()))
                what = "off the map";
            else if (other && MapCatalog::AlwaysBlocks(*other))
                what = "at " + Name(*other);
            found.push_back(MapPreview::CellDiagnostic(
                layers.props, x, y, false,
                Name(*e) + ": looks " + e->sightDirection + " " + what + ", so they never see the player"));
        }
}

}  // namespace

bool Watchers::See(int id, const std::string& map) {
    if (!m_Maps) {
        std::vector<std::string> errors;   // the other checks report them
        m_Catalog = std::make_unique<MapCatalog>(MapCatalog::Load(m_Root, errors));
        m_Warps = ContentTools::ReadWarps(m_Root, nullptr);
        m_Maps = std::make_unique<MapSet>(*m_Catalog);
    }
    const CatalogEntry* e = m_Catalog->Find(id, false);
    if (!e || e->kind != EntryKind::NPC) return true;
    if (e->sightRange <= 0) return false;
    if (IsGenerated(map) || !m_Maps->Exists(map)) return true;
    const MapPreview::MapLayers& layers = m_Maps->Get(map);
    if (!layers.sound) return true;
    for (int y = 0; y < static_cast<int>(layers.props.cells.size()); ++y)
        for (int x = 0; x < static_cast<int>(layers.props.cells[y].size()); ++x)
            if (PropAt(layers, x, y) == id && CouldSee(*e, x, y, map, m_Warps, *m_Maps)) return true;
    return false;
}

std::vector<Diagnostic> Warnings(const std::string& map, const std::vector<Warp>& warps, MapSet& maps) {
    if (!maps.Exists(map) || IsGenerated(map)) return {};
    std::vector<Diagnostic> found = MapWarnings(map, warps, maps).Run();
    AddBlindWatchers(found, map, warps, maps);
    return found;
}

}  // namespace MapChecks
