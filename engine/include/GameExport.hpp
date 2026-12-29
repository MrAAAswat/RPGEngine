#pragma once
// Export: a folder that holds a game made without C++ and everything it needs,
// to give to somebody: the player named after the game, Resources/, the shaders,
// the licences and READ ME.txt. Nothing outside the new folder is written. No SDL.
#include "GameFile.hpp"

#include <string>
#include <vector>

namespace GameExport {

struct From {
    std::string resources;   // the game's
    std::string program;     // the player, beside the Studio
    std::string shaders;     // a folder
    std::string licences;    // a folder: the texts of what is linked into the player
};
struct Result {
    std::string folder;               // what was made; "" if nothing was
    std::string error;                // why not
    std::vector<std::string> notes;   // what to know about it all the same
};

// Makes <into>/<FileNames::For(title)>, or "... 2", "... 3" if that is taken: nothing is ever
// replaced. It is built under another name first, so a failure leaves nothing behind.
// Refused if `into` is in the game's own folder. A link that leads out of the game's folder isn't followed.
Result Export(const From& from, const GameFile& game, const std::string& into);

// Why a game can't be exported to `into`, or "": it is in the game's own folder, there is no such
// drive, a file or a broken link is in the way. Writes nothing; Export asks it too.
std::string WhyNotInto(const std::string& resources, const std::string& into);

// What the game would load from the folder its assets-from.txt names, because its own folder doesn't
// have it: relative paths, sorted. Names must match letter for letter, as on Linux.
std::vector<std::string> UsedFrom(const std::string& resources);

}  // namespace GameExport
