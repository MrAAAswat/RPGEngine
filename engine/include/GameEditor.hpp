#pragma once
// Changes to data/game.json, for the map editor: where a new game starts, the
// game's title and what its start menu shows. Pure: from the file's text to its
// new text, through JsonEdit, so every byte that isn't changed stays.
#include "GameFile.hpp"

#include <optional>
#include <string>
#include <vector>

namespace GameEditor {

struct Result {
    std::string text;    // the file's new text; as it was if it says so already
    std::string error;   // "" if it could be done
};

Result WithStart(const std::string& text, const StartPosition& start);
// Refused if nothing but spaces; those around it are left out.
Result WithTitle(const std::string& text, const std::string& title);
// A field that isn't written and would say what it says anyway stays out.
Result WithMenu(const std::string& text, bool bag, bool money);

// What a person changed of the title and the menu; the rest stays as the file says by then.
struct Change {
    std::optional<std::string> title;
    std::optional<bool> bag, money;
};
// A bag or money that isn't true or false is written as what the game takes it for (true).
Result WithChange(const std::string& text, const Change& change);
// "the game is called \"Two Rooms\", the start menu has no bag"; "" for no change.
std::string InWords(const Change& change);

// "" if game.json's text can be changed: it is JSON, and an object.
std::string WhyBroken(const std::string& text);
// Why a game can't be called this; "" if it can.
std::string TitleProblem(const std::string& title);

// The map the editor opens when none was asked for: the one a new game starts
// on, else the first by name; "" if there is none. `maps` sorted, as MapNames.
std::string MapToOpen(const StartPosition& start, const std::vector<std::string>& maps);

}  // namespace GameEditor
