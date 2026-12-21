#include "Zones.hpp"

#include <algorithm>

using json = nlohmann::json;

void Zones::Define(const json& file, std::vector<std::string>& errors) {
    m_Zones.clear();
    m_Inside.clear();
    if (!file.is_object() || !file.contains("zones") || !file["zones"].is_array()) {
        errors.push_back("zones.json: missing the top-level \"zones\" array");
        return;
    }
    for (size_t i = 0; i < file["zones"].size(); ++i) {
        const json& z = file["zones"][i];
        std::string where = "zones.json: zones[" + std::to_string(i) + "]";
        auto text = [&](const char* key) { return z.is_object() && z.contains(key) && z[key].is_string() ? z[key].get<std::string>() : ""; };
        Zone zone;
        zone.id = text("id");
        zone.map = text("map");
        if (zone.id.empty()) {
            errors.push_back(where + ": needs \"id\"");
            continue;
        }
        where = "zones.json: zone \"" + zone.id + "\"";
        std::string problem;
        if (zone.map.empty()) problem = "needs \"map\"";
        const struct { const char* key; int* to; bool needed; int least; } numbers[] = {
            {"x", &zone.x, true, 0}, {"y", &zone.y, true, 0}, {"w", &zone.w, false, 1}, {"h", &zone.h, false, 1}};
        for (const auto& n : numbers) {
            if (!problem.empty() || (!z.contains(n.key) && !n.needed)) continue;
            if (!z.contains(n.key)) problem = std::string("needs \"") + n.key + "\"";
            else if (!z[n.key].is_number_integer() || z[n.key].get<int>() < n.least)
                problem = std::string(n.key) + ": expected a whole number from " + std::to_string(n.least);
            else *n.to = z[n.key].get<int>();
        }
        if (problem.empty() && std::any_of(m_Zones.begin(), m_Zones.end(), [&](const Zone& other) { return other.id == zone.id; }))
            problem = "the id is used twice";
        if (problem.empty()) m_Zones.push_back(std::move(zone));
        else errors.push_back(where + ": " + problem);
    }
}

std::vector<GameEvent> Zones::Enter(const std::string& map, int x, int y) {
    std::vector<GameEvent> events;
    std::set<std::string> now;
    for (const auto& zone : m_Zones) {
        if (zone.map != map || !zone.Contains(x, y)) continue;
        now.insert(zone.id);
        if (!m_Inside.count(zone.id)) events.push_back({"ZoneEntered", {{"zone", zone.id}, {"map", map}}});
    }
    m_Inside = std::move(now);
    return events;
}
