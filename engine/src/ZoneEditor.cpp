#include "ZoneEditor.hpp"

#include "Fields.hpp"
#include "JsonEdit.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace ZoneEditor {

namespace {

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

std::string Outside(const Zone& z, int mapW, int mapH) {
    if (z.w < 1 || z.h < 1) return "a zone is at least one cell";
    if (z.x < 0 || z.y < 0 || z.x + z.w > mapW || z.y + z.h > mapH)
        return "it would reach outside " + z.map + " (" + std::to_string(mapW) + "x" + std::to_string(mapH) + ")";
    return "";
}

ordered_json Entry(const Zone& z) {
    ordered_json e;
    e["id"] = z.id;
    e["map"] = z.map;
    e["x"] = z.x;
    e["y"] = z.y;
    e["w"] = z.w;
    e["h"] = z.h;
    return e;
}

// { "id": "a", "map": "M", "x": 0 }: one line, as The Finals' zones.json writes its zones.
std::string OneLine(const ordered_json& entry) {
    std::string s;
    for (const auto& [key, value] : entry.items()) s += (s.empty() ? "{ " : ", ") + json(key).dump() + ": " + value.dump();
    return s + " }";
}

bool Blank(const std::string& text) { return text.find_first_not_of(" \t\r\n") == std::string::npos; }

// Why the name `id` can't change hands now: a zone the game leaves out has it. "" if none has.
std::string BrokenZone(const std::string& zonesText, const std::string& id) {
    const json file = Blank(zonesText) ? json() : json::parse(zonesText, nullptr, false);
    if (!file.is_object() || !file.contains("zones") || !file["zones"].is_array()) return "";
    const auto kept = ZonesIn(zonesText);
    const auto named = std::count_if(file["zones"].begin(), file["zones"].end(), [&](const json& z) { return Fields(z).Text("id", "") == id; });
    const auto whole = std::count_if(kept.begin(), kept.end(), [&](const Zone& z) { return z.id == id; });
    return named > whole ? "zones.json: zone \"" + id + "\" is broken and still has that name; mend it first" : "";
}

// The same for a trigger that waits for a zone and names `id` in a field ZoneEntered hasn't got.
std::string BrokenTrigger(const json& triggers, const std::string& id) {
    if (!triggers.is_object() || !triggers.contains("triggers") || !triggers["triggers"].is_array()) return "";
    const json& list = triggers["triggers"];
    for (size_t i = 0; i < list.size(); ++i) {
        if (Fields(list[i]).Text("on", "") != "ZoneEntered") continue;
        for (const auto& [key, value] : list[i].items())
            if (key != "id" && key != "map" && key != "zone" && value == id) {
                const std::string name = Fields(list[i]).Text("id", "");
                return "triggers.json: " + (name.empty() ? "triggers[" + std::to_string(i) + "]" : "trigger \"" + name + "\"") +
                       " is broken and still names \"" + id + "\"; mend it first";
            }
    }
    return "";
}

std::string Count(size_t n, const std::string& thing) { return std::to_string(n) + " " + thing + (n == 1 ? "" : "s"); }

std::string List(const std::vector<std::string>& names) {
    std::string s;
    for (const auto& n : names) s += (s.empty() ? "" : ", ") + n;
    return s;
}

}  // namespace

const Zone* At(const std::vector<Zone>& zones, const std::string& map, glm::ivec2 cell) {
    const Zone* best = nullptr;
    for (const auto& z : zones)
        if (z.map == map && z.Contains(cell.x, cell.y) && (!best || z.w * z.h < best->w * best->h)) best = &z;
    return best;
}

int GripAt(const Zone& z, glm::vec2 p, float near) {
    // How far inside each edge the point is (less than 0: outside it).
    const float left = p.x - static_cast<float>(z.x), right = static_cast<float>(z.x + z.w) - p.x;
    const float top = p.y - static_cast<float>(z.y), bottom = static_cast<float>(z.y + z.h) - p.y;
    if (left < -near || right < -near || top < -near || bottom < -near) return NONE;
    const float innerX = std::min(near, static_cast<float>(z.w) / 3.0f), innerY = std::min(near, static_cast<float>(z.h) / 3.0f);
    auto at = [&](float inside, float inner) { return inside <= inner; };   // (never below -near: see above)
    int grip = MOVE;
    if (at(left, innerX) && (!at(right, innerX) || left <= right)) grip |= LEFT;
    else if (at(right, innerX)) grip |= RIGHT;
    if (at(top, innerY) && (!at(bottom, innerY) || top <= bottom)) grip |= TOP;
    else if (at(bottom, innerY)) grip |= BOTTOM;
    return grip;
}

Zone Dragged(const Zone& z, int grip, glm::vec2 from, glm::vec2 to) {
    Zone d = z;
    if (grip == NONE) return d;
    const int byX = static_cast<int>(std::lround(to.x - from.x)), byY = static_cast<int>(std::lround(to.y - from.y));
    if (grip == MOVE) {
        d.x += byX;
        d.y += byY;
        return d;
    }
    int left = z.x, right = z.x + z.w, top = z.y, bottom = z.y + z.h;
    if (grip & LEFT) left = std::min(left + byX, right - 1);
    if (grip & RIGHT) right = std::max(right + byX, left + 1);
    if (grip & TOP) top = std::min(top + byY, bottom - 1);
    if (grip & BOTTOM) bottom = std::max(bottom + byY, top + 1);
    d.x = left;
    d.y = top;
    d.w = right - left;
    d.h = bottom - top;
    return d;
}

Zone Spanning(const std::string& id, const std::string& map, glm::ivec2 a, glm::ivec2 b) {
    Zone z;
    z.id = id;
    z.map = map;
    z.x = std::min(a.x, b.x);
    z.y = std::min(a.y, b.y);
    z.w = std::abs(a.x - b.x) + 1;
    z.h = std::abs(a.y - b.y) + 1;
    return z;
}

std::string FreeId(const std::vector<Zone>& zones) {
    auto taken = [&](const std::string& id) {
        return std::any_of(zones.begin(), zones.end(), [&](const Zone& z) { return z.id == id; });
    };
    if (!taken("zone")) return "zone";
    for (int n = 2;; ++n)
        if (!taken("zone_" + std::to_string(n))) return "zone_" + std::to_string(n);
}

std::string IdProblem(const std::string& id, const std::vector<Zone>& zones, const std::string& except) {
    if (id.empty()) return "a zone needs a name";
    if (id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
        return "a zone's name has only letters, digits and _, as back_of_the_class";
    for (const auto& z : zones)
        if (z.id == id && id != except) return "the zone \"" + id + "\" of " + z.map + " is called that already";
    return "";
}

std::vector<Zone> ZonesIn(const std::string& zonesText) {
    if (Blank(zonesText)) return {};
    Zones zones;
    std::vector<std::string> ignored;
    zones.Define(json::parse(zonesText, nullptr, false), ignored);
    return zones.All();
}

std::vector<std::string> UsedBy(const json& triggers, const std::string& id) {
    std::vector<std::string> out;
    if (!triggers.is_object() || !triggers.contains("triggers") || !triggers["triggers"].is_array()) return out;
    const json& list = triggers["triggers"];
    for (size_t i = 0; i < list.size(); ++i) {
        const json& t = list[i];
        if (t.is_object() && t.contains("zone") && t["zone"] == id)   // whatever its "on": it may be misspelled
            out.push_back(t.contains("id") && t["id"].is_string() ? t["id"].get<std::string>() : "triggers[" + std::to_string(i) + "]");
    }
    return out;
}

std::string UsedByText(const std::vector<std::string>& triggers) {
    if (triggers.empty()) return "no trigger waits for it yet";
    return "used by " + Count(triggers.size(), "trigger") + ": " + List(triggers);
}

std::string Where(const Zone& z) {
    return std::to_string(z.w) + "x" + std::to_string(z.h) + " at " + std::to_string(z.x) + "," + std::to_string(z.y) + " of " + z.map;
}

Edit Add(const std::string& zonesText, const Zone& zone, int mapW, int mapH, const std::string& schema) {
    Edit e;
    if (!(e.error = IdProblem(zone.id, ZonesIn(zonesText))).empty() || !(e.error = Outside(zone, mapW, mapH)).empty() ||
        !(e.error = BrokenZone(zonesText, zone.id)).empty())
        return e;
    e.what = "made the zone \"" + zone.id + "\": " + Where(zone);
    if (Blank(zonesText)) {   // the game's first zone
        e.zones = "{\n" + (schema.empty() ? std::string() : "  \"$schema\": " + json(schema).dump() + ",\n") +
                  "  \"zones\": [\n    " + OneLine(Entry(zone)) + "\n  ]\n}\n";
        return e;
    }
    const json file = json::parse(zonesText, nullptr, false);
    if (!file.is_object()) {
        e.error = "zones.json isn't valid JSON; fix it first";
        return e;
    }
    std::string text = zonesText, error;
    if (!file.contains("zones") && !JsonEdit::SetMember(zonesText, "", "zones", ordered_json::array(), text, error)) {
        e.error = "zones.json: " + error;
        return e;
    }
    if (!JsonEdit::Apply(text, {JsonEdit::Change::Insert("zones", Entry(zone))}, e.zones, error)) e.error = "zones.json: " + error;
    return e;
}

Edit Change(const std::string& zonesText, const std::string& id, const Zone& to, int mapW, int mapH) {
    Edit e;
    const auto zones = ZonesIn(zonesText);
    const auto it = std::find_if(zones.begin(), zones.end(), [&](const Zone& z) { return z.id == id; });
    if (it == zones.end()) {
        e.error = "zones.json has no zone \"" + id + "\" now";
        return e;
    }
    Zone moved = to;
    moved.id = id;
    moved.map = it->map;
    if (!(e.error = Outside(moved, mapW, mapH)).empty() || !(e.error = BrokenZone(zonesText, id)).empty()) return e;
    // Only the numbers that change; w and h of 1 aren't written into a zone that leaves them out.
    const json file = json::parse(zonesText, nullptr, false);   // (it parses: the zone was found in it)
    json entry = json::object();
    for (const auto& z : file["zones"])
        if (Fields(z).Text("id", "") == id) {
            entry = z;
            break;
        }
    std::vector<JsonEdit::Change> changes;
    for (const auto& [key, value, missing] : {std::tuple{"x", moved.x, 0}, std::tuple{"y", moved.y, 0},
                                              std::tuple{"w", moved.w, 1}, std::tuple{"h", moved.h, 1}}) {
        const bool there = entry.contains(key);
        if ((there && entry[key] == value) || (!there && value == missing)) continue;
        changes.push_back(JsonEdit::Change::Set("zones", id, key, value));
    }
    if (changes.empty()) return e;
    std::string error;
    if (!JsonEdit::Apply(zonesText, changes, e.zones, error)) {
        e.error = "zones.json: " + error;
        return e;
    }
    const bool resized = moved.w != it->w || moved.h != it->h;
    e.what = std::string(resized ? "resized" : "moved") + " the zone \"" + id + "\": " + Where(moved);
    return e;
}

Edit Rename(const std::string& zonesText, const std::string& triggersText, const std::string& from, const std::string& to) {
    Edit e;
    if (from == to) return e;
    const auto zones = ZonesIn(zonesText);
    if (std::none_of(zones.begin(), zones.end(), [&](const Zone& z) { return z.id == from; })) {
        e.error = "zones.json has no zone \"" + from + "\" now";
        return e;
    }
    const json triggers = Blank(triggersText) ? json() : json::parse(triggersText, nullptr, false);
    if (!(e.error = IdProblem(to, zones, from)).empty() || !(e.error = BrokenZone(zonesText, from)).empty() ||
        !(e.error = BrokenZone(zonesText, to)).empty() || !(e.error = BrokenTrigger(triggers, from)).empty())
        return e;
    // (JsonEdit::Apply keeps an entry's id: the name is changed where it stands.)
    std::string error;
    const json file = json::parse(zonesText, nullptr, false);
    size_t index = 0;
    while (index < file["zones"].size() && Fields(file["zones"][index]).Text("id", "") != from) ++index;
    if (!JsonEdit::ReplaceString(zonesText, "/zones/" + std::to_string(index) + "/id", from, to, e.zones, error)) {
        e.error = "zones.json: " + error;
        return e;
    }
    // The triggers waiting for it wait for the new name.
    const auto users = UsedBy(triggers, from);
    if (!users.empty()) {
        std::string text = triggersText;
        const json& list = triggers["triggers"];
        for (size_t i = 0; i < list.size(); ++i) {
            const json& t = list[i];
            if (!t.is_object() || !t.contains("zone") || t["zone"] != from) continue;
            std::string out;
            if (!JsonEdit::ReplaceString(text, "/triggers/" + std::to_string(i) + "/zone", from, to, out, error)) {
                e = Edit{};
                e.error = "triggers.json: " + error;
                return e;
            }
            text = std::move(out);
        }
        e.triggers = std::move(text);
    }
    e.what = "renamed the zone \"" + from + "\" \"" + to + "\"" +
             (users.empty() ? "" : ", and in the " + Count(users.size(), "trigger") + " waiting for it: " + List(users));
    return e;
}

Edit Remove(const std::string& zonesText, const std::string& triggersText, const std::string& id) {
    Edit e;
    if (!(e.error = BrokenZone(zonesText, id)).empty()) return e;
    std::string error;
    if (!JsonEdit::Apply(zonesText, {JsonEdit::Change::Remove("zones", id)}, e.zones, error)) {
        e.error = "zones.json: " + error;
        return e;
    }
    const auto users = UsedBy(Blank(triggersText) ? json() : json::parse(triggersText, nullptr, false), id);
    e.what = "took away the zone \"" + id + "\"";
    if (!users.empty())
        e.what += "; " + Count(users.size(), "trigger") + " in triggers.json still wait" + (users.size() == 1 ? "s" : "") +
                  " for it and won't fire now: " + List(users);
    return e;
}

}  // namespace ZoneEditor
