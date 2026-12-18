#include "ContentTools.hpp"

#include "ColorGrade.hpp"
#include "ItemDatabase.hpp"
#include "MapCatalog.hpp"
#include "MapGrid.hpp"
#include "MapPreview.hpp"
#include "NpcRules.hpp"
#include "PngIO.hpp"
#include "ResourcePaths.hpp"
#include "Triggers.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace ContentTools {

std::vector<std::string> MapNames(const std::string& root) {
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(root + "/maps"), ec)) {
        const std::string file = entry.path().filename().u8string();
        const std::string suffix = "_ground.csv";
        if (file.size() > suffix.size() && file.compare(file.size() - suffix.size(), suffix.size(), suffix) == 0)
            names.push_back(file.substr(0, file.size() - suffix.size()));
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<std::string> MapNames() { return MapNames(ResourcePaths::Root()); }

std::vector<Warp> ReadWarps(const std::string& root, std::vector<std::string>* errors) {
    std::vector<Warp> warps;
    std::ifstream file(fs::u8path(root + "/maps/connections.txt"));
    std::string line;
    for (int n = 1; std::getline(file, line); ++n) {
        if (const auto c = line.find("//"); c != std::string::npos) line.erase(c);
        std::istringstream in(line);
        Warp w{n, "", 0, 0, "", 0, 0};
        std::string arrow;
        if (!(in >> w.from)) continue;   // blank line
        if (!(in >> w.fx >> w.fy >> arrow >> w.to >> w.tx >> w.ty) || arrow != "->") {
            if (errors) errors->push_back("connections.txt:" + std::to_string(n) + ": expected \"src x y -> dst x y\"");
            continue;
        }
        warps.push_back(w);
    }
    return warps;
}

std::vector<Warp> ReadWarps(std::vector<std::string>* errors) { return ReadWarps(ResourcePaths::Root(), errors); }

namespace {

// A data file as JSON; a problem goes to `errors` and gives null.
json LoadJson(const std::string& relative, std::vector<std::string>* errors) {
    std::ifstream file(fs::u8path(ResourcePath("/" + relative)));
    if (!file.is_open()) {
        if (errors) errors->push_back(relative + ": missing");
        return nullptr;
    }
    try {
        return json::parse(file);
    } catch (const json::exception& e) {
        if (errors) errors->push_back(relative + ": not valid JSON: " + e.what());
        return nullptr;
    }
}

// The array at file[key] (a copy, so it can come from a temporary file).
json List(const json& file, const char* key) {
    return file.is_object() && file.contains(key) && file[key].is_array() ? file[key] : json::array();
}

MapLayer Layer(const std::string& map, const char* which) {
    return MapGrid::LoadCsv(ResourcePath("/maps/" + map + "_" + which + ".csv"));
}

std::string NpcLabel(const json& npc) {
    return "NPC " + std::to_string(npc.value("id", 0)) + " (" + npc.value("texture", "?") + ")";
}

}  // namespace

GameRuleSet::GameRuleSet() {
    RegisterEngineRules(m_Rules, m_Screen);
    RegisterCasebookRules(m_Rules, m_Casebook);
}

// ---- Checks ----

std::vector<std::string> CheckNpcs(const Rules& rules) {
    std::vector<std::string> errors;
    const json npcs = LoadJson("data/npcs.json", &errors);
    if (npcs.is_null()) return errors;
    return ::CheckNpcs(npcs, rules);
}

std::vector<std::string> CheckTriggers(const Rules& rules) {
    std::vector<std::string> errors;
    const json file = LoadJson("data/triggers.json", &errors);
    if (file.is_null()) return errors;
    Triggers triggers;
    triggers.Define(file, rules, errors);
    return errors;
}

std::vector<std::string> CheckItems() {
    std::vector<std::string> errors;
    const json items = LoadJson("data/items.json", &errors);
    for (const auto& item : List(items, "items")) {
        const std::string category = item.value("category", "GENERAL");
        if (category != "GENERAL" && category != "KEY_ITEMS")
            errors.push_back("items.json: item \"" + item.value("name", "?") + "\": category \"" + category +
                             "\" (GENERAL or KEY_ITEMS)");
    }
    return errors;
}

std::vector<std::string> CheckIds() {
    std::vector<std::string> errors;
    std::map<int, std::string> seen;
    const std::pair<const char*, const char*> files[] = {
        {"data/props.json", "props"}, {"data/npcs.json", "npcs"}, {"data/items.json", "items"}};
    for (const auto& [file, key] : files) {
        for (const auto& entry : List(LoadJson(file, &errors), key)) {
            if (!entry.contains("id") || !entry["id"].is_number_integer()) continue;
            const int id = entry["id"].get<int>();
            const auto [it, added] = seen.emplace(id, key);
            if (!added)
                errors.push_back(std::string(file) + ": id " + std::to_string(id) + " is also used in " +
                                 it->second + " (props, NPCs and items share one id space)");
        }
    }
    return errors;
}

std::vector<std::string> CheckMaps() {
    std::vector<std::string> errors;
    std::set<int> known;
    const std::pair<const char*, const char*> files[] = {
        {"data/props.json", "props"}, {"data/npcs.json", "npcs"}, {"data/items.json", "items"}};
    for (const auto& [file, key] : files)
        for (const auto& entry : List(LoadJson(file, nullptr), key))
            if (entry.contains("id") && entry["id"].is_number_integer()) known.insert(entry["id"].get<int>());

    for (const auto& name : MapNames()) {
        const MapLayer ground = Layer(name, "ground"), props = Layer(name, "props");
        if (ground.empty()) errors.push_back(name + "_ground.csv: empty");
        if (const auto e = MapGrid::CheckRectangular(ground); !e.empty()) errors.push_back(name + "_ground.csv: " + e);
        if (const auto e = MapGrid::CheckRectangular(props); !e.empty()) errors.push_back(name + "_props.csv: " + e);
        if (!ground.empty() && !props.empty() &&
            (props.size() != ground.size() || props[0].size() != ground[0].size()))
            errors.push_back(name + ": the layers differ in size (ground " + std::to_string(ground[0].size()) + "x" +
                             std::to_string(ground.size()) + ", props " + std::to_string(props[0].size()) + "x" +
                             std::to_string(props.size()) + "); pad with -1");
        for (size_t y = 0; y < props.size(); ++y)
            for (size_t x = 0; x < props[y].size(); ++x)
                if (props[y][x] > 0 && !known.count(props[y][x]))
                    errors.push_back(name + "_props.csv: (" + std::to_string(x) + ", " + std::to_string(y) +
                                     "): unknown id " + std::to_string(props[y][x]));
    }
    return errors;
}

std::vector<std::string> CheckWarps() {
    std::vector<std::string> errors;
    const auto names = MapNames();
    auto check = [&](const Warp& w, const std::string& map, int x, int y) {
        const std::string where = "connections.txt:" + std::to_string(w.line) + ": ";
        if (map.rfind("GENERATED_", 0) == 0) return;   // made by MapGenerator at runtime
        if (!std::binary_search(names.begin(), names.end(), map)) {
            errors.push_back(where + "no map \"" + map + "\"");
            return;
        }
        // Doorways may be empty (-1) cells, such as the mat row below a room;
        // only a point outside the map's rectangle is wrong.
        constexpr int outside = -1000000;
        if (MapGrid::CellAt(Layer(map, "ground"), x, y, outside) == outside)
            errors.push_back(where + "(" + std::to_string(x) + ", " + std::to_string(y) + ") is outside " + map);
    };
    for (const auto& w : ReadWarps(&errors)) {
        check(w, w.from, w.fx, w.fy);
        check(w, w.to, w.tx, w.ty);
    }
    return errors;
}

std::vector<std::string> CheckDisplay() {
    std::vector<std::string> errors;
    ColorGrade::Load(ResourcePath("/data/display.json"), errors);
    return errors;
}

std::vector<std::string> CheckWarpCells(const MapCatalog& catalog) {
    std::vector<std::string> errors;
    const auto warps = ReadWarps(catalog.root, nullptr);
    for (const auto& map : MapNames(catalog.root)) {
        if (map.rfind("GENERATED_", 0) == 0) continue;
        std::vector<MapGrid::CsvProblem> ignored;   // --map-image reports these
        const std::string path = catalog.root + "/maps/" + map;
        const MapLayer ground = MapGrid::LoadCsvChecked(path + "_ground.csv", ignored);
        const MapLayer props = MapGrid::LoadCsvChecked(path + "_props.csv", ignored);
        for (const auto& p : MapPreview::WarpProblems(map, ground, props, catalog, warps))
            errors.push_back(map + "_props.csv: " + p.text);
    }
    return errors;
}

std::vector<std::string> CheckAll() {
    ItemDatabase::Load(ResourcePath("/data/items.json"));
    GameRuleSet rules;
    std::vector<std::string> all;
    for (auto part : {CheckNpcs(rules.Get()), CheckTriggers(rules.Get()), CheckItems(), CheckIds(), CheckMaps(),
                      CheckWarps(), CheckDisplay()})
        all.insert(all.end(), part.begin(), part.end());
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), all);
    PngIO images;
    for (auto part : {CheckWarpCells(catalog), CheckImages(catalog, images)})
        all.insert(all.end(), part.begin(), part.end());
    return all;
}

// ---- Schemas ----

namespace {

json KindProperties(const Rules& rules, const std::vector<std::string>& kinds) {
    json props = json::object();
    for (const auto& kind : kinds) {
        json p = json::object();
        if (const KindInfo* info = rules.Info(kind)) p["description"] = info->summary + ". Argument: " + info->argument;
        props[kind] = p;
    }
    return props;
}

json Definitions(const Rules& rules) {
    json defs;
    std::vector<std::string> plainConditions, plainEffects;
    for (const auto& k : rules.ConditionKinds())
        if (k != "all" && k != "any" && k != "not") plainConditions.push_back(k);
    for (const auto& k : rules.EffectKinds())
        if (k != "if") plainEffects.push_back(k);

    json condition = {{"type", "object"}, {"minProperties", 1}, {"maxProperties", 1}, {"additionalProperties", false}};
    condition["properties"] = KindProperties(rules, plainConditions);
    condition["properties"]["all"] = {{"description", "true if every condition holds"}, {"$ref", "#/definitions/conditions"}};
    condition["properties"]["any"] = {{"description", "true if at least one condition holds"}, {"$ref", "#/definitions/conditions"}};
    condition["properties"]["not"] = {{"description", "true if the condition doesn't hold"}, {"$ref", "#/definitions/condition"}};
    defs["condition"] = condition;
    defs["conditions"] = {{"description", "A condition or a list of them (all must hold)"},
                          {"anyOf", {{{"$ref", "#/definitions/condition"}},
                                     {{"type", "array"}, {"items", {{"$ref", "#/definitions/condition"}}}}}}};

    json effect = {{"type", "object"}, {"minProperties", 1}, {"additionalProperties", false}};
    effect["properties"] = KindProperties(rules, plainEffects);
    effect["properties"]["if"] = {{"description", "with \"then\" and/or \"else\": runs one of them"},
                                  {"$ref", "#/definitions/conditions"}};
    effect["properties"]["then"] = {{"$ref", "#/definitions/effects"}};
    effect["properties"]["else"] = {{"$ref", "#/definitions/effects"}};
    defs["effect"] = effect;
    defs["effects"] = {{"description", "An effect or a list of them, run in order"},
                       {"anyOf", {{{"$ref", "#/definitions/effect"}},
                                  {{"type", "array"}, {"items", {{"$ref", "#/definitions/effect"}}}}}}};
    return defs;
}

}  // namespace

json NpcsSchema(const Rules& rules) {
    json npc = {{"type", "object"}, {"required", {"id"}}};
    npc["properties"] = {
        {"id", {{"type", "integer"}, {"description", "Unique across props, NPCs and items; placed in a _props.csv"}}},
        {"texture", {{"type", "string"}, {"description", "Sprite name in Resources/npcs (<texture>_Down.png)"}}},
        {"visibleIf", {{"description", "Shown only while these hold"}, {"$ref", "#/definitions/conditions"}}},
        {"dialogue",
         {{"type", "array"},
          {"description", "The first entry whose \"if\" holds is said; an entry without \"if\" always matches"},
          {"items",
           {{"type", "object"},
            {"required", {"lines"}},
            {"additionalProperties", false},
            {"properties",
             {{"if", {{"$ref", "#/definitions/conditions"}}},
              {"lines", {{"type", "array"}, {"items", {{"type", "string"}}}}}}}}}}},
        {"then", {{"description", "Run when the dialogue closes"}, {"$ref", "#/definitions/effects"}}},
        {"flagOnInteract", {{"type", "string"}, {"description", "Set when the NPC walks up to the player (line of sight)"}}},
    };
    json schema = {{"$schema", "http://json-schema.org/draft-07/schema#"},
                   {"title", "npcs.json"},
                   {"type", "object"},
                   {"required", {"npcs"}},
                   {"properties", {{"$schema", {{"type", "string"}}}, {"npcs", {{"type", "array"}, {"items", npc}}}}}};
    schema["definitions"] = Definitions(rules);
    return schema;
}

json TriggersSchema(const Rules& rules) {
    json trigger = {{"type", "object"}, {"required", {"id", "on", "then"}}};
    trigger["properties"] = {
        {"id", {{"type", "string"}, {"description", "Unique; fired \"once\" triggers are saved by id"}}},
        {"on", {{"enum", rules.EventTypes()}, {"description", "The event that runs it"}}},
        {"if", {{"$ref", "#/definitions/conditions"}}},
        {"then", {{"$ref", "#/definitions/effects"}}},
        {"once", {{"type", "boolean"}}},
    };
    // Each event allows its own fields as filters ("map": "Study").
    json perEvent = json::array();
    for (const auto& type : rules.EventTypes()) {
        json allowed = {"id", "on", "if", "then", "once"};
        json fieldProps = json::object();
        for (const auto& field : *rules.EventFields(type)) {
            allowed.push_back(field);
            fieldProps[field] = {{"type", {"string", "integer", "boolean"}}, {"description", "Only when the event's " + field + " is this"}};
        }
        perEvent.push_back({{"if", {{"properties", {{"on", {{"const", type}}}}}}},
                            {"then", {{"propertyNames", {{"enum", allowed}}}, {"properties", fieldProps}}}});
    }
    trigger["allOf"] = perEvent;
    json schema = {{"$schema", "http://json-schema.org/draft-07/schema#"},
                   {"title", "triggers.json"},
                   {"type", "object"},
                   {"required", {"triggers"}},
                   {"properties", {{"$schema", {{"type", "string"}}}, {"triggers", {{"type", "array"}, {"items", trigger}}}}}};
    schema["definitions"] = Definitions(rules);
    return schema;
}

// ---- Story report ----

namespace {

struct Uses {
    std::vector<std::string> sets, reads, clears;
};
using Story = std::map<std::pair<std::string, std::string>, Uses>;   // (topic, name)

std::vector<std::string> NamesIn(const json& arg) {
    std::vector<std::string> names;
    if (arg.is_string()) names.push_back(arg.get<std::string>());
    else if (arg.is_array())
        for (const auto& a : arg) {
            if (a.is_string()) names.push_back(a.get<std::string>());
        }
    else if (arg.is_object() && arg.contains("item") && arg["item"].is_string())
        names.push_back(arg["item"].get<std::string>());
    return names;
}

void Walk(const json& j, const std::string& where, const Rules& rules, Story& story) {
    if (j.is_array()) {
        for (const auto& e : j) Walk(e, where, rules, story);
        return;
    }
    if (!j.is_object()) return;
    for (const auto& [key, value] : j.items()) {
        if (const KindInfo* info = rules.Info(key); info && !info->topic.empty()) {
            for (const auto& name : NamesIn(value)) {
                auto& uses = story[{info->topic, name}];
                if (info->use == KindInfo::Use::READS) uses.reads.push_back(where);
                else if (info->use == KindInfo::Use::SETS) uses.sets.push_back(where);
                else if (info->use == KindInfo::Use::CLEARS) uses.clears.push_back(where);
            }
        }
        Walk(value, where, rules, story);
    }
}

std::string Join(const std::vector<std::string>& v) {
    if (v.empty()) return "—";
    std::string s;
    for (const auto& e : v) s += (s.empty() ? "" : "; ") + e;
    return s;
}

std::string MermaidId(const std::string& s) {
    std::string id;
    for (char c : s) id += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return id;
}

}  // namespace

std::string StoryReport(const Rules& rules) {
    Story story;
    // Where each NPC stands, for labels.
    std::map<int, std::vector<std::string>> placed;
    const json items = LoadJson("data/items.json", nullptr);
    std::map<int, std::string> itemIds;
    for (const auto& item : List(items, "items")) itemIds[item.value("id", 0)] = item.value("name", "?");
    for (const auto& map : MapNames()) {
        const MapLayer props = Layer(map, "props");
        for (size_t y = 0; y < props.size(); ++y)
            for (size_t x = 0; x < props[y].size(); ++x) {
                placed[props[y][x]].push_back(map);
                if (itemIds.count(props[y][x]))
                    story[{"item", itemIds[props[y][x]]}].sets.push_back(
                        "lying on " + map + " (" + std::to_string(x) + ", " + std::to_string(y) + ")");
            }
    }

    for (const auto& npc : List(LoadJson("data/npcs.json", nullptr), "npcs")) {
        std::string label = NpcLabel(npc);
        auto& maps = placed[npc.value("id", 0)];
        std::sort(maps.begin(), maps.end());
        maps.erase(std::unique(maps.begin(), maps.end()), maps.end());
        label += maps.empty() ? " [not on any map]" : " on " + Join(maps);
        if (npc.contains("visibleIf")) Walk(npc["visibleIf"], label + " visibleIf", rules, story);
        if (npc.contains("dialogue")) Walk(npc["dialogue"], label + " dialogue", rules, story);
        if (npc.contains("then")) Walk(npc["then"], label + " then", rules, story);
        const std::string walkUp = npc.value("flagOnInteract", "");
        if (!walkUp.empty()) story[{"flag", walkUp}].sets.push_back(label + " flagOnInteract");
    }
    for (const auto& trigger : List(LoadJson("data/triggers.json", nullptr), "triggers")) {
        const std::string label = "trigger \"" + trigger.value("id", "?") + "\"";
        const std::string on = trigger.value("on", "");
        const std::pair<const char*, const char*> watched[] = {
            {"FlagChanged", "flag"}, {"ClueAdded", "clue"}, {"ItemObtained", "item"}};
        for (const auto& [event, field] : watched)
            if (on == event && trigger.contains(field) && trigger[field].is_string())
                story[{field, trigger[field].get<std::string>()}].reads.push_back(label + " on " + on);
        if (trigger.contains("if")) Walk(trigger["if"], label + " if", rules, story);
        if (trigger.contains("then")) Walk(trigger["then"], label + " then", rules, story);
    }

    std::ostringstream out;
    out << "# Story report\n\nWhere each flag, clue and item is set and read, from npcs.json, triggers.json and "
           "the maps.\n";
    std::vector<std::string> warnings, unused;
    for (const char* topic : {"flag", "clue", "item"}) {
        out << "\n## " << char(std::toupper(topic[0])) << (topic + 1) << "s\n\n| " << topic
            << " | set by | read by | cleared by |\n| --- | --- | --- | --- |\n";
        for (const auto& [key, uses] : story) {
            if (key.first != topic) continue;
            out << "| `" << key.second << "` | " << Join(uses.sets) << " | " << Join(uses.reads) << " | "
                << Join(uses.clears) << " |\n";
            if (!uses.reads.empty() && uses.sets.empty())
                warnings.push_back(std::string(topic) + " `" + key.second +
                                   "` is read but nothing sets it: " + Join(uses.reads));
            if (uses.reads.empty() && !uses.sets.empty())
                unused.push_back(std::string(topic) + " `" + key.second + "`");
        }
    }
    out << "\n## Problems\n\n";
    if (warnings.empty()) out << "None: everything that is read is set somewhere.\n";
    for (const auto& w : warnings) out << "- " << w << "\n";
    out << "\n## Set but never read\n\nNot errors (they may be for later), but nothing reacts to them yet.\n\n";
    if (unused.empty()) out << "None.\n";
    for (const auto& u : unused) out << "- " << u << "\n";

    out << "\n## Graph (flags and clues)\n\n```mermaid\nflowchart LR\n";
    for (const auto& [key, uses] : story) {
        if (key.first == "item") continue;
        const std::string node = MermaidId(key.first + "_" + key.second);
        out << "  " << node << "{{\"" << key.first << ": " << key.second << "\"}}\n";
        for (const auto& s : uses.sets) out << "  " << MermaidId(s) << "[\"" << s << "\"] --> " << node << "\n";
        for (const auto& r : uses.reads) out << "  " << node << " --> " << MermaidId(r) << "[\"" << r << "\"]\n";
    }
    out << "```\n";
    return out.str();
}

// ---- Map as text ----

std::string MapText(const std::string& mapName, std::string& error) {
    const auto names = MapNames();
    if (!std::binary_search(names.begin(), names.end(), mapName)) {
        error = "no map \"" + mapName + "\" in " + ResourcePath("/maps");
        return "";
    }
    const MapLayer ground = Layer(mapName, "ground"), props = Layer(mapName, "props");
    std::map<int, bool> tileWalkable, propWalkable;
    for (const auto& t : List(LoadJson("data/tiles.json", nullptr), "tiles"))
        tileWalkable[t.value("id", -999)] = t.value("walkable", true);
    for (const auto& p : List(LoadJson("data/props.json", nullptr), "props"))
        propWalkable[p.value("id", -999)] = p.value("walkable", true);
    std::map<int, json> npcs;
    for (const auto& n : List(LoadJson("data/npcs.json", nullptr), "npcs")) npcs[n.value("id", 0)] = n;
    std::map<int, std::string> items;
    for (const auto& i : List(LoadJson("data/items.json", nullptr), "items")) items[i.value("id", 0)] = i.value("name", "?");
    std::map<std::pair<int, int>, std::string> warps;
    for (const auto& w : ReadWarps(nullptr))
        if (w.from == mapName)
            warps[{w.fx, w.fy}] = w.to + " " + std::to_string(w.tx) + " " + std::to_string(w.ty);

    std::ostringstream grid, legend;
    const int height = static_cast<int>(ground.size());
    const int width = height ? static_cast<int>(ground[0].size()) : 0;
    grid << mapName << " (" << width << "x" << height << ")\n    ";
    for (int x = 0; x < width; ++x) grid << (x % 10 == 0 ? char('0' + (x / 10) % 10) : ' ');
    grid << "\n    ";
    for (int x = 0; x < width; ++x) grid << char('0' + x % 10);
    grid << "\n";
    for (int y = 0; y < height; ++y) {
        grid << (y < 10 ? "  " : y < 100 ? " " : "") << y << " ";
        for (int x = 0; x < width; ++x) {
            const int tile = MapGrid::CellAt(ground, x, y, -1);
            const int prop = MapGrid::CellAt(props, x, y, -1);
            char c = tile == -1 || !tileWalkable.count(tile) ? ' ' : tileWalkable[tile] ? '.' : '#';
            if (warps.count({x, y})) {
                c = 'W';
                legend << "  W (" << x << ", " << y << ") warp to " << warps[{x, y}] << "\n";
            } else if (npcs.count(prop)) {
                c = 'N';
                const json& n = npcs[prop];
                std::string first;
                if (n.contains("dialogue") && n["dialogue"].is_array() && !n["dialogue"].empty()) {
                    const json lines = n["dialogue"].back().value("lines", json::array());
                    if (!lines.empty() && lines[0].is_string()) first = lines[0].get<std::string>();
                }
                legend << "  N (" << x << ", " << y << ") " << NpcLabel(n) << ": \"" << first << "\"\n";
            } else if (items.count(prop)) {
                c = 'i';
                legend << "  i (" << x << ", " << y << ") item " << items[prop] << "\n";
            } else if (propWalkable.count(prop) && !propWalkable[prop]) {
                c = 'X';
            }
            grid << c;
        }
        grid << "\n";
    }
    grid << "\n  . floor   # wall or solid tile   X solid prop   (blank) nothing\n";
    return grid.str() + legend.str();
}

}  // namespace ContentTools
