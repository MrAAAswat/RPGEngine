#include "EditorContext.hpp"

#include "Fields.hpp"
#include "MapGrid.hpp"
#include "MapViewerModel.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

json ReadData(const std::string& root, const std::string& file) {
    std::ifstream in(fs::u8path(root + "/data/" + file), std::ios::binary);
    if (!in) return nullptr;
    json j = json::parse(in, nullptr, false);
    return j.is_discarded() ? json() : j;
}

const json* EntryOf(const json& file, const std::string& list, const std::string& id) {
    if (!file.is_object() || !file.contains(list) || !file[list].is_array()) return nullptr;
    for (const auto& e : file[list])
        if (e.is_object() && e.contains("id") &&
            (e["id"].is_string() ? e["id"].get<std::string>() == id : e["id"].dump() == id))
            return &e;
    return nullptr;
}

bool HasMap(const std::string& root, const std::string& map) {
    std::error_code ec;
    return !map.empty() && fs::exists(fs::u8path(root + "/maps/" + map + "_props.csv"), ec);
}

// The cells of a zone's rectangle, row by row.
std::optional<MapPlace> ZonePlace(const std::string& root, const std::string& id, std::string& why) {
    const json zones = ReadData(root, "zones.json");
    const json* zone = EntryOf(zones, "zones", id);
    if (!zone) {
        why = "no zone \"" + id + "\" in zones.json";
        return std::nullopt;
    }
    const Fields f(*zone);
    MapPlace place{f.Text("map", ""), {}};
    if (place.map.empty()) {
        why = "the zone \"" + id + "\" has no map";
        return std::nullopt;
    }
    const int x = f.Whole("x", 0), y = f.Whole("y", 0), w = f.Whole("w", 1), h = f.Whole("h", 1);
    for (int r = y; r < y + h; ++r)
        for (int c = x; c < x + w; ++c) place.cells.push_back({c, r});
    return place;
}

}  // namespace

bool EditorContext::MayHavePlace(const StoryRef& ref) {
    return ref.kind == "npc" || ref.kind == "zone" || ref.kind == "map" || ref.kind == "trigger" ||
           ref.kind == "dialogue";
}

std::optional<MapPlace> EditorContext::PlaceOf(const std::string& root, const StoryRef& ref, const std::string& prefer,
                                               std::string& why) {
    if (ref.kind == "npc") {
        int id = 0;
        try {
            id = std::stoi(ref.id);
        } catch (const std::exception&) {
            why = "\"" + ref.id + "\" isn't an NPC's id";
            return std::nullopt;
        }
        std::map<std::string, std::vector<glm::ivec2>> places;   // by map name
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(fs::u8path(root + "/maps"), ec)) {
            const std::string file = e.path().filename().u8string();
            const std::string ending = "_props.csv";
            if (file.size() <= ending.size() || file.compare(file.size() - ending.size(), ending.size(), ending) != 0)
                continue;
            const MapLayer layer = MapGrid::LoadCsv(e.path().u8string());
            for (int y = 0; y < static_cast<int>(layer.size()); ++y)
                for (int x = 0; x < static_cast<int>(layer[y].size()); ++x)
                    if (layer[y][x] == id) places[file.substr(0, file.size() - ending.size())].push_back({x, y});
        }
        if (places.empty()) {
            why = "NPC " + ref.id + " stands on no map";
            return std::nullopt;
        }
        const auto it = places.count(prefer) ? places.find(prefer) : places.begin();
        return MapPlace{it->first, it->second};
    }
    if (ref.kind == "zone") return ZonePlace(root, ref.id, why);
    if (ref.kind == "map") {
        if (!HasMap(root, ref.id)) {
            why = "no map \"" + ref.id + "\"";
            return std::nullopt;
        }
        MapPlace place{ref.id, {}};
        int row = 0, column = 0;
        if (std::sscanf(ref.pointer.c_str(), "/%d/%d", &row, &column) == 2) place.cells.push_back({column, row});
        return place;
    }
    if (ref.kind == "trigger") {
        const json triggers = ReadData(root, "triggers.json");
        const json* t = EntryOf(triggers, "triggers", ref.id);
        if (!t) {
            why = "no trigger \"" + ref.id + "\" in triggers.json";
            return std::nullopt;
        }
        if (t->contains("zone") && (*t)["zone"].is_string()) return ZonePlace(root, (*t)["zone"].get<std::string>(), why);
        const std::string map = t->contains("map") && (*t)["map"].is_string() ? (*t)["map"].get<std::string>() : "";
        if (!HasMap(root, map)) {
            why = "trigger \"" + ref.id + "\" doesn't wait for something in a place";
            return std::nullopt;
        }
        MapPlace place{map, {}};
        if (t->contains("x") && t->contains("y") && (*t)["x"].is_number_integer() && (*t)["y"].is_number_integer())
            place.cells.push_back({(*t)["x"].get<int>(), (*t)["y"].get<int>()});
        return place;
    }
    if (ref.kind == "dialogue") {
        const json npcs = ReadData(root, "npcs.json");
        if (npcs.is_object() && npcs.contains("npcs") && npcs["npcs"].is_array())
            for (const auto& npc : npcs["npcs"])
                if (npc.is_object() && npc.contains("dialogue") && npc["dialogue"] == ref.id) {
                    std::string ignored;
                    if (auto place = PlaceOf(root, {"npc", std::to_string(Fields(npc).Id().value_or(0)), ""}, prefer, ignored))
                        return place;
                }
        why = "no one on a map starts the conversation \"" + ref.id + "\"";
        return std::nullopt;
    }
    why = "a " + (ref.kind.empty() ? std::string("thing") : ref.kind) + " has no place on a map";
    return std::nullopt;
}

bool EditorContext::Reveal(const StoryRef& ref, std::string& why) {
    if (!model || !show) {
        why = "there is no map in this window (the studio, --map-view, has one)";
        return false;
    }
    const auto place = PlaceOf(root, ref, model->CurrentScene().map, why);
    if (!place) return false;
    show(*place);
    return true;
}
