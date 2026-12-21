// zones.json: reading it, walking in and out, and how the map tools see it.
#include "ContentTools.hpp"
#include "MapCatalog.hpp"
#include "MapChecks.hpp"
#include "MapFixture.hpp"
#include "MapPreview.hpp"
#include "Zones.hpp"

using json = nlohmann::json;
using Lines = std::vector<std::string>;

namespace {

Lines Define(Zones& zones, const json& list) {
    Lines errors;
    zones.Define({{"zones", list}}, errors);
    return errors;
}

Lines Ids(const std::vector<GameEvent>& events) {
    Lines ids;
    for (const auto& e : events) ids.push_back(e.type + " " + e.fields.at("zone"));
    return ids;
}

}  // namespace

TEST(ZonesTest, ErrorsNameTheZone) {
    Zones zones;
    EXPECT_EQ(Define(zones, {{{"map", "T"}, {"x", 0}, {"y", 0}}}), Lines{"zones.json: zones[0]: needs \"id\""});
    EXPECT_EQ(Define(zones, {{{"id", "a"}, {"x", 0}, {"y", 0}}}), Lines{"zones.json: zone \"a\": needs \"map\""});
    EXPECT_EQ(Define(zones, {{{"id", "a"}, {"map", "T"}, {"x", 0}}}), Lines{"zones.json: zone \"a\": needs \"y\""});
    EXPECT_EQ(Define(zones, {{{"id", "a"}, {"map", "T"}, {"x", 0}, {"y", 0}, {"w", 0}}}),
              Lines{"zones.json: zone \"a\": w: expected a whole number from 1"});
    const json a = {{"id", "a"}, {"map", "T"}, {"x", 0}, {"y", 0}};
    EXPECT_EQ(Define(zones, {a, a}), Lines{"zones.json: zone \"a\": the id is used twice"});
    EXPECT_EQ(zones.All().size(), 1u);
}

TEST(ZonesTest, WalkingInIsAnEventOnce) {
    Zones zones;
    EXPECT_EQ(Define(zones, {{{"id", "room"}, {"map", "T"}, {"x", 1}, {"y", 1}, {"w", 3}, {"h", 2}},
                             {{"id", "desk"}, {"map", "T"}, {"x", 2}, {"y", 1}},
                             {{"id", "far"}, {"map", "X"}, {"x", 0}, {"y", 0}}}), Lines{});
    EXPECT_EQ(Ids(zones.Enter("T", 0, 0)), Lines{});
    EXPECT_EQ(Ids(zones.Enter("T", 1, 1)), Lines{"ZoneEntered room"});
    EXPECT_EQ(Ids(zones.Enter("T", 1, 1)), Lines{});                    // standing still
    EXPECT_EQ(Ids(zones.Enter("T", 2, 1)), Lines{"ZoneEntered desk"});   // still in the room
    EXPECT_EQ(Ids(zones.Enter("T", 4, 1)), Lines{});                    // out
    EXPECT_EQ(Ids(zones.Enter("T", 3, 2)), Lines{"ZoneEntered room"});   // and in again
    EXPECT_EQ(Ids(zones.Enter("X", 0, 0)), Lines{"ZoneEntered far"});
    zones.Place("T", 1, 1);   // a loaded game starts inside
    EXPECT_EQ(Ids(zones.Enter("T", 1, 2)), Lines{});
}

TEST(ZonesTest, ThePreviewShowsAndJudgesThem) {
    Fixture f;
    f.Data("zones.json", R"({"zones": [
  {"id": "good", "map": "T", "x": 0, "y": 0, "w": 2, "h": 2},
  {"id": "outside", "map": "T", "x": 3, "y": 2, "w": 2},
  {"id": "in_a_wall", "map": "T", "x": 3, "y": 2},
  {"id": "nowhere", "map": "Tt", "x": 0, "y": 0}]})");
    const Scene scene = f.Build("T");
    ASSERT_EQ(scene.zones.size(), 3u);
    EXPECT_EQ(scene.zones[0].id, "good");
    Lines found;
    for (const auto& d : scene.diagnostics)
        if (d.file.find("zones.json") != std::string::npos) found.push_back(std::to_string(d.line) + ": " + d.text);
    EXPECT_EQ(found, (Lines{"3: zone \"outside\": reaches outside T (4x3)", "4: zone \"in_a_wall\": the player can't walk on any of it"}));

    MapChecks::MapSet maps(f.catalog);
    Lines errors;
    for (const auto& e : MapChecks::ZoneErrors(maps)) errors.push_back(e.text);
    ASSERT_EQ(errors.size(), 3u);
    EXPECT_EQ(errors[2], "zone \"nowhere\": there is no map \"Tt\"; did you mean \"T\"?");
    // Growing the map at the left or the top would move them.
    EXPECT_NE(MapChecks::NamesOfCells("T", scene.props, {}, maps).find("3 zones in zones.json"), std::string::npos);
}

TEST(ZonesTest, ATriggersCellsAreNamedToo) {
    Fixture f;
    f.Data("triggers.json", R"({"triggers": [{"id": "desk", "on": "PropExamined", "map": "X", "x": 1, "y": 0, "then": []},
                                              {"id": "any", "on": "PropExamined", "map": "X", "prop": 7, "then": []}]})");
    f.Build("T");
    MapChecks::MapSet maps(f.catalog);
    EXPECT_EQ(MapChecks::NamesOfCells("X", {}, {}, maps), "1 trigger with x and y in triggers.json");
}
