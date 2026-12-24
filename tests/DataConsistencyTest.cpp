// Cross-checks the JSON and map files in Resources/ against each other. Names
// that don't resolve are skipped with a warning at load, so the game would
// still run; these tests catch them before that.
#include "ContentTools.hpp"
#include "MapGrid.hpp"
#include "NpcRules.hpp"
#include "Rules.hpp"
#include "Triggers.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <string>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace {

json LoadJson(const std::string& relativePath) {
    std::ifstream f(ResourcePaths::Root() + "/" + relativePath);
    EXPECT_TRUE(f.is_open()) << relativePath;
    if (!f.is_open()) return json::object();
    return json::parse(f);   // a parse error fails the test with the message
}

std::set<int> Ids(const json& file, const char* list) {
    std::set<int> ids;
    for (const auto& entry : file[list]) ids.insert(entry["id"].get<int>());
    return ids;
}

class DataConsistencyTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        s_Npcs  = LoadJson("data/npcs.json");
        s_Items = LoadJson("data/items.json");
        s_ItemNames.clear();
        for (const auto& item : s_Items["items"])
            s_ItemNames.insert(item["name"].get<std::string>());
    }
    static json s_Npcs;
    static json s_Items;
    static std::set<std::string> s_ItemNames;
};
json DataConsistencyTest::s_Npcs;
json DataConsistencyTest::s_Items;
std::set<std::string> DataConsistencyTest::s_ItemNames;

}  // namespace

// The game's rules, as --check has them (App registers the same).
struct ItemsLoaded {
    ItemsLoaded() { InitDatabasesOnce(); }
};
struct GameRules {
    ItemsLoaded items;   // first: rules check items against items.json
    ContentTools::GameRuleSet set;
    const Rules& rules = set.Get();
};

TEST_F(DataConsistencyTest, NpcRulesAreValid) {
    GameRules game;
    for (const auto& error : CheckNpcs(s_Npcs, game.rules)) ADD_FAILURE() << error;
}

TEST_F(DataConsistencyTest, TriggersAreValid) {
    GameRules game;
    Triggers triggers;
    std::vector<std::string> errors;
    triggers.Define(LoadJson("data/triggers.json"), game.rules, errors);
    for (const auto& error : errors) ADD_FAILURE() << error;
}

TEST_F(DataConsistencyTest, DialoguesAndTheGamesOwnFilesAreValid) {
    GameRules game;
    for (const auto& error : game.set.Errors()) ADD_FAILURE() << error;
}

// story.json parses with the game's rules (its errors are the set's), and the
// triggers' event fields name situations, clues and dialogues that exist.
TEST_F(DataConsistencyTest, StoryIsValid) {
    GameRules game;
    const Story& story = game.set.Outline();
    EXPECT_GE(story.Situations().size(), 14u);
    ASSERT_NE(story.FindQuest("the_finals"), nullptr);
    EXPECT_TRUE(story.FindQuest("the_finals")->main);
    for (const auto& s : story.Situations()) {
        EXPECT_NE(story.FindQuest(s.quest), nullptr) << s.id << ": every situation of The Finals has a quest";
        EXPECT_FALSE(s.title.empty()) << s.id;
    }
    Triggers triggers;
    std::vector<std::string> errors;
    triggers.Define(LoadJson("data/triggers.json"), game.rules, errors);
    for (const auto& error : ContentTools::CheckTriggerNames(triggers.All(), game.rules)) ADD_FAILURE() << error;
}

TEST_F(DataConsistencyTest, ItemCategoriesAreKnown) {
    for (const auto& item : s_Items["items"]) {
        const std::string category = item.value("category", "GENERAL");
        EXPECT_TRUE(category == "GENERAL" || category == "KEY_ITEMS")
            << "items.json: " << item.value("name", "?") << ": category \"" << category << '"';
    }
}

TEST_F(DataConsistencyTest, IdsAreUniqueAcrossPropsNpcsAndItems) {
    // A map's props layer holds prop, NPC and item IDs in one number space.
    const json props = LoadJson("data/props.json");
    std::set<int> seen;
    const std::pair<const json*, const char*> lists[] = {
        {&props, "props"}, {&s_Npcs, "npcs"}, {&s_Items, "items"}};
    for (const auto& [file, list] : lists) {
        for (int id : Ids(*file, list))
            EXPECT_TRUE(seen.insert(id).second) << "ID " << id << " is used twice (" << list << ")";
    }
}

// Both layers of a map are the same rectangle, so every ground cell has a props
// cell (StartLab, FirstRoute and others once didn't, and Map read past the end).
TEST_F(DataConsistencyTest, MapLayersAreTheSameRectangle) {
    int maps = 0;
    for (const auto& entry : fs::directory_iterator(fs::u8path(ResourcePaths::Root() + "/maps"))) {
        const std::string file = entry.path().filename().u8string();
        if (file.size() < 11 || file.compare(file.size() - 11, 11, "_ground.csv") != 0) continue;
        ++maps;
        const std::string name = file.substr(0, file.size() - 11);
        const std::string dir = ResourcePaths::Root() + "/maps/";
        std::vector<MapGrid::CsvProblem> problems;   // cells that aren't numbers
        const MapLayer ground = MapGrid::LoadCsvChecked(dir + name + "_ground.csv", problems);
        const MapLayer props = MapGrid::LoadCsvChecked(dir + name + "_props.csv", problems);
        EXPECT_TRUE(problems.empty()) << name << ": " << problems.size() << " cells aren't numbers";
        EXPECT_FALSE(ground.empty()) << name << "_ground.csv is empty";
        if (const auto e = MapGrid::CheckRectangular(ground); !e.empty()) ADD_FAILURE() << name << "_ground.csv: " << e;
        if (const auto e = MapGrid::CheckRectangular(props); !e.empty()) ADD_FAILURE() << name << "_props.csv: " << e;
        if (ground.empty() || props.empty()) continue;
        EXPECT_EQ(props.size(), ground.size()) << name << ": the layers have different numbers of rows";
        EXPECT_EQ(props[0].size(), ground[0].size()) << name << ": the layers have different widths";
    }
    EXPECT_GT(maps, 0);
}

TEST_F(DataConsistencyTest, MapPropsLayersOnlyUseKnownIds) {
    const json props = LoadJson("data/props.json");
    std::set<int> known;
    const std::pair<const json*, const char*> lists[] = {
        {&props, "props"}, {&s_Npcs, "npcs"}, {&s_Items, "items"}};
    for (const auto& [file, list] : lists)
        for (int id : Ids(*file, list)) known.insert(id);

    int maps = 0;
    for (const auto& entry : fs::directory_iterator(fs::u8path(ResourcePaths::Root() + "/maps"))) {
        const std::string name = entry.path().filename().u8string();
        if (name.size() < 10 || name.compare(name.size() - 10, 10, "_props.csv") != 0) continue;
        ++maps;
        std::ifstream f(entry.path());
        std::string line;
        for (int row = 0; std::getline(f, line); ++row) {
            std::stringstream cells(line);
            std::string cell;
            for (int col = 0; std::getline(cells, cell, ','); ++col) {
                const int id = std::atoi(cell.c_str());
                if (id > 0) {
                    EXPECT_TRUE(known.count(id))
                        << name << " row " << row << " col " << col << ": unknown ID " << id;
                }
            }
        }
    }
    EXPECT_GT(maps, 0);
}
