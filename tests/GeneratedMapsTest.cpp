#include "GeneratedMaps.hpp"
#include "MapGenerator.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"

#include <gtest/gtest.h>

#include <fstream>
#include <sstream>

namespace {
const std::string DIR = "/res/maps/";
}

TEST(GeneratedMapsTest, KnowsGeneratedMapsByName) {
    EXPECT_TRUE(GeneratedMaps::IsGenerated("GENERATED_CAVE"));
    EXPECT_TRUE(GeneratedMaps::IsGenerated(DIR + "GENERATED_CAVE"));
    EXPECT_TRUE(GeneratedMaps::IsGenerated("C:\\res\\maps\\GENERATED_CAVE"));
    EXPECT_FALSE(GeneratedMaps::IsGenerated(DIR + "level"));
    EXPECT_FALSE(GeneratedMaps::IsGenerated(DIR + "MY_GENERATED_CAVE"));
    EXPECT_FALSE(GeneratedMaps::IsGenerated(""));
}

TEST(GeneratedMapsTest, TheDoorThePlayerCameInByComesFirst) {
    GeneratedMaps::Routes routes{{DIR + "GENERATED_CAVE_4_2", {DIR + "level", 51, 14}}};
    const auto place = GeneratedMaps::SafePlace(routes, "GENERATED_CAVE", GameConfig::WarpDestination{DIR + "level", 49, 13});
    ASSERT_TRUE(place);
    EXPECT_EQ(place->levelPath, DIR + "level");
    EXPECT_EQ(place->spawnX, 49);
    EXPECT_EQ(place->spawnY, 13);
}

TEST(GeneratedMapsTest, OtherwiseTheWayOutInConnectionsTxt) {
    // An old save: only "mapPath": "GENERATED_CAVE", nothing about the door.
    GeneratedMaps::Routes routes{
        {DIR + "level_49_13", {DIR + "GENERATED_CAVE", 4, 2}},   // the way in
        {"GENERATED_CAVE_7_9", {DIR + "NTUT", 1, 1}},            // a door back from an earlier visit: not trusted
        {DIR + "GENERATED_CAVE_4_2", {DIR + "level", 51, 14}},   // the way out
    };
    const auto place = GeneratedMaps::SafePlace(routes, "GENERATED_CAVE", std::nullopt);
    ASSERT_TRUE(place);
    EXPECT_EQ(place->levelPath, DIR + "level");
    EXPECT_EQ(place->spawnX, 51);
    EXPECT_EQ(place->spawnY, 14);
}

TEST(GeneratedMapsTest, SeveralWaysOutGiveTheSameOneEveryTime) {
    GeneratedMaps::Routes routes{
        {DIR + "GENERATED_CAVE_9_9", {DIR + "b", 2, 2}},
        {DIR + "GENERATED_CAVE_4_2", {DIR + "a", 1, 1}},
    };
    const auto place = GeneratedMaps::SafePlace(routes, "GENERATED_CAVE", std::nullopt);
    ASSERT_TRUE(place);
    EXPECT_EQ(place->levelPath, DIR + "a");
}

TEST(GeneratedMapsTest, NoWayOutGivesNothing) {
    GeneratedMaps::Routes routes{
        {DIR + "level_49_13", {DIR + "GENERATED_CAVE", 4, 2}},
        {DIR + "GENERATED_CAVE_4_2", {DIR + "GENERATED_CAVE", 1, 1}},   // leads to another generated map
    };
    EXPECT_FALSE(GeneratedMaps::SafePlace(routes, "GENERATED_CAVE", std::nullopt));
    EXPECT_FALSE(GeneratedMaps::SafePlace({}, "GENERATED_CAVE", std::nullopt));
}

TEST(GeneratedMapsTest, TheRealConnectionsHaveAWayOutOfTheCave) {
    InitDatabasesOnce();
    GeneratedMaps::Routes routes;
    std::ifstream file(ResourcePath("/maps/connections.txt"));
    ASSERT_TRUE(file.is_open());
    std::string line, from, arrow, to;
    int fx, fy, tx, ty;
    while (std::getline(file, line)) {
        std::istringstream ss(line);
        if (ss >> from >> fx >> fy >> arrow >> to >> tx >> ty)
            routes[DIR + from + "_" + std::to_string(fx) + "_" + std::to_string(fy)] = {DIR + to, tx, ty};
    }
    const auto place = GeneratedMaps::SafePlace(routes, "GENERATED_CAVE", std::nullopt);
    ASSERT_TRUE(place) << "connections.txt needs a line GENERATED_CAVE X Y -> MAP X Y for saves made in the cave";
    EXPECT_FALSE(GeneratedMaps::IsGenerated(place->levelPath));
}

TEST(GeneratedMapsTest, TheSameSeedMakesTheSameCave) {
    InitDatabasesOnce();
    const GeneratedMap a = MapGenerator::GenerateCave(40, 40, 12345);
    const GeneratedMap b = MapGenerator::GenerateCave(40, 40, 12345);
    EXPECT_EQ(a.seed, 12345);
    EXPECT_EQ(a.ground, b.ground);
    EXPECT_EQ(a.props, b.props);
    EXPECT_EQ(a.spawnX, b.spawnX);
    EXPECT_EQ(a.spawnY, b.spawnY);
}
