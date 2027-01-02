#include "GameFile.hpp"

#include "Fields.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
constexpr size_t LONGEST_SAVES = 60;
}

bool GameFile::SavesOk(const std::string& saves) {
    return !saves.empty() && saves.size() <= LONGEST_SAVES && std::all_of(saves.begin(), saves.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

GameFile GameFile::Parse(const nlohmann::json& file, std::vector<std::string>& errors) {
    GameFile game;
    if (!file.is_object()) {
        errors.push_back("game.json: must be an object");
        return game;
    }
    const Fields fields(file, "game.json", errors);
    const auto needed = [&](const Fields<nlohmann::json>& from, const char* key) {
        if (!from.Has(key)) from.Error(key, "is missing");
        return from.Has(key);
    };
    if (needed(fields, "title")) {
        const size_t before = errors.size();
        game.title = fields.Text("title", "");
        if (errors.size() == before && game.title.find_first_not_of(" \t\r\n") == std::string::npos)
            fields.Error("title", "is empty");
    }
    if (needed(fields, "saves")) {
        const size_t before = errors.size();
        const std::string saves = fields.Text("saves", "");
        if (SavesOk(saves)) game.saves = saves;
        else if (errors.size() == before)
            fields.Error("saves", "\"" + saves + "\" must be 1 to " + std::to_string(LONGEST_SAVES) + " letters a-z, digits and -");
    }
    if (needed(fields, "start")) {
        const size_t before = errors.size();
        const Fields start = fields.Object("start");
        if (errors.size() == before) {
            if (needed(start, "map")) game.start.map = start.Text("map", "");
            if (needed(start, "x")) game.start.x = start.Whole("x", 0);
            if (needed(start, "y")) game.start.y = start.Whole("y", 0);
        }
    }
    game.bag = fields.Bool("bag", true);
    game.money = fields.Bool("money", true);
    game.playerOffsetY = fields.Number("playerOffsetY", game.playerOffsetY);
    return game;
}

std::string GameFile::PathIn(const std::string& resources) { return resources + "/data/game.json"; }

bool GameFile::Exists(const std::string& resources) {
    std::error_code ec;
    return fs::is_regular_file(fs::u8path(PathIn(resources)), ec);
}

GameFile GameFile::Load(const std::string& resources, std::vector<std::string>& errors) {
    if (!Exists(resources)) {
        errors.push_back("game.json: missing");
        return {};
    }
    std::ifstream file(fs::u8path(PathIn(resources)));
    if (!file) {
        errors.push_back("game.json: can't be read");
        return {};
    }
    try {
        return Parse(nlohmann::json::parse(file), errors);
    } catch (const nlohmann::json::exception& e) {
        errors.push_back(std::string("game.json: not valid JSON: ") + e.what());
        return {};
    }
}

nlohmann::json GameFile::Schema() {
    using nlohmann::json;
    const auto text = [](const char* about) { return json{{"type", "string"}, {"minLength", 1}, {"description", about}}; };
    const auto flag = [](const char* about) { return json{{"type", "boolean"}, {"description", about}}; };
    json saves = text("The name of the folder for its saves. Made once; it stays when the title changes, or old saves are lost.");
    saves["pattern"] = "^[a-z0-9-]{1," + std::to_string(LONGEST_SAVES) + "}$";
    const json cell = {{"type", "integer"}, {"minimum", 0}};
    return {{"$schema", "http://json-schema.org/draft-07/schema#"},
            {"title", "RPGEngine game.json"},
            {"type", "object"},
            {"required", {"title", "saves", "start"}},
            {"additionalProperties", false},
            {"properties",
             {{"$schema", {{"type", "string"}}},
              {"title", text("The game's name, on its title page and window.")},
              {"saves", saves},
              {"start",
               {{"type", "object"},
                {"description", "Where a new game begins."},
                {"required", {"map", "x", "y"}},
                {"additionalProperties", false},
                {"properties", {{"map", text("A map of maps/.")}, {"x", cell}, {"y", cell}}}}},
              {"bag", flag("Whether the start menu has a bag (true if left out).")},
              {"money", flag("Whether the start menu shows money (true if left out).")},
              {"playerOffsetY",
               {{"type", "number"},
                {"description", "How high the player is drawn, as visualOffsetY in npcs.json (-9 if left out). 0: the feet of a "
                                "picture 24 pixels high are 2 pixels above their cell's lower edge."}}}}}};
}
