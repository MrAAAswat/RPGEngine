#include "MapCatalog.hpp"

#include "Fields.hpp"
#include "GameConfig.hpp"
#include "MapLayout.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

struct Location {
    int line = 1, col = 1;
};

// Where each id is written: the first `"id": N` for every N, found by scanning
// the text (a whole number only, so 56 is never found inside 562).
std::map<int, Location> IdLocations(const std::string& text) {
    std::map<int, Location> out;
    int line = 1;
    size_t lineStart = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            ++line;
            lineStart = i + 1;
            continue;
        }
        if (text.compare(i, 4, "\"id\"") != 0) continue;
        size_t j = i + 4;
        while (j < text.size() && std::isspace(static_cast<unsigned char>(text[j]))) ++j;
        if (j >= text.size() || text[j] != ':') continue;
        ++j;
        while (j < text.size() && std::isspace(static_cast<unsigned char>(text[j]))) ++j;
        size_t k = j;
        if (k < text.size() && text[k] == '-') ++k;
        while (k < text.size() && std::isdigit(static_cast<unsigned char>(text[k]))) ++k;
        if (k == j || (k < text.size() && text[k] == '.')) continue;
        int id = 0;
        if (std::from_chars(text.data() + j, text.data() + k, id).ec != std::errc()) continue;   // too big for an id
        out.emplace(id, Location{line, static_cast<int>(i - lineStart) + 1});
    }
    return out;
}

// Reads one data file; problems name the file.
bool ReadFile(const std::string& path, const std::string& name, const char* key, json& list, std::string& text,
              std::vector<std::string>& errors) {
    std::ifstream in(fs::u8path(path), std::ios::binary);
    if (!in) {
        errors.push_back(name + ": can't open " + path);
        return false;
    }
    std::stringstream buffer;
    buffer << in.rdbuf();
    text = buffer.str();
    json root;
    try {
        root = json::parse(text);
    } catch (const json::exception& e) {   // also numbers too big to read
        errors.push_back(name + ": not valid JSON: " + e.what());
        return false;
    }
    if (!root.is_object() || !root.contains(key) || !root[key].is_array()) {
        errors.push_back(name + ": missing the top-level \"" + key + "\" array");
        return false;
    }
    list = root[key];
    return true;
}

// The values only the game reads of an entry (Map.cpp, ItemDatabase.cpp). A wrong one is named here,
// with the rest of its entry: the checks, the studio and the game's log all show what the catalog
// finds. The game then reads it with its default and says nothing.
void CheckGameValues(const std::string& key, const json& entry, const Fields<json>& f) {
    if (key == "props") {
        f.Text("animMode", "");
        f.Whole("frameDelay");
        f.Text("interaction", "");
    } else if (key == "npcs") {
        f.Text("flagOnInteract", "");
        const Fields<json> movement = f.Object("movement");
        for (const char* text : {"type", "facing"}) movement.Text(text, "");
        movement.Number("moveInterval", 0);
        movement.Whole("wanderRadius");
        for (const Fields<json>& point : movement.Objects("patrolPoints"))
            for (const char* cell : {"x", "y"}) {
                if (point.Has(cell)) point.Whole(cell);
                else point.Error(cell, "missing");
            }
    } else if (key == "items") {
        if (!entry.contains("name") || entry["name"] == "") f.Error("name", "missing");   // the game leaves it out
        for (const char* text : {"shopTexture", "category"}) f.Text(text, "");
        for (const char* price : {"buyPrice", "sellPrice"}) f.Whole(price);
        if (!entry.contains("found")) return;
        const json& found = entry["found"];
        if (!found.is_array()) f.Error("found", "must be a list of lines");
        else if (!std::all_of(found.begin(), found.end(), [](const json& line) { return line.is_string(); }))
            f.Error("found", "every line must be text");
    }
}

// props.json "textures": a name, a list of names or {"type": "sequence", "prefix", "count"} (as Map.cpp).
std::vector<std::string> TextureList(const json& entry, const std::string& dir, const Fields<json>& fields) {
    std::vector<std::string> paths;
    if (!entry.contains("textures")) return paths;
    const json& tex = entry["textures"];
    if (tex.is_string()) {
        paths.push_back(dir + tex.get<std::string>());
    } else if (tex.is_array()) {
        for (const auto& t : tex) {
            if (t.is_string()) paths.push_back(dir + t.get<std::string>());
            else fields.Error("textures", "every entry must be text");
        }
    } else if (tex.is_object() && tex.contains("type") && tex["type"] == "sequence" && tex.contains("prefix") &&
               tex["prefix"].is_string() && tex.contains("count") && tex["count"].is_number_integer()) {
        const std::string prefix = tex["prefix"];
        const double count = tex["count"].get<double>();
        if (count < 1 || count > 1000) fields.Error("textures", "count must be from 1 to 1000");
        else for (int i = 1; i <= static_cast<int>(count); ++i) paths.push_back(dir + prefix + std::to_string(i) + ".png");
    } else {
        fields.Error("textures", "must be a name, a list of names or {\"type\": \"sequence\", \"prefix\", \"count\"}");
    }
    return paths;
}

}  // namespace

std::string NpcOpeningLine(const json& npc) {
    if (npc.is_object() && npc.contains("dialogue") && npc["dialogue"].is_string())
        return "(dialogue " + npc["dialogue"].get<std::string>() + ")";
    if (!npc.is_object() || !npc.contains("dialogue") || !npc["dialogue"].is_array() || npc["dialogue"].empty()) return "";
    const json& last = npc["dialogue"].back();
    if (!last.is_object() || !last.contains("lines") || !last["lines"].is_array() || last["lines"].empty()) return "";
    const json& line = last["lines"][0];
    return line.is_string() ? line.get<std::string>() : "";
}

MapCatalog MapCatalog::Load(const std::string& resourceRoot, std::vector<std::string>& errors) {
    MapCatalog catalog;
    catalog.root = fs::u8path(resourceRoot).generic_u8string();
    while (catalog.root.size() > 1 && catalog.root.back() == '/') catalog.root.pop_back();
    const std::string& root = catalog.root;
    const float toWorld = GameConfig::SCALE / 3.0f;   // offsets are written in thirds of a source pixel

    auto add = [&](CatalogEntry e, std::map<int, size_t>& index) {
        index[e.id] = catalog.m_Entries.size();
        catalog.m_Entries.push_back(std::move(e));
    };

    struct Source {
        const char* file;
        const char* key;
        const char* noun;
    };
    for (const Source src : {Source{"tiles.json", "tiles", "tile"}, Source{"props.json", "props", "prop"},
                             Source{"npcs.json", "npcs", "NPC"}, Source{"items.json", "items", "item"}}) {
        const std::string path = root + "/data/" + src.file;
        json list;
        std::string text;
        if (!ReadFile(path, src.file, src.key, list, text, errors)) continue;
        const auto where = IdLocations(text);

        for (size_t i = 0; i < list.size(); ++i) {
            const json& entry = list[i];
            const std::string nth = std::string(src.file) + ": entry " + std::to_string(i);
            if (!entry.is_object()) {
                errors.push_back(nth + ": must be an object");
                continue;
            }
            const auto id = Fields(entry, nth, errors).Id();
            if (!id) continue;
            CatalogEntry e;
            e.id = *id;
            e.file = path;
            if (auto it = where.find(e.id); it != where.end()) {
                e.line = it->second.line;
                e.col = it->second.col;
            }
            const Fields f(entry, std::string(src.file) + ": " + src.noun + " " + std::to_string(e.id), errors);
            const std::string key = src.key;
            CheckGameValues(key, entry, f);

            if (key == "tiles") {
                e.kind = EntryKind::TILE;
                const std::string tex = f.Text("texture", "");
                if (e.id == GameConfig::TILE_WATER_SOLID) e.images = {root + "/tiles/Water1.png"};   // animated in Map.cpp
                else if (!tex.empty() && tex != "null") e.images = {root + "/tiles/" + tex};
                e.label = e.images.empty() ? tex : fs::u8path(e.images[0]).filename().u8string();
                e.drawScale = GameConfig::SCALE;
                e.offsetY = f.Number("yOffset", 0.0f);
                e.baseZ = f.Number("zIndex", 0.0f);
                e.walkable = f.Bool("walkable", true);
                add(std::move(e), catalog.m_Tiles);
            } else if (key == "props") {
                e.kind = EntryKind::PROP;
                e.images = TextureList(entry, root + "/props/", f);
                e.label = f.Text("comment", "");
                if (e.label.empty() && !e.images.empty()) e.label = fs::u8path(e.images[0]).filename().u8string();
                e.drawScale = GameConfig::SCALE;
                e.offsetX = f.Number("offsetX", 0.0f) * toWorld;
                e.offsetY = f.Number("offsetY", 0.0f) * toWorld;
                e.baseZ = f.Number("zIndex", 0.0f);
                e.dynamicZ = f.Bool("dynamicZ", true);   // Map.cpp:148
                e.walkable = f.Bool("walkable", true);
                const std::string at = std::string(src.file) + ": prop " + std::to_string(e.id);
                if (entry.contains("light")) e.light = LightSource::Parse(entry["light"], at + ": light", errors);
                if (entry.contains("particles"))
                    e.particles = ParticleSettings::Parse(entry["particles"], at + ": particles", errors);
                if (e.id == GameConfig::PROP_CAR_MOVE) {   // spawned as a Vehicle, which is a Character (Map.cpp:422)
                    e.offsetY += MapLayout::CHARACTER_LIFT;
                    e.dynamicZ = false;   // Vehicle.cpp:14
                }
                add(std::move(e), catalog.m_PropsLayer);
            } else if (key == "npcs") {
                e.kind = EntryKind::NPC;
                const std::string tex = f.Text("texture", "");
                e.images = {root + "/npcs/" + tex};
                if (entry.contains("looks") && entry["looks"].is_array())
                    for (const auto& look : entry["looks"])
                        if (look.is_object() && look.contains("texture") && look["texture"].is_string()) {
                            e.images.push_back(root + "/npcs/" + look["texture"].get<std::string>());
                            e.lookIf.push_back(look.value("if", json()));
                        }
                e.opening = NpcOpeningLine(entry);
                e.label = e.opening;
                e.talks = !e.label.empty();
                if (!e.talks) e.label = tex;
                e.acts = !entry.value("then", json()).empty() || entry.value("dialogue", json()).is_string();
                e.name = f.Text("name", "");
                if (!e.name.empty()) e.label = e.name;   // a person's name, if they have one
                if (entry.contains("movement") && entry["movement"].is_object()) {
                    const json type = entry["movement"].value("type", json());
                    e.moves = type == "WANDER" || type == "PATROL";   // Map::StringToMovement
                    e.patrols = type == "PATROL";
                }
                e.drawScale = GameConfig::SCALE;
                e.offsetY = f.Number("visualOffsetY", 0.0f) * toWorld + MapLayout::CHARACTER_LIFT;
                e.baseZ = f.Number("zIndex", 0.5f);       // Map.cpp:264-265
                e.dynamicZ = f.Bool("dynamicZ", true);
                e.walkable = false;
                e.npcVisible = f.Bool("visible", true);
                if (entry.contains("visibleIf")) e.visibleIf = entry["visibleIf"];
                e.facing = f.Text("facing", "Down");
                e.sightDirection = f.Text("sightDirection", "Down");
                if (e.sightDirection.empty()) e.sightDirection = "Down";   // as the game takes it
                e.sightRange = f.Whole("sightRange", 0);
                add(std::move(e), catalog.m_PropsLayer);
            } else {
                e.kind = EntryKind::ITEM;
                const std::string tex = f.Text("texture", "");
                if (!tex.empty()) e.images = {root + "/props/" + tex};   // Map.cpp:186: items on a map come from props/
                e.label = f.Text("name", tex);
                e.drawScale = 3.0f;                                        // Item.cpp:12-16
                e.baseZ = f.Number("zIndex", 0.1f);                        // Item's z (phase 36)
                e.walkable = false;                                        // Map::IsWalkable step 3
                add(std::move(e), catalog.m_PropsLayer);
            }
        }
    }
    return catalog;
}

const CatalogEntry* MapCatalog::Find(int id, bool groundLayer) const {
    const auto& index = groundLayer ? m_Tiles : m_PropsLayer;
    const auto it = index.find(id);
    return it == index.end() ? nullptr : &m_Entries[it->second];
}

std::string MapCatalog::NpcSprite(const std::string& base, const std::string& facing,
                                  const std::function<bool(const std::string&)>& exists) {
    auto has = [&](const std::string& b, const char* dir) { return exists(b + "_" + dir + ".png"); };
    auto pick = [&](const std::string& b) -> std::string {
        const bool down = has(b, "Down"), up = has(b, "Up"), left = has(b, "Left"), right = has(b, "Right");
        // The animation each direction ends up with (NPC.cpp's cascade).
        std::string d = down ? "Down" : up ? "Up" : left ? "Left" : right ? "Right" : "";
        if (d.empty()) return "";
        std::string u = up ? "Up" : d;
        std::string l = left ? "Left" : right ? "Right" : d;
        std::string r = right ? "Right" : left ? "Left" : d;
        const std::string& chosen = facing == "Up" ? u : facing == "Left" ? l : facing == "Right" ? r : d;
        return b + "_" + chosen + ".png";
    };
    if (std::string sprite = pick(base); !sprite.empty()) return sprite;
    const size_t slash = base.find_last_of("/\\");
    const std::string grant = (slash == std::string::npos ? "" : base.substr(0, slash + 1)) + "Grant";
    return has(grant, "Down") ? grant + "_Down.png" : "";
}

bool MapCatalog::AlwaysBlocks(const CatalogEntry& e) {
    // One with line of sight leaves its cell to walk up to the player.
    return e.kind == EntryKind::NPC && e.visibleIf.is_null() && !e.moves && e.sightRange <= 0;
}

bool MapCatalog::StaticSolid(int groundId, int propId) const {
    const CatalogEntry* tile = Find(groundId, true);
    if (!tile || !tile->walkable) return true;
    const CatalogEntry* prop = Find(propId, false);
    if (!prop) return false;
    if (prop->kind == EntryKind::ITEM) return true;
    return prop->kind == EntryKind::PROP && !prop->walkable;
}
