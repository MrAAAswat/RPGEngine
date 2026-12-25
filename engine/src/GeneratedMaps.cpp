#include "GeneratedMaps.hpp"

namespace GeneratedMaps {

namespace {
bool EndsWithName(const std::string& path, const std::string& name) {
    if (path == name) return true;
    return path.size() > name.size() && path.compare(path.size() - name.size(), name.size(), name) == 0 &&
           (path[path.size() - name.size() - 1] == '/' || path[path.size() - name.size() - 1] == '\\');
}

// "<dir>/GENERATED_CAVE_4_2" -> "<dir>/GENERATED_CAVE"; "" if it doesn't end in _X_Y.
std::string MapOfDoorKey(const std::string& key) {
    size_t end = key.size();
    for (int part = 0; part < 2; ++part) {
        const size_t underscore = key.rfind('_', end - 1);
        if (underscore == std::string::npos || underscore + 1 == end) return "";
        for (size_t i = underscore + 1; i < end; ++i)
            if (key[i] < '0' || key[i] > '9') return "";
        end = underscore;
        if (end == 0) return "";
    }
    return key.substr(0, end);
}
}  // namespace

bool IsGenerated(const std::string& mapPath) { return EndsWithName(mapPath, CAVE); }

std::optional<GameConfig::WarpDestination> SafePlace(const Routes& routes, const std::string& mapPath,
                                                     const std::optional<GameConfig::WarpDestination>& cameFrom) {
    if (cameFrom) return cameFrom;
    // The generated map's own name: "GENERATED_CAVE" whatever folder the save named.
    const size_t slash = mapPath.find_last_of("/\\");
    const std::string name = slash == std::string::npos ? mapPath : mapPath.substr(slash + 1);
    const std::string* best = nullptr;
    for (const auto& [key, dest] : routes) {
        const std::string from = MapOfDoorKey(key);
        // Only routes from connections.txt, which name a folder; the door back
        // that entering the map adds names none and is gone with it.
        if (from == name || !EndsWithName(from, name)) continue;
        if (IsGenerated(dest.levelPath)) continue;   // it must lead to a real map
        if (!best || key < *best) best = &key;
    }
    if (!best) return std::nullopt;
    return routes.at(*best);
}

}  // namespace GeneratedMaps
