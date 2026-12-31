#pragma once
// Resources/data/game.json: what a game made without C++ says about itself.
//   { "title": "The Old Library", "saves": "the-old-library-3f9a",
//     "start": { "map": "Room1", "x": 2, "y": 3 }, "bag": true, "money": false }
// The Studio makes it, DataGame (games/data) is the game it describes. No SDL.
#include "GameDefinition.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

struct GameFile {
    std::string title;
    std::string saves;           // the name of the folder for its saves; never changes when the title does
    StartPosition start;         // of a new game
    bool bag = true, money = true;   // whether the start menu shows them
    float playerOffsetY = -9.0f;     // GameDefinition::PlayerOffsetY

    // Problems go to `errors` ("game.json: title: is missing"); the rest is read all the same.
    static GameFile Parse(const nlohmann::json& file, std::vector<std::string>& errors);
    // <resources>/data/game.json. (Never from the folder assets-from.txt names.)
    static GameFile Load(const std::string& resources, std::vector<std::string>& errors);
    static std::string PathIn(const std::string& resources);
    static bool Exists(const std::string& resources);
    // 1 to 60 of a-z, 0-9 and '-': a folder's name on every system.
    static bool SavesOk(const std::string& saves);
    static nlohmann::json Schema();
};
