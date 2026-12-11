// Cross-checks the JSON and map files in Resources/ against each other. Names
// that don't resolve are skipped with a warning at load, so the game would
// still run; these tests catch them before that.
#include "ActionRegistry.hpp"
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

TEST_F(DataConsistencyTest, EveryNpcActionIsRegistered) {
    RecordingScreen screen;
    ActionRegistry registry;
    RegisterEngineActions(registry, screen);
    for (const auto& error : CheckNpcActions(s_Npcs, registry)) ADD_FAILURE() << error;
}

TEST_F(DataConsistencyTest, NpcActionDataIsValid) {
    for (const auto& npc : s_Npcs["npcs"]) {
        const std::string action = npc.value("action", "");
        const std::string data = npc.value("actionData", "");
        const std::string where = "npcs.json: NPC " + npc.value("id", json()).dump() + ": ";
        if (action == "WARP") {
            EXPECT_TRUE(ParseWarp(data).has_value()) << where << "bad WARP target \"" << data << '"';
        }
        if (action == "GIVE_ITEM" || action == "CHECK_ITEM") {
            EXPECT_TRUE(s_ItemNames.count(data))
                << where << action << " of unknown item \"" << data << '"';
        }
        if (npc.contains("itemCategory")) {
            const std::string category = npc.value("itemCategory", "");
            EXPECT_TRUE(category == "GENERAL" || category == "KEY_ITEMS")
                << where << "itemCategory \"" << category << "\" (GENERAL or KEY_ITEMS)";
        }
        if (action == "SET_FLAG") {
            EXPECT_FALSE(npc.value("flagOnInteract", "").empty())
                << where << "SET_FLAG without flagOnInteract";
        }
        if (npc.contains("shopItems")) {
            for (const auto& item : npc["shopItems"])
                EXPECT_TRUE(s_ItemNames.count(item.value("itemName", "")))
                    << where << "sells unknown item " << item.value("itemName", "");
        }
    }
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
