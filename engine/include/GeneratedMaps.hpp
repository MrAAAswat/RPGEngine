#pragma once
// Maps that MapGenerator makes while the game runs. They have no files and are
// not kept, so a save can't put the player back inside one: it puts them
// outside instead (GeneratedMaps::SafePlace).
#include "GameConfig.hpp"

#include <optional>
#include <string>
#include <unordered_map>

namespace GeneratedMaps {

// The name a generated cave's map goes by (a warp to it in connections.txt
// makes one, Map::GetCurrentLevelPath gives it while the player is inside).
inline const std::string CAVE = "GENERATED_CAVE";

// Whether `mapPath` names a generated map rather than a map's files:
// "GENERATED_CAVE", or a path ending in "/GENERATED_CAVE".
bool IsGenerated(const std::string& mapPath);

using Routes = std::unordered_map<std::string, GameConfig::WarpDestination>;

// Where to put a player whose save says they were in the generated map
// `mapPath`: `cameFrom` (the door they went in by) if there is one, else where
// the way out of that map in connections.txt leads (`routes` keyed as
// Map::LoadConnections keys them, "<dir>/GENERATED_CAVE_4_2"; the first key in
// order if there are several), else nothing.
std::optional<GameConfig::WarpDestination> SafePlace(const Routes& routes, const std::string& mapPath,
                                                     const std::optional<GameConfig::WarpDestination>& cameFrom);

}  // namespace GeneratedMaps
