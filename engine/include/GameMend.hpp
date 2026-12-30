#pragma once
// Making a game's data/game.json work again, from what is left of it and its maps. No SDL.
#include "GameDefinition.hpp"

#include <string>

namespace GameMend {

// Where a new game could start: `wanted` if the player can stand there, else the free cell nearest the
// middle of its map, else of the first map that has one. An empty map's name if there is none.
StartPosition Place(const std::string& resources, const StartPosition& wanted);

// Writes a game.json with everything of the old one that can be used, the folder's name if the title
// can't, and `newSaves` if the saves' name can't. The old file is first copied to mapview/backup/.
// "" when done, else why not (nothing is changed then).
std::string Mend(const std::string& folder, const std::string& newSaves);

// The same file with another name for its saves: for a game that was copied.
std::string OwnSaves(const std::string& folder, const std::string& newSaves);

}  // namespace GameMend
