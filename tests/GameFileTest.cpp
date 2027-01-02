// game.json: what a game made without C++ says about itself.
#include "GameFile.hpp"
#include "TestHelpers.hpp"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using nlohmann::json;
using Texts = std::vector<std::string>;

namespace {
json Good() {
    return json::parse(R"({ "title": "The Old Library", "saves": "the-old-library-3f9a",
                            "start": { "map": "Room1", "x": 2, "y": 3 }, "bag": false, "money": false })");
}
Texts Errors(const json& file) {
    Texts errors;
    GameFile::Parse(file, errors);
    return errors;
}
Texts With(const char* pointer, const json& value) {
    json file = Good();
    file[json::json_pointer(pointer)] = value;
    return Errors(file);
}
Texts Without(const char* key) {
    json file = Good();
    file.erase(key);
    return Errors(file);
}
}  // namespace

TEST(GameFileTest, ReadsWhatItSays) {
    Texts errors;
    const GameFile game = GameFile::Parse(Good(), errors);
    EXPECT_EQ(errors, Texts{});
    EXPECT_EQ(game.title, "The Old Library");
    EXPECT_EQ(game.saves, "the-old-library-3f9a");
    EXPECT_EQ(game.start.map, "Room1");
    EXPECT_EQ(game.start.x, 2);
    EXPECT_EQ(game.start.y, 3);
    EXPECT_FALSE(game.bag);
    EXPECT_FALSE(game.money);
}

TEST(GameFileTest, TheBagAndTheMoneyMayBeLeftOut) {
    json file = Good();
    file.erase("bag");
    file.erase("money");
    Texts errors;
    const GameFile game = GameFile::Parse(file, errors);
    EXPECT_EQ(errors, Texts{});
    EXPECT_TRUE(game.bag);
    EXPECT_TRUE(game.money);
    EXPECT_EQ(game.playerOffsetY, -9.0f);
    file["playerOffsetY"] = 0;
    EXPECT_EQ(GameFile::Parse(file, errors).playerOffsetY, 0.0f);
    EXPECT_EQ(With("/playerOffsetY", "high").size(), 1u);
}

TEST(GameFileTest, WhatIsMissingIsNamed) {
    EXPECT_EQ(Without("title"), Texts{"game.json: title: is missing"});
    EXPECT_EQ(Without("saves"), Texts{"game.json: saves: is missing"});
    EXPECT_EQ(Without("start"), Texts{"game.json: start: is missing"});
    EXPECT_EQ(With("/start", json::object()),
              (Texts{"game.json: start.map: is missing", "game.json: start.x: is missing", "game.json: start.y: is missing"}));
    EXPECT_EQ(Errors(json::array()), Texts{"game.json: must be an object"});
    EXPECT_EQ(Errors(nullptr), Texts{"game.json: must be an object"});
}

TEST(GameFileTest, AWrongValueIsNamedOnce) {
    EXPECT_EQ(With("/title", 5), Texts{"game.json: title: must be text"});
    EXPECT_EQ(With("/title", "  "), Texts{"game.json: title: is empty"});
    EXPECT_EQ(With("/saves", 5), Texts{"game.json: saves: must be text"});
    EXPECT_EQ(With("/start", "Room1"), Texts{"game.json: start: must be an object"});
    EXPECT_EQ(With("/start/map", 1), Texts{"game.json: start.map: must be text"});
    EXPECT_EQ(With("/start/x", 1.5), Texts{"game.json: start.x: must be a whole number"});
    EXPECT_EQ(With("/start/y", nullptr), Texts{"game.json: start.y: must be a whole number"});
    EXPECT_EQ(With("/bag", "yes"), Texts{"game.json: bag: must be true or false"});
    EXPECT_EQ(With("/money", 1), Texts{"game.json: money: must be true or false"});
}

TEST(GameFileTest, TheSavesFolderIsAPlainName) {
    for (const char* good : {"a", "the-old-library-3f9a", "7"}) EXPECT_TRUE(GameFile::SavesOk(good)) << good;
    for (const char* bad : {"", "..", "../x", "a/b", "a\\b", "C:", "Aa", "a b", "a.b", "é"}) EXPECT_FALSE(GameFile::SavesOk(bad)) << bad;
    EXPECT_TRUE(GameFile::SavesOk(std::string(60, 'a')));
    EXPECT_FALSE(GameFile::SavesOk(std::string(61, 'a')));
    EXPECT_EQ(With("/saves", "../x"), Texts{"game.json: saves: \"../x\" must be 1 to 60 letters a-z, digits and -"});
}

TEST(GameFileTest, LoadsAFoldersFile) {
    const fs::path dir = fs::temp_directory_path() / fs::u8path("game_file_中文");
    fs::create_directories(dir / "data");
    const std::string root = dir.generic_u8string();
    Texts errors;
    EXPECT_FALSE(GameFile::Exists(root));
    GameFile::Load(root, errors);
    EXPECT_EQ(errors, Texts{"game.json: missing"});
    std::ofstream(dir / "data" / "game.json") << Good().dump();
    errors.clear();
    EXPECT_TRUE(GameFile::Exists(root));
    EXPECT_EQ(GameFile::Load(root, errors).title, "The Old Library");
    EXPECT_EQ(errors, Texts{});
    std::ofstream(dir / "data" / "game.json") << "{ \"title\": ";
    GameFile::Load(root, errors);
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].rfind("game.json: not valid JSON: ", 0), 0u) << errors[0];
    fs::remove_all(dir);
}
