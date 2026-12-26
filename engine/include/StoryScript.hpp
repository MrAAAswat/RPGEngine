#pragma once
// Play scripts that reach a moment of the story: from a new game, the way the
// story search found to a situation (StorySearch::Way), done as a player does
// it: going to a map, talking to someone and picking their answers, being
// seen, picking something up, examining a prop, standing in a zone. The
// story panel's "Play this situation" plays one (ending in `play`);
// --story-scripts writes one for each situation with checks of everything the
// search says the game then holds, which CI runs ("story parity": the game
// and the search agree).
//
// The script goes to a map with a warp, onto a cell no NPC who sees is
// watching and no zone covers (a door's landing first), and talks with
// `talk` (no walking up). So it doesn't prove that a place can be reached on
// foot, as its opening comment says (MapChecks::ReachErrors looks for walls).
// Where the search found no way (a situation reached
// only by playing a screen, such as an accusation), there is no script.
#include "StorySearch.hpp"

#include <iosfwd>
#include <map>
#include <string>

struct ParsedArgs;

namespace StoryScript {

enum class Ending {
    PLAY,    // `play`: the player has the game once the situation is reached
    CHECK,   // expect what the search says the game then holds, and dump: for CI
};

// The script for `way` to `situation` (its title: `title`) in the game called
// `game`, whose Resources folder is `root` (its maps say where to stand).
// "" with `error` set if a place to stand can't be found.
std::string Write(const std::string& root, const std::string& game, const std::string& situation, const std::string& title,
                  const StorySearch::Way& way, Ending ending, std::string& error);

// "seal_explained.play"
std::string FileName(const std::string& situation);

// The story search on the game in ResourcePaths::Root() (items.json loaded),
// and a script for each situation it found a way to.
struct Written {
    std::map<std::string, std::string> scripts;   // situation -> script
    std::map<std::string, std::string> missing;   // situation -> why there is none
    size_t states = 0;                            // the search's
    double seconds = 0;
};
Written ForGame(Ending ending);

// --story-script SITUATION [--out FILE] [--play] and --story-scripts DIR [--play].
int Command(const ParsedArgs& args, std::ostream& out);

}  // namespace StoryScript
