#pragma once
// Zones (Resources/data/zones.json): named areas of a map. Walking into one is
// the event ZoneEntered{zone, map}, for triggers.json.
//
//   { "zones": [ { "id": "back_corner", "map": "Class12F", "x": 0, "y": 1, "w": 3, "h": 3 } ] }
//
// x, y is the top left cell; w and h are in cells, 1 if left out. Zones may overlap.
#include "GameContext.hpp"

#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

struct Zone {
    std::string id, map;
    int x = 0, y = 0, w = 1, h = 1;
    bool Contains(int cx, int cy) const { return cx >= x && cy >= y && cx < x + w && cy < y + h; }
};

class Zones {
public:
    // Broken zones are left out; problems go to `errors` ("zones.json: zone \"x\": ...").
    void Define(const nlohmann::json& file, std::vector<std::string>& errors);
    const std::vector<Zone>& All() const { return m_Zones; }

    // The player stands on this cell: one event for each zone they weren't in before.
    std::vector<GameEvent> Enter(const std::string& map, int x, int y);
    // The player was already here (a loaded game): no events.
    void Place(const std::string& map, int x, int y) { Enter(map, x, y); }
    void Leave() { m_Inside.clear(); }

private:
    std::vector<Zone> m_Zones;
    std::set<std::string> m_Inside;   // zone ids
};
