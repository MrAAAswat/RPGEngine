#include "StoryScript.hpp"

#include "CommandLine.hpp"
#include "ContentTools.hpp"
#include "ItemDatabase.hpp"
#include "MapCatalog.hpp"
#include "MapPreview.hpp"
#include "PngIO.hpp"
#include "ResourcePaths.hpp"
#include "Story.hpp"

#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <ostream>
#include <sstream>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace StoryScript {

namespace {

using Action = StorySearch::Action;

struct CellAt {
    int x = 0, y = 0;
};

// Where on a map the script can put the player.
class Places {
public:
    explicit Places(const std::string& root) : m_Catalog(Load(root)), m_Warps(ContentTools::ReadWarps(root, nullptr)) {}

    // A cell to stand on: the free one nearest where a door lands (the landing
    // itself can be solid: the player steps off it), else the first free one.
    std::optional<CellAt> Stand(const std::string& map) {
        const Scene& s = Of(map);
        std::vector<int> distance(static_cast<size_t>(s.w) * s.h, -1);
        std::vector<CellAt> queue;
        for (const auto& w : m_Warps)
            if (w.to == map && w.tx >= 0 && w.ty >= 0 && w.tx < s.w && w.ty < s.h && distance[Index(s, w.tx, w.ty)] < 0) {
                distance[Index(s, w.tx, w.ty)] = 0;
                queue.push_back({w.tx, w.ty});
            }
        for (size_t i = 0; i < queue.size(); ++i) {   // nearest first, through any cell
            const CellAt c = queue[i];
            if (Free(s, c.x, c.y)) return c;
            for (const CellAt& d : {CellAt{0, -1}, CellAt{-1, 0}, CellAt{1, 0}, CellAt{0, 1}}) {
                const int x = c.x + d.x, y = c.y + d.y;
                if (x < 0 || y < 0 || x >= s.w || y >= s.h || distance[Index(s, x, y)] >= 0) continue;
                distance[Index(s, x, y)] = distance[Index(s, c.x, c.y)] + 1;
                queue.push_back({x, y});
            }
        }
        for (int y = 0; y < s.h; ++y)
            for (int x = 0; x < s.w; ++x)
                if (Free(s, x, y)) return CellAt{x, y};
        return std::nullopt;
    }

    // A free cell the NPC with this id sees, nearest them first. An item or a person
    // on the way is in the way while it is there, so no cell behind one.
    std::optional<CellAt> SeenBy(int npc, const std::string& map) {
        const Scene& s = Of(map);
        for (const auto& m : s.markers) {
            if (m.kind != Marker::SIGHT || Id(s, m.x, m.y) != npc) continue;
            for (const Sight::Cell& c : MapPreview::SightCells(m)) {
                const CatalogEntry* there = m_Catalog.Find(Id(s, c.x, c.y), false);
                if (there && (there->kind == EntryKind::ITEM || there->kind == EntryKind::NPC)) break;
                if (Free(s, c.x, c.y, m.x, m.y)) return CellAt{c.x, c.y};
            }
        }
        return std::nullopt;
    }

    std::optional<CellAt> InZone(const std::string& zone, const std::string& map) {
        const Scene& s = Of(map);
        for (const auto& z : s.zones) {
            if (z.id != zone) continue;
            for (int y = z.y; y < z.y + z.h; ++y)
                for (int x = z.x; x < z.x + z.w; ++x)
                    if (Free(s, x, y, -1, -1, &z)) return CellAt{x, y};
        }
        return std::nullopt;
    }

private:
    static MapCatalog Load(const std::string& root) {
        std::vector<std::string> errors;   // --check reports them
        return MapCatalog::Load(root, errors);
    }

    const Scene& Of(const std::string& map) {
        auto it = m_Scenes.find(map);
        if (it == m_Scenes.end()) it = m_Scenes.emplace(map, MapPreview::Build(map, m_Catalog, m_Images, m_Warps)).first;
        return it->second;
    }

    static size_t Index(const Scene& s, int x, int y) { return static_cast<size_t>(y) * s.w + x; }

    static int Id(const Scene& s, int x, int y) {
        if (y < 0 || x < 0 || y >= static_cast<int>(s.props.size()) || x >= static_cast<int>(s.props[y].size())) return -1;
        return s.props[y][x];
    }

    // Ground under it, nothing on it, no door, nobody who sees watching it (but
    // the one at seerX, seerY), and in no zone (but `zone`).
    static bool Free(const Scene& s, int x, int y, int seerX = -1, int seerY = -1, const Zone* zone = nullptr) {
        if (x < 0 || y < 0 || x >= s.w || y >= s.h) return false;
        if (s.blocked[static_cast<size_t>(y) * s.w + x]) return false;
        if (y >= static_cast<int>(s.ground.size()) || x >= static_cast<int>(s.ground[y].size()) || s.ground[y][x] < 0) return false;
        if (Id(s, x, y) > 0) return false;
        for (const auto& m : s.markers) {
            if (m.kind == Marker::WARP_FROM && m.x == x && m.y == y) return false;
            if (m.kind != Marker::SIGHT || (m.x == seerX && m.y == seerY)) continue;
            for (const Sight::Cell& c : MapPreview::SightCells(m))
                if (c.x == x && c.y == y) return false;
        }
        for (const auto& z : s.zones)
            if (&z != zone && z.Contains(x, y)) return false;
        return true;
    }

    MapCatalog m_Catalog;
    std::vector<ContentTools::Warp> m_Warps;
    PngIO m_Images;
    std::map<std::string, Scene> m_Scenes;
};

// A choice as `answer` reads it: a JSON string, without '#' (a comment).
std::string Quoted(const std::string& text) {
    std::string q = json(text).dump();
    for (size_t at = q.find('#'); at != std::string::npos; at = q.find('#', at)) q.replace(at, 1, "\\u0023");
    return q;
}

std::string Cell(const CellAt& c) { return std::to_string(c.x) + " " + std::to_string(c.y); }

}  // namespace

std::string FileName(const std::string& situation) { return situation + ".play"; }

std::string Write(const std::string& root, const std::string& game, const std::string& situation, const std::string& title,
                  const StorySearch::Way& way, Ending ending, std::string& error) {
    using K = Action::Kind;
    Places places(root);
    std::ostringstream s;
    s << "# " << game << ": from a new game until the story reaches \"" << situation << "\"";
    if (!title.empty() && title != situation) s << " (" << title << ")";
    s << ",\n# the shortest way the story search found (" << way.actions.size() << " things to do, of " << way.steps
      << " steps it took).\n# Written by StoryScript (RPGEngine --story-script " << situation
      << "); a new game, so no save is touched.\n"
      << "# It warps and never walks, so it doesn't prove that a place can be reached on foot.\n";
    s << "wait_until state TITLE max 600\n";
    s << "press Z                     # New game (the run's user folder has no saves)\n";
    s << "settle                      # what the game says as it starts; done too if it is over at once\n";
    int n = 0;
    for (const Action& a : way.actions) {
        s << "# " << ++n << ". " << a.text << "\n";
        const auto place = [&](const std::optional<CellAt>& c, const std::string& what) {
            if (!c) error = "no cell on " + a.map + " " + what;
            return c ? "warp " + a.map + " " + Cell(*c) + "\n" : std::string();
        };
        switch (a.kind) {
        case K::WARP: s << place(places.Stand(a.map), "to stand on, out of every NPC's sight"); break;
        case K::TALK: s << "talk " << a.npc << "\n"; break;
        case K::SEEN: s << place(places.SeenBy(a.npc, a.map), "that NPC " + std::to_string(a.npc) + " sees"); break;
        case K::PICK:
        case K::EXAMINE: s << "interact " << a.x << " " << a.y << "\n"; break;
        case K::ZONE: s << place(places.InZone(a.zone, a.map), "in the zone " + a.zone); break;
        }
        if (!error.empty()) return "";
        for (const auto& option : a.said) s << "answer " << Quoted(option) << "\n";
        if (a.kind == K::SEEN && !a.flag.empty()) s << "wait_until flags." << a.flag << " true max 600   # they walked up\n";
        s << "settle\n";
    }
    if (ending == Ending::PLAY) {
        s << "play\n";
        return s.str();
    }
    s << "# What the story search says the game holds now\n";
    for (const auto& [key, value] : way.modules) {
        if (key == Story().SaveKey() && value.contains("reached"))   // the search doesn't know which endings were shown
            s << "expect modules." << key << ".reached " << value["reached"].dump() << "\n";
        else s << "expect modules." << key << " " << value.dump() << "\n";
    }
    for (const auto& [flag, on] : way.flags)
        if (on) s << "expect flags." << flag << " true\n";
    s << "expect items " << json(way.items).dump() << "\n";
    s << "expect money " << way.money << "\n";
    s << "dump reached\n";
    return s.str();
}

Written ForGame(Ending ending) {
    SearchScreen screen;
    ContentTools::GameRuleSet rules(&screen);
    const StoryIndex index = rules.Story();
    StorySearch::Setup setup = ContentTools::SearchSetup(rules, screen, index);
    setup.ways = true;
    const StorySearch::Result result = StorySearch::Run(setup);
    Written w;
    w.missing = result.noWay;
    w.states = result.states;
    w.seconds = result.seconds;
    const Story* story = rules.Context().GetModule<Story>();
    for (const auto& [id, way] : result.ways) {
        const StorySituation* s = story ? story->Find(id) : nullptr;
        std::string error;
        std::string script = Write(ResourcePaths::Root(), rules.Definition().Title(), id, s ? s->title : "", way, ending, error);
        if (error.empty()) w.scripts[id] = std::move(script);
        else w.missing[id] = error;
    }
    return w;
}

int Command(const ParsedArgs& args, std::ostream& out) {
    ItemDatabase::Load(ResourcePath("/data/items.json"));   // GameRuleSet checks item names
    const Ending ending = args.flags.count("--play") ? Ending::PLAY : Ending::CHECK;
    const Written w = ForGame(ending);
    const auto write = [&](const fs::path& file, const std::string& text) {
        std::error_code ec;
        if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);
        std::ofstream f(file, std::ios::binary);
        f << text;
        return static_cast<bool>(f);
    };
    if (args.tool == "--story-script") {
        const std::string& id = args.positional[0];
        const auto it = w.scripts.find(id);
        if (it == w.scripts.end()) {
            const auto why = w.missing.find(id);
            out << "story-script: " << (why != w.missing.end() ? "no script for \"" + id + "\": " + why->second
                                                               : "there is no situation \"" + id + "\" in story.json")
                << std::endl;
            return 1;
        }
        const auto file = args.flags.find("--out");
        if (file == args.flags.end()) {
            out << it->second;
            return 0;
        }
        if (!write(fs::u8path(file->second), it->second)) {
            out << "story-script: could not write " << file->second << std::endl;
            return 1;
        }
        out << "wrote " << file->second << std::endl;
        return 0;
    }
    // --story-scripts DIR
    const fs::path dir = fs::u8path(args.positional[0]);
    for (const auto& [id, script] : w.scripts)
        if (!write(dir / fs::u8path(FileName(id)), script)) {
            out << "story-scripts: could not write " << (dir / fs::u8path(FileName(id))).u8string() << std::endl;
            return 1;
        }
    out << "wrote " << w.scripts.size() << " script(s) to " << dir.u8string() << " (story search: " << w.states
        << " states, " << w.seconds << " s)" << std::endl;
    for (const auto& [id, why] : w.missing) out << "no script for \"" << id << "\": " << why << std::endl;
    return 0;
}

}  // namespace StoryScript
