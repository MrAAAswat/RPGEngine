#pragma once
// "Play from here": a play script that starts a new game, sets a moment of the
// story (flags, items), puts the player on a cell and gives them the game (the
// command `play`, PlayScript.hpp). The map viewer writes it and starts the
// game with it (ProcessLauncher). Pure: no SDL, no files.
#include <map>
#include <set>
#include <string>

struct Scene;

struct PlayStart {
    std::string map;
    int x = 0, y = 0;
    std::set<std::string> flags;        // set before the warp
    std::map<std::string, int> items;   // item -> count, given before the warp
};

namespace PlayFromHere {

enum class Ending {
    PLAY,    // `play`: the player has the game
    CHECK,   // expect the place and the moment, and dump: a script for CI (tests/play/from_here.play)
};

// The script, one command per line. The moment and the warp are one `do`, so
// a trigger that the flags start can't stop the warp. Triggers run as in the
// game: those the flags start, and the map's own on arrival (MapEntered).
std::string Script(const PlayStart& start, Ending ending = Ending::PLAY);

// Why the player can't start on that cell of `scene` (the map's preview), or
// "" if they can.
std::string Problem(const PlayStart& start, const Scene& scene);

// "ExamOffice_8_7.play".
std::string FileName(const PlayStart& start);

}  // namespace PlayFromHere
