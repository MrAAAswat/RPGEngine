#include "ContentTools.hpp"

#include "Character.hpp"
#include "ColorGrade.hpp"
#include "ItemDatabase.hpp"
#include "MapCatalog.hpp"
#include "MapChecks.hpp"
#include "MapGrid.hpp"
#include "MapPreview.hpp"
#include "NpcRules.hpp"
#include "PngIO.hpp"
#include "ResourcePaths.hpp"
#include "Triggers.hpp"
#include "Zones.hpp"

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
        w.fromCol = static_cast<int>(line.find(w.from)) + 1;
        in >> w.fx >> w.fy >> arrow >> std::ws;
        if (in) w.toCol = static_cast<int>(in.tellg()) + 1;
        if (!(in >> w.to >> w.tx >> w.ty) || arrow != "->") {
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

namespace {
class NoSprites : public Character {
public:
    NoSprites() : Character(0.0f, 0.0f) {}

protected:
    void LoadSprites() override {}
};
}  // namespace

GameRuleSet::GameRuleSet()
    : m_Player(std::make_unique<NoSprites>()), m_Definition(MakeGame()), m_Game(std::make_unique<GameContext>(*m_Player)) {
    SetUpGame(*m_Definition, *m_Game, m_Rules, m_Dialogues, m_Screen, m_Errors);
}
GameRuleSet::~GameRuleSet() = default;
StoryReach GameRuleSet::Reach() const { return StoryReach::Find(ResourcePaths::Root(), m_Definition->Start().map, m_Rules, PresentTopic()); }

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
    Zones zones;
    if (const json z = LoadJson("data/zones.json", &errors); !z.is_null()) zones.Define(z, errors);
    std::vector<std::string> ids;
    for (const auto& zone : zones.All()) ids.push_back(zone.id);
    for (const auto& t : triggers.All())
        if (const auto it = t.match.find("zone"); it != t.match.end() && std::find(ids.begin(), ids.end(), it->second) == ids.end()) {
            const std::string closest = ClosestName(it->second, ids);
            errors.push_back("triggers.json: trigger \"" + t.id + "\": no zone \"" + it->second + "\" in zones.json" +
                             (closest.empty() ? "" : "; did you mean \"" + closest + "\"?"));
        }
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

std::vector<std::string> CheckMaps(const MapCatalog& catalog) {
    std::vector<std::string> errors;
    for (const auto& map : MapNames(catalog.root))
        for (const auto& d : MapPreview::ReadLayers(map, catalog).problems)
            errors.push_back(fs::u8path(d.file).filename().u8string() + ":" + std::to_string(d.line) + ": " + d.text);
    return errors;
}

std::vector<std::string> CheckDisplay() {
    std::vector<std::string> errors;
    ColorGrade::Load(ResourcePath("/data/display.json"), errors);
    return errors;
}

std::vector<std::string> CheckWarps(const MapCatalog& catalog) {
    std::vector<std::string> errors;
    const auto warps = ReadWarps(catalog.root, &errors);
    MapChecks::MapSet maps(catalog);
    for (const auto& w : warps)
        for (const auto& e : MapChecks::WarpErrors(w, maps))
            errors.push_back("connections.txt:" + std::to_string(w.line) + ": " + e.text);
    return errors;
}

std::vector<std::string> CheckAll() {
    ItemDatabase::Load(ResourcePath("/data/items.json"));
    GameRuleSet rules;
    std::vector<std::string> all;
    for (auto part : {CheckNpcs(rules.Get()), CheckTriggers(rules.Get()), rules.Errors(), rules.Definition().CheckStory(rules.Get(), rules.Reach()), CheckItems(), CheckIds(),
                      CheckDisplay()})
        all.insert(all.end(), part.begin(), part.end());
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), all);
    PngIO images;
    for (auto part : {CheckMaps(catalog), CheckWarps(catalog), CheckImages(catalog, images)})
        all.insert(all.end(), part.begin(), part.end());
    MapChecks::MapSet maps(catalog);
    for (const auto& d : MapChecks::ZoneErrors(maps)) all.push_back("zones.json:" + std::to_string(d.line) + ": " + d.text);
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
        {"looks",
         {{"type", "array"},
          {"description", "Drawn as the first whose \"if\" holds, else as \"texture\""},
          {"items",
           {{"type", "object"},
            {"required", {"texture"}},
            {"additionalProperties", false},
            {"properties", {{"if", {{"$ref", "#/definitions/conditions"}}}, {"texture", {{"type", "string"}}}}}}}}},
        {"dialogue",
         {{"type", {"array", "string"}},
          {"description", "The first entry whose \"if\" holds is said (no \"if\" = always); or the id of a dialogue in dialogues.json"},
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

json DialoguesSchema(const Rules& rules) {
    const json name = {{"type", "string"}};
    const json lines = {{"description", "A line or a list of lines"}, {"type", {"string", "array"}}, {"items", name}};
    const json conditions = {{"$ref", "#/definitions/conditions"}}, effects = {{"$ref", "#/definitions/effects"}};
    json choice = {{"type", "object"}, {"required", {"text"}}, {"additionalProperties", false}};
    choice["properties"] = {{"text", name}, {"if", conditions}, {"then", effects},
                            {"goto", {{"type", "string"}, {"description", "The next node; none = the dialogue ends"}}}};
    json node = {{"type", "object"}, {"additionalProperties", false}};
    node["properties"] = {
        {"lines", lines},
        {"then", {{"description", "Run when the lines have been said"}, {"$ref", "#/definitions/effects"}}},
        {"choices", {{"type", "array"}, {"items", choice}}},
        {"present", {{"type", "object"}, {"required", {"default"}}, {"additionalProperties", name},
                     {"description", "Lets the player show something: its id -> the node that answers, and \"default\" for the rest"}}},
        {"goto", {{"type", "string"}, {"description", "The next node, when there is no choice to make"}}},
    };
    json start = {{"type", "object"}, {"required", {"node"}}, {"additionalProperties", false}};
    start["properties"] = {{"if", conditions}, {"node", name}};
    json dialogue = {{"type", "object"}, {"required", {"id", "start", "nodes"}}, {"additionalProperties", false}};
    dialogue["properties"] = {
        {"id", name},
        {"start", {{"description", "The first node, or a list: the first entry whose \"if\" holds"},
                   {"type", {"string", "array"}}, {"items", start}}},
        {"nodes", {{"type", "object"}, {"additionalProperties", node}}},
    };
    json schema = {{"$schema", "http://json-schema.org/draft-07/schema#"},
                   {"title", "dialogues.json"},
                   {"type", "object"},
                   {"required", {"dialogues"}},
                   {"properties", {{"$schema", name}, {"dialogues", {{"type", "array"}, {"items", dialogue}}}}}};
    schema["definitions"] = Definitions(rules);
    return schema;
}

namespace {
json ZonesSchema() {
    return json::parse(R"({
      "$schema": "http://json-schema.org/draft-07/schema#",
      "title": "zones.json", "type": "object", "required": ["zones"],
      "properties": {
        "$schema": {"type": "string"},
        "zones": {"type": "array", "items": {
          "type": "object", "required": ["id", "map", "x", "y"], "additionalProperties": false,
          "properties": {
            "id": {"type": "string", "description": "What a trigger names: \"on\": \"ZoneEntered\", \"zone\": id"},
            "map": {"type": "string"},
            "x": {"type": "integer", "minimum": 0, "description": "The top left cell; the map viewer shows it"},
            "y": {"type": "integer", "minimum": 0},
            "w": {"type": "integer", "minimum": 1, "description": "In cells; 1 if left out"},
            "h": {"type": "integer", "minimum": 1}}}}}})");
}
}  // namespace

std::vector<std::pair<std::string, json>> AllSchemas(const GameRuleSet& rules) {
    std::vector<std::pair<std::string, json>> all = {{"npcs", NpcsSchema(rules.Get())},
                                                     {"triggers", TriggersSchema(rules.Get())},
                                                     {"dialogues", DialoguesSchema(rules.Get())},
                                                     {"zones", ZonesSchema()}};
    for (auto& own : rules.Definition().Schemas()) all.push_back(std::move(own));
    return all;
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

void Walk(const json& j, const std::string& where, const GameRuleSet& set, Story& story) {
    const Rules& rules = set.Get();
    if (j.is_array()) {
        for (const auto& e : j) Walk(e, where, set, story);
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
        if (key == "present" && value.is_object())
            for (const auto& [thing, node] : value.items())
                if (thing != "default") story[{set.PresentTopic(), thing}].reads.push_back(where);
        Walk(value, where, set, story);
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

std::string StoryReport(const GameRuleSet& rules) {
    const auto topics = rules.Get().Topics();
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
    for (const auto& dialogue : List(LoadJson("data/dialogues.json", nullptr), "dialogues"))
        Walk(dialogue, "dialogue \"" + dialogue.value("id", "?") + "\"", rules, story);
    for (const auto& trigger : List(LoadJson("data/triggers.json", nullptr), "triggers")) {
        const std::string label = "trigger \"" + trigger.value("id", "?") + "\"";
        const std::string on = trigger.value("on", "");
        for (const auto& field : topics)   // "on": "FlagChanged", "flag": "x"
            if (trigger.contains(field) && trigger[field].is_string())
                story[{field, trigger[field].get<std::string>()}].reads.push_back(label + " on " + on);
        if (trigger.contains("if")) Walk(trigger["if"], label + " if", rules, story);
        if (trigger.contains("then")) Walk(trigger["then"], label + " then", rules, story);
    }

    std::ostringstream out;
    out << "# Story report\n\nWhere each thing is set and read, from npcs.json, dialogues.json, "
           "triggers.json and the maps.\n";
    std::vector<std::string> warnings, unused;
    for (const std::string& topic : topics) {
        out << "\n## " << static_cast<char>(std::toupper(static_cast<unsigned char>(topic[0]))) << topic.substr(1) << "s\n\n| " << topic
            << " | set by | read by | cleared by |\n| --- | --- | --- | --- |\n";
        for (const auto& [key, uses] : story) {
            if (key.first != topic) continue;
            out << "| `" << key.second << "` | " << Join(uses.sets) << " | " << Join(uses.reads) << " | "
                << Join(uses.clears) << " |\n";
            if (!uses.reads.empty() && uses.sets.empty())
                warnings.push_back(topic + " `" + key.second +
                                   "` is read but nothing sets it: " + Join(uses.reads));
            if (uses.reads.empty() && !uses.sets.empty())
                unused.push_back(topic + " `" + key.second + "`");
        }
    }
    out << "\n## Problems\n\n";
    if (warnings.empty()) out << "None: everything that is read is set somewhere.\n";
    for (const auto& w : warnings) out << "- " << w << "\n";
    out << "\n## Set but never read\n\nNot errors (they may be for later), but nothing reacts to them yet.\n\n";
    if (unused.empty()) out << "None.\n";
    for (const auto& u : unused) out << "- " << u << "\n";

    out << "\n## Graph\n\n```mermaid\nflowchart LR\n";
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
        if (const std::string closest = ClosestName(mapName, names); !closest.empty())
            error += "; did you mean \"" + closest + "\"?";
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
                legend << "  N (" << x << ", " << y << ") " << NpcLabel(n) << ": \"" << NpcOpeningLine(n) << "\"\n";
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
