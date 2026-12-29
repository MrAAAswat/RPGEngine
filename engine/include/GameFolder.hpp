#pragma once
// Making a new game: a copy of the starter (games/starter, `starter/` beside the
// Studio) with a title and a saves folder of its own. A game's folder holds
// Resources/; the editor adds mapview/. No window.
#include <string>

namespace GameFolder {

// The name of a new game's folder for saves: its title in a-z, 0-9 and '-', then four characters
// from `random`, so that two games with one title don't share their saves. GameFile::SavesOk holds.
std::string NewSaves(const std::string& title, unsigned random);

// Why New would refuse to make a game called `title` in `folder` (absolute): a sentence, or "".
std::string Problem(const std::string& folder, const std::string& title);

// Makes the game: `folder` (made, or there and empty) gets a copy of `starter`'s Resources. "" when it
// is made; otherwise why not, and nothing is left behind.
std::string New(const std::string& starter, const std::string& folder, const std::string& title, unsigned random);

// Where new games are proposed: "RPGEngine Games" in the user's documents. It may not exist yet.
std::string Documents();

}  // namespace GameFolder
