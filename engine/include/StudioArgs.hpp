#pragma once
// The Studio's command line: --game FOLDER with any option of today. The Studio
// then works in the game's folder, so every path is made absolute first, from
// the folder the caller is in. No SDL.
#include <string>
#include <vector>

namespace StudioArgs {

struct Call {
    std::string game;                // the folder after --game, absolute; "" without it
    std::vector<std::string> args;   // the rest (without the program's name), its paths absolute
    std::string error;
};
// `args` without the program's name; `caller`: the folder relative paths start from.
// A --script without --out gets <caller>/playtest/<script's name>.
Call Read(const std::vector<std::string>& args, const std::string& caller);

// The Resources folder of `folder`, which is a game's folder or its Resources.
// "" and why not in `error` if it holds no game.json.
std::string ResourcesOf(const std::string& folder, std::string& error);

}  // namespace StudioArgs
