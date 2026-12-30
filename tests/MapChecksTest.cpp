// MapChecks::Warnings: mistakes that break nothing but are probably not meant,
// and MapChecks::ReachErrors: what the story needs and the player can't get to.
#include "MapChecks.hpp"
#include "ContentTools.hpp"
#include "GameDefinition.hpp"
#include "MapFixture.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"

namespace fs = std::filesystem;

namespace {

class MapChecksTest : public ::testing::Test {
protected:
    // "file:line: text" for each warning seen from `map`.
    std::vector<std::string> Warnings(const std::string& map) {
        std::vector<std::string> errors, out;
        const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
        MapChecks::MapSet maps(catalog, start);
        const auto warps = ContentTools::ReadWarps(f.Root(), nullptr);
        for (const auto& d : MapChecks::Warnings(map, warps, maps)) {
            EXPECT_FALSE(d.error);
            out.push_back(Line(d));
        }
        for (const auto& d : MapChecks::Unreached(map, warps, maps))
            if (!d.error) out.push_back(Line(d));
        return out;
    }
    // The same for what the player can't get to and the story needs, on every map.
    std::vector<std::string> CutOff() {
        std::vector<std::string> errors, out;
        const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
        MapChecks::MapSet maps(catalog, start);
        for (const auto& d : MapChecks::ReachErrors(maps)) {
            EXPECT_TRUE(d.error);
            out.push_back(Line(d));
        }
        return out;
    }
    static std::string Line(const Diagnostic& d) {
        return d.file.substr(d.file.find_last_of('/') + 1) + ":" + std::to_string(d.line) + ": " + d.text;
    }
    using Texts = std::vector<std::string>;
    Fixture f;
    StartPosition start;   // of a new game: nowhere, unless a test says
};

const std::string AWAY = ": the player can't get to it from where they enter";

}  // namespace

TEST_F(MapChecksTest, ADoorNoWarpUses) {
    f.Map("A", "0,0,0,0\n", "990,-1,-1,990\n");
    f.Connections("A 2 0 -> X 1 1\nX 0 0 -> A 1 0\n");
    EXPECT_EQ(Warnings("A"), Texts{"A_props.csv:1: door (990) at A (x 0, y 0) = line 1, field 1: no warp starts next to it, so it does nothing"});
    f.Connections("A 2 0 -> X 1 1\nX 0 0 -> A 1 0\nA 1 0 -> X 0 1\n");
    EXPECT_EQ(Warnings("A"), Texts{});
    // A warp from here that has an error is the mistake to fix first.
    f.Map("AB", "0,0,0\n", "-1,-1,990\n");
    f.Connections("AB 0 0 -> X 1 1\nX 0 0 -> AB 1 0\n");
    EXPECT_EQ(Warnings("AB"), Texts{});
}

TEST_F(MapChecksTest, ADoorNobodyCanBumpIntoIsFine) {
    f.Map("A", "0,0,0,0\n", "990,999,-1,990\n");   // FirstRoute has two behind its walls
    f.Connections("A 2 0 -> X 1 1\nX 0 0 -> A 2 0\n");
    EXPECT_EQ(Warnings("A"), Texts{});
}

TEST_F(MapChecksTest, TwoWarpsFromOneCell) {
    f.Connections("X 0 0 -> T 2 1\nT 2 0 -> X 1 1\nX 0 0 -> T 1 1\n");
    EXPECT_EQ(Warnings("X"), Texts{"connections.txt:1: X 0 0 -> T 2 1: never used, because line 3 starts from the same cell and replaces it"});
}

TEST_F(MapChecksTest, NoWayBack) {
    f.Connections("X 0 0 -> T 2 1\n");
    const Texts one = {"connections.txt:1: X 0 0 -> T 2 1: there is no way back: no warps lead from T to X"};
    f.Map("T", "0,0,0,0\n0,0,0,0\n", "-1,-1,-1,-1\n-1,-1,-1,-1\n");
    EXPECT_EQ(Warnings("X"), one);
    EXPECT_EQ(Warnings("T"), one);   // said on the room that was forgotten too
    f.Map("T", "0,0,0,0\n0,0,0,0\n", "-1,-1,-1,990\n-1,-1,-1,-1\n");
    EXPECT_EQ(Warnings("T"), one);   // and not again for the door that waits for that warp
    f.Map("M", "0,0\n", "990,-1\n");
    f.Map("T", "0,0,0,0\n0,0,0,0\n", "-1,-1,-1,990\n-1,-1,-1,-1\n");
    f.Connections("X 0 0 -> T 2 1\nT 2 0 -> M 1 0\nM 1 0 -> X 1 1\n");   // the long way round is a way back
    EXPECT_EQ(Warnings("X"), Texts{});
    // A misspelled name is an error of its own line, not also a missing way back for the other one.
    f.Map("Office", "0,0\n", "990,-1\n");
    f.Connections("X 0 0 -> Offise 1 0\nOffice 1 0 -> X 1 1\n");
    EXPECT_EQ(Warnings("X"), Texts{});
    EXPECT_EQ(Warnings("Office"), Texts{});
    // Generated maps always lead back, and a broken warp has its own error.
    f.Connections("X 0 0 -> GENERATED_CAVE 1 1\nX 2 0 -> Nowhere 1 1\n");
    EXPECT_EQ(Warnings("X"), Texts{});
}

TEST_F(MapChecksTest, AMapWithoutMusic) {
    f.Data("bgm_mapping.json", R"({"X": "/audio/a.mp3", "DEFAULT": "/audio/d.mp3"})");
    EXPECT_EQ(Warnings("X"), Texts{});
    EXPECT_EQ(Warnings("T"), Texts{"bgm_mapping.json:1: no music for T: walking in from X changes the music to DEFAULT"});
    // Coming from a map that plays the same as DEFAULT, nobody hears a difference.
    f.Data("bgm_mapping.json", R"({"X": "/audio/d.mp3", "DEFAULT": "/audio/d.mp3"})");
    EXPECT_EQ(Warnings("T"), Texts{});
    f.Data("bgm_mapping.json", R"({"DEFAULT": "/audio/d.mp3"})");
    EXPECT_EQ(Warnings("T"), Texts{});
    f.Data("bgm_mapping.json", R"({"X": "/audio/a.mp3", "DEFAULT": "/audio/d.mp3"})");
    f.Map("Unused", "0\n", "-1\n");   // no warp goes there yet
    EXPECT_EQ(Warnings("Unused"), Texts{});
}

TEST_F(MapChecksTest, ThingsThePlayerCantReach) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "dialogue": [{"lines": ["Help!"]}]},
        {"id": 104, "texture": "Chief", "visibleIf": [{"not_flag": "open"}], "dialogue": [{"lines": ["Closed."]}]},
        {"id": 105, "texture": "Chief"},
        {"id": 106, "texture": "Chief", "movement": {"type": "WANDER"}, "dialogue": [{"lines": ["La la."]}]}]})");
    f.Data("props.json", R"({"props": [{"id": 24, "walkable": false}, {"id": 990, "walkable": false}, {"id": 999, "walkable": false}]})");
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    f.Map("R", "0,0,0,0,0\n0,0,0,0,0\n", "-1,999,103,300,-1\n990,999,-1,-1,-1\n");
    EXPECT_EQ(Warnings("R"), Texts{"R_props.csv:1: NPC 103 \"Help!\" at R (x 2, y 0) = line 1, field 3" + AWAY});
    EXPECT_EQ(CutOff(), Texts{"R_props.csv:1: item 300 Card at R (x 3, y 0) = line 1, field 4" + AWAY});
    // A conditional NPC in the way can go, an item can be picked up, and 24 is talked across.
    f.Map("R", "0,0,0,0,0\n0,0,0,0,0\n", "-1,104,300,24,103\n990,999,999,999,-1\n");
    EXPECT_EQ(Warnings("R"), Texts{});
    EXPECT_EQ(CutOff(), Texts{});
    // Nothing to say, or not staying there: nobody misses them.
    f.Map("R", "0,0,0,0,0\n0,0,0,0,0\n", "-1,999,105,106,-1\n990,999,-1,-1,-1\n");
    EXPECT_EQ(Warnings("R"), Texts{});
    EXPECT_EQ(CutOff(), Texts{});
    // A warp effect is another way in.
    f.Data("triggers.json", R"({"triggers": [{"id": "t", "then": [{"if": [], "then": [{"warp": "R 4 1"}]}]}]})");
    f.Map("R", "0,0,0,0,0\n0,0,0,0,0\n", "-1,999,103,300,-1\n990,999,-1,-1,-1\n");
    EXPECT_EQ(Warnings("R"), Texts{});
    EXPECT_EQ(CutOff(), Texts{});
    // Nowhere to enter: nothing to judge.
    f.Map("Lone", "0,0,0\n", "103,-1,300\n");
    EXPECT_EQ(Warnings("Lone"), Texts{});
    EXPECT_EQ(CutOff(), Texts{});
}

TEST_F(MapChecksTest, PeopleWhoDoSomethingMustBeReachable) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 101, "texture": "Chief", "name": "Baker", "dialogue": [{"lines": ["Nice day."]}]},
        {"id": 102, "texture": "Chief", "name": "Porter", "dialogue": "porter"},
        {"id": 103, "texture": "Chief", "name": "Clerk", "dialogue": [{"lines": ["Here."]}], "then": [{"set_flag": "x"}]},
        {"id": 104, "texture": "Chief", "name": "Lever", "then": {"set_flag": "x"}},
        {"id": 105, "texture": "Chief", "name": "Guest", "dialogue": [{"lines": ["Hm."]}], "then": []},
        {"id": 106, "texture": "Chief", "name": "Stroller", "movement": {"type": "WANDER"}, "dialogue": "porter"},
        {"id": 107, "texture": "Chief", "name": "Guard", "sightRange": 3, "dialogue": "porter"}]})");
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    const std::string ground = "0,0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0,0\n";
    f.Map("R", ground, "-1,999,101,102,103,104,105,106,107\n990,999,-1,-1,-1,-1,-1,-1,-1\n");
    EXPECT_EQ(CutOff(), (Texts{"R_props.csv:1: NPC 102 \"Porter\" at R (x 3, y 0) = line 1, field 4" + AWAY,
                               "R_props.csv:1: NPC 103 \"Clerk\" at R (x 4, y 0) = line 1, field 5" + AWAY,
                               "R_props.csv:1: NPC 104 \"Lever\" at R (x 5, y 0) = line 1, field 6" + AWAY}));
    // Those who only talk stay warnings, unless a trigger waits for one of them.
    const std::string baker = "R_props.csv:1: NPC 101 \"Baker\" at R (x 2, y 0) = line 1, field 3" + AWAY;
    const std::string guest = "R_props.csv:1: NPC 105 \"Guest\" at R (x 6, y 0) = line 1, field 7" + AWAY;
    EXPECT_EQ(Warnings("R"), (Texts{baker, guest}));
    f.Data("triggers.json", R"({"triggers": [
        {"id": "first_clue", "on": "DialogueEnded", "npc": 101, "then": []},
        {"id": "greeting", "on": "NpcTalkedTo", "npc": "101", "then": []},
        {"id": "anybody", "on": "NpcTalkedTo", "then": []}]})");
    EXPECT_EQ(Warnings("R"), Texts{guest});
    ASSERT_EQ(CutOff().size(), 4u);
    EXPECT_EQ(CutOff()[0], baker + "; the triggers \"first_clue\" and \"greeting\" wait for it");
    // Across a counter is near enough to talk.
    f.Data("props.json", R"({"props": [{"id": 24, "walkable": false}, {"id": 990, "walkable": false}, {"id": 999, "walkable": false}]})");
    f.Map("R", ground, "-1,24,102,999,999,999,999,999,999\n990,999,999,999,999,999,999,999,999\n");
    EXPECT_EQ(CutOff(), Texts{});
}

TEST_F(MapChecksTest, AZoneATriggerWaitsForBehindAWall) {
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    f.Data("zones.json", R"({"zones": [
  {"id": "fuse_box", "map": "R", "x": 3, "y": 0, "w": 2, "h": 2},
  {"id": "spare", "map": "R", "x": 3, "y": 0}]})");
    f.Data("triggers.json", R"({"triggers": [
        {"id": "empty", "on": "ZoneEntered", "zone": "fuse_box", "then": []},
        {"id": "fit", "on": "ZoneEntered", "zone": "fuse_box", "map": "R", "then": []},
        {"id": "never", "on": "ZoneEntered", "zone": "fuse_box", "map": "X", "then": []},
        {"id": "arrive", "on": "MapEntered", "map": "R", "then": []}]})");
    const std::string ground = "0,0,0,0,0\n0,0,0,0,0\n";
    const Texts walledOff = {"zones.json:2: zone \"fuse_box\" at R (x 3-4, y 0-1)" + AWAY +
                             "; the triggers \"empty\" and \"fit\" wait for it"};
    f.Map("R", ground, "-1,-1,999,-1,-1\n990,-1,999,-1,-1\n");
    EXPECT_EQ(CutOff(), walledOff);   // "spare" is walled off as well, but nothing waits for it
    EXPECT_EQ(Warnings("R"), Texts{});
    // A way to one of its cells is enough.
    f.Map("R", ground, "-1,-1,999,999,-1\n990,-1,-1,-1,999\n");
    EXPECT_EQ(CutOff(), Texts{});
    // Somebody who can be away or something to pick up is no wall, somebody who always stands there is.
    f.Map("R", ground, "-1,-1,999,-1,-1\n990,-1,103,-1,-1\n");
    EXPECT_EQ(CutOff(), Texts{});
    f.Map("R", ground, "-1,-1,999,-1,-1\n990,-1,300,-1,-1\n");
    EXPECT_EQ(CutOff(), Texts{});
    f.Map("R", ground, "-1,-1,999,-1,-1\n990,-1,105,-1,-1\n");
    EXPECT_EQ(CutOff(), walledOff);
    f.Data("triggers.json", R"({"triggers": []})");
    EXPECT_EQ(CutOff(), Texts{});
}

TEST_F(MapChecksTest, AZoneWithoutAFreeCellIsSaidOnce) {
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    f.Data("zones.json", R"({"zones": [{"id": "corner", "map": "R", "x": 3, "y": 0}]})");
    f.Data("triggers.json", R"({"triggers": [{"id": "look", "on": "ZoneEntered", "zone": "corner", "then": []}]})");
    auto zoneErrors = [&] {
        std::vector<std::string> errors;
        Texts out;
        const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
        MapChecks::MapSet maps(catalog, start);
        for (const auto& d : MapChecks::ZoneErrors(maps)) out.push_back(d.text);
        return out;
    };
    f.Map("R", "0,0,0,0\n", "-1,990,999,999\n");
    EXPECT_EQ(zoneErrors(), Texts{"zone \"corner\": the player can't walk on any of it"});
    EXPECT_EQ(CutOff(), Texts{});
    // What lies there can be picked up, and then it can be walked on.
    f.Map("R", "0,0,0,0\n", "-1,-1,-1,300\n");
    EXPECT_EQ(zoneErrors(), Texts{});
    EXPECT_EQ(CutOff(), Texts{});
}

TEST_F(MapChecksTest, ACellATriggerWaitsAtBehindAWall) {
    f.Data("props.json", R"({"props": [{"id": 7, "comment": "BOX", "walkable": false}, {"id": 24, "walkable": false},
                                       {"id": 990, "walkable": false}, {"id": 999, "walkable": false}]})");
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    const std::string ground = "0,0,0,0,0\n0,0,0,0,0\n";
    auto examining = [&](const std::string& cell) {
        f.Data("triggers.json", R"({"triggers": [{"id": "desk", "on": "PropExamined", "map": "R", )" + cell + R"(, "then": []},
            {"id": "any_box", "on": "PropExamined", "map": "R", "prop": 7, "then": []}]})");
    };
    examining(R"("x": 4, "y": 0)");
    const Texts walledOff = {"R_props.csv:1: prop 7 BOX at R (x 4, y 0) = line 1, field 5" + AWAY + "; the trigger \"desk\" waits for it"};
    f.Map("R", ground, "-1,-1,999,-1,7\n990,-1,999,-1,-1\n");
    EXPECT_EQ(CutOff(), walledOff);
    EXPECT_EQ(Warnings("R"), Texts{});
    f.Map("R", ground, "-1,-1,-1,-1,7\n990,-1,999,-1,-1\n");
    EXPECT_EQ(CutOff(), Texts{});
    // Only people are talked to across a counter: facing it, the game examines the counter itself.
    f.Map("R", ground, "-1,-1,-1,24,7\n990,-1,999,999,999\n");
    EXPECT_EQ(CutOff(), walledOff);
    examining(R"("x": 3, "y": 0)");
    EXPECT_EQ(CutOff(), Texts{});
    // A field may be written as text, and nothing may be there.
    examining(R"("x": "4", "y": "1")");
    f.Map("R", ground, "-1,-1,999,-1,7\n990,-1,999,-1,-1\n");
    EXPECT_EQ(CutOff(), Texts{"R_props.csv:2: the cell at R (x 4, y 1) = line 2, field 5" + AWAY + "; the trigger \"desk\" waits for it"});
}

TEST_F(MapChecksTest, ACellATriggerWaitsAtOutsideItsMap) {
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    f.Map("R", "0,0\n0,0\n", "-1,-1\n990,-1\n");
    f.Map("Lone", "0\n", "-1\n");   // nobody can enter it: wrong all the same
    f.Data("triggers.json", R"({"triggers": [
  {"id": "far", "on": "PropExamined", "map": "R", "x": 9, "y": 0, "then": []},
  {"id": "edge", "on": "PropExamined", "map": "R", "x": 2, "y": 0, "then": []},
  {"id": "above", "on": "PropExamined", "map": "R", "x": 0, "y": -1, "then": []},
  {"id": "lone", "on": "PropExamined", "map": "Lone", "x": 1, "y": 0, "then": []}]})");
    const std::string size = " is outside R, which is 2x2 cells (x 0-1, y 0-1)";
    EXPECT_EQ(CutOff(), (Texts{"triggers.json:5: trigger \"lone\": 1 0 is outside Lone, which is 1x1 cells (x 0-0, y 0-0)",
                               "triggers.json:4: trigger \"above\": 0 -1" + size, "triggers.json:3: trigger \"edge\": 2 0" + size,
                               "triggers.json:2: trigger \"far\": 9 0" + size}));
}

TEST_F(MapChecksTest, OnlyWhatCanBeReachedNowhereIsAnError) {
    f.Data("npcs.json", R"({"npcs": [{"id": 102, "texture": "Chief", "name": "Porter", "dialogue": "porter"},
                                     {"id": 103, "texture": "Chief", "name": "Baker", "dialogue": [{"lines": ["Hm."]}]}]})");
    f.Data("triggers.json", R"({"triggers": [{"id": "hello", "on": "NpcTalkedTo", "npc": 103, "then": []}]})");
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\nX 0 1 -> S 0 0\nS 0 0 -> X 1 1\n");
    const std::string ground = "0,0,0,0,0\n0,0,0,0,0\n";
    const std::string cell[] = {" (x 2, y 0) = line 1, field 3", " (x 3, y 0) = line 1, field 4", " (x 4, y 0) = line 1, field 5"};
    auto away = [&](const std::string& map, const std::string& waits) {
        return Texts{map + "_props.csv:1: NPC 102 \"Porter\" at " + map + cell[0] + AWAY,
                     map + "_props.csv:1: NPC 103 \"Baker\" at " + map + cell[1] + AWAY + waits,
                     map + "_props.csv:1: item 300 Card at " + map + cell[2] + AWAY};
    };
    const std::string waits = "; the trigger \"hello\" waits for it";
    const std::string walled = "-1,999,102,103,300\n990,999,-1,-1,-1\n", open = "-1,-1,102,103,300\n990,-1,-1,-1,-1\n";
    // On two maps, one of them open: the walled-off ones are only warnings, whichever map comes first.
    f.Map("R", ground, walled);
    f.Map("S", ground, open);
    EXPECT_EQ(CutOff(), Texts{});
    EXPECT_EQ(Warnings("R"), away("R", ""));
    EXPECT_EQ(Warnings("S"), Texts{});
    f.Map("R", ground, open);
    f.Map("S", ground, walled);
    EXPECT_EQ(CutOff(), Texts{});
    EXPECT_EQ(Warnings("S"), away("S", ""));
    // Walled off on both.
    f.Map("R", ground, walled);
    Texts both = away("R", waits);
    for (const auto& text : away("S", waits)) both.push_back(text);
    EXPECT_EQ(CutOff(), both);
    EXPECT_EQ(Warnings("R"), Texts{});
    // A map nobody can enter is no help.
    f.Map("S", ground, open);
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    EXPECT_EQ(CutOff(), away("R", waits));
    // Twice on one map.
    f.Map("R", ground + ground + ground,
          walled + "999,999,999,999,999\n-1,-1,-1,-1,-1\n-1,-1,102,103,300\n-1,-1,-1,-1,-1\n");
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\nX 0 1 -> R 0 3\n");
    EXPECT_EQ(CutOff(), Texts{});
    EXPECT_EQ(Warnings("R"), away("R", ""));
}

TEST_F(MapChecksTest, AKeptMapSetNoticesWhatChanged) {
    std::vector<std::string> errors;
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\nX 0 0 -> S 0 0\nS 0 0 -> X 1 1\n");
    f.Map("R", "0,0,0\n", "990,999,300\n");
    f.Map("S", "0,0,0\n", "990,999,300\n");
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    MapChecks::MapSet maps(catalog, start);
    EXPECT_EQ(MapChecks::ReachErrors(maps).size(), 2u);
    f.Map("S", "0,0,0\n", "990,-1,300\n");
    fs::last_write_time(fs::u8path(f.Root() + "/maps/S_props.csv"), fs::file_time_type::clock::now() + std::chrono::hours(1));
    maps.Refresh();
    EXPECT_EQ(MapChecks::ReachErrors(maps).size(), 0u);
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");   // S can't be entered any more
    EXPECT_EQ(MapChecks::ReachErrors(maps).size(), 1u);
    f.Data("triggers.json", R"({"triggers": [{"id": "t", "then": [{"warp": "S 0 0"}]}]})");
    maps.Refresh();
    EXPECT_EQ(MapChecks::ReachErrors(maps).size(), 0u);
}

TEST_F(MapChecksTest, ANewGameStartsOnAMapToo) {
    // No warp goes there: only the start says where the player is.
    f.Connections("");
    f.Map("R", "0,0,0,0,0\n", "-1,-1,999,300,-1\n");
    EXPECT_EQ(CutOff(), Texts{});
    start = {"R", 0, 0};
    EXPECT_EQ(CutOff(), Texts{"R_props.csv:1: item 300 Card at R (x 3, y 0) = line 1, field 4" + AWAY});
    start = {"R", 4, 0};
    EXPECT_EQ(CutOff(), Texts{});
    // The game that is linked in says where, if nobody else does (The Finals: a cell of this map).
    start = MakeGame()->Start();
    std::string ground, props;
    for (int y = 0; y <= start.y; ++y)
        for (int x = 0; x <= start.x + 2; ++x) {
            const std::string end = x == start.x + 2 ? "\n" : ",";
            ground += "0" + end;
            props += (x == start.x + 1 ? "999" : x == start.x + 2 && y == start.y ? "300" : "-1") + end;
        }
    f.Map(start.map, ground, props);
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    MapChecks::MapSet maps(catalog);
    EXPECT_EQ(MapChecks::ReachErrors(maps).size(), 1u);
}

// ---- Doors the player can't walk to ----

// S, where a new game begins, joins R by a door at its far end. R's own door lands
// beside that far door, which doesn't open it: the player never gets into R.
TEST_F(MapChecksTest, ANewGameMustHaveACellToStandOn) {
    f.Map("R", "0,0,0\n", "-1,999,-1\n");
    f.Data("game.json", "{\n  \"title\": \"T\",\n  \"start\": {}\n}\n");
    const auto problems = [&](StartPosition at) {
        std::vector<std::string> errors, out;
        const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
        MapChecks::MapSet maps(catalog, at);
        for (const auto& d : MapChecks::StartErrors(maps)) out.push_back(Line(d));
        return out;
    };
    EXPECT_EQ(problems({"R", 0, 0}), Texts{});
    EXPECT_EQ(problems({"r", 0, 0}), Texts{"game.json:3: a new game can't start: there is no map \"r\"; did you mean \"R\"?"});
    EXPECT_EQ(problems({"R", 3, 0}), Texts{"game.json:3: a new game can't start: 3 0 is outside R, which is 3x1 cells (x 0-2, y 0-0)"});
    const Texts wall = problems({"R", 1, 0});
    ASSERT_EQ(wall.size(), 1u);
    EXPECT_NE(wall[0].find("a new game can't start: nobody can stand at R"), std::string::npos) << wall[0];
}

TEST_F(MapChecksTest, ADoorBehindAWall) {
    f.Map("S", "0,0,0,0,0\n", "-1,-1,-1,-1,990\n");
    f.Map("R", "0,0,0\n", "990,-1,300\n");
    const std::string there = "S 3 0 -> R 1 0\n", back = "R 1 0 -> S 3 0\n";
    f.Connections(there + back);
    EXPECT_EQ(CutOff(), Texts{});   // nobody says where a game begins: nothing to walk from
    start = {"S", 0, 0};
    EXPECT_EQ(CutOff(), Texts{});
    f.Map("S", "0,0,0,0,0\n", "-1,-1,999,-1,990\n");
    const std::string walled = "connections.txt:1: S 3 0 -> R 1 0: the player can't walk to S 3 0 from where they enter";
    EXPECT_EQ(CutOff(), Texts{walled + ", and nothing else leads to R 1 0"});

    // An effect that leads there too: R's own door then takes them to the far side.
    const std::string effect = R"({"triggers": [{"id": "t", "then": [{"warp": "R 1 0"}]}]})";
    f.Data("triggers.json", effect);
    EXPECT_EQ(CutOff(), Texts{});
    EXPECT_EQ(Warnings("S"), Texts{});
    f.Data("triggers.json", R"({"triggers": []})");

    // With no way back, that door stays closed, but R isn't: a warning. So with a door they can walk to.
    f.Map("R", "0,0,0\n", "-1,-1,300\n");
    const std::string butElse = walled + ", but R can be reached another way";
    const auto said = [&] {   // beside "there is no way back"
        const Texts all = Warnings("S");
        return std::count(all.begin(), all.end(), butElse);
    };
    f.Connections(there);
    f.Data("triggers.json", effect);
    EXPECT_EQ(CutOff(), Texts{});
    EXPECT_EQ(said(), 1);
    f.Data("triggers.json", R"({"triggers": []})");
    f.Map("S", "0,0,0,0,0\n0,0,0,0,0\n", "-1,-1,999,-1,990\n990,-1,999,-1,-1\n");
    f.Connections(there + "S 1 1 -> R 1 0\n");
    EXPECT_EQ(CutOff(), Texts{});
    EXPECT_EQ(said(), 1);
    f.Connections(there + "S 3 1 -> R 1 0\n");   // behind the same wall: no way either, and said once
    f.Map("S", "0,0,0,0,0\n0,0,0,0,0\n", "-1,-1,999,-1,990\n-1,-1,999,-1,990\n");
    EXPECT_EQ(CutOff(), Texts{walled + ", and nothing else leads to R 1 0"});
    // Someone who can go away is no wall.
    f.Map("S", "0,0,0,0,0\n", "-1,-1,103,-1,990\n");
    f.Connections(there + back);
    EXPECT_EQ(CutOff(), Texts{});
}

// The other door leads to another part of the same map: the goal in this one stays out of reach.
TEST_F(MapChecksTest, ADoorBehindAWallToAPartOfItsOwn) {
    start = {"S", 0, 0};
    f.Map("S", "0,0,0,0,0\n", "990,-1,999,-1,990\n");
    f.Map("R", "0,0,0,0,0\n", "990,-1,999,-1,300\n");
    f.Connections("S 1 0 -> R 1 0\nR 1 0 -> S 1 0\nS 3 0 -> R 3 0\n");
    EXPECT_EQ(CutOff(), Texts{"connections.txt:3: S 3 0 -> R 3 0: the player can't walk to S 3 0 from where they enter, "
                              "and nothing else leads to R 3 0"});
}

TEST_F(MapChecksTest, OnlyTheFirstDoorInTheWayIsNamed) {
    // S -> R -> Q, each door behind a wall: R is never entered, so Q's isn't judged yet.
    start = {"S", 0, 0};
    f.Map("S", "0,0,0,0\n", "-1,999,-1,990\n");
    f.Map("R", "0,0,0,0\n", "-1,999,-1,990\n");
    f.Map("Q", "0,0\n", "990,-1\n");
    f.Connections("S 2 0 -> R 0 0\nR 2 0 -> Q 1 0\n");
    ASSERT_EQ(CutOff().size(), 1u);
    EXPECT_EQ(CutOff()[0].rfind("connections.txt:1: ", 0), 0u);
    f.Map("S", "0,0,0,0\n", "-1,-1,-1,990\n");
    ASSERT_EQ(CutOff().size(), 1u);
    EXPECT_EQ(CutOff()[0].rfind("connections.txt:2: ", 0), 0u);
    // A map with a broken layer is taken to be open: its own errors come first.
    f.Map("R", "0,0,0,0\n", "-1,999\n");
    EXPECT_EQ(CutOff(), Texts{});
}

// A one-way door, and the cave, which sends the player back to the door they came in by.
TEST_F(MapChecksTest, OneWayDoorsAndTheCave) {
    start = {"S", 0, 0};
    f.Map("S", "0,0,0,0\n", "-1,-1,-1,990\n");
    f.Map("R", "0,0,0\n", "-1,-1,-1\n");
    f.Connections("S 2 0 -> R 1 0\n");
    EXPECT_EQ(CutOff(), Texts{});
    f.Connections("S 2 0 -> GENERATED_CAVE 0 0\nGENERATED_CAVE 0 0 -> S 2 0\n");
    EXPECT_EQ(CutOff(), Texts{});
    f.Map("S", "0,0,0,0\n", "-1,999,-1,990\n");
    EXPECT_EQ(CutOff(), Texts{"connections.txt:1: S 2 0 -> GENERATED_CAVE 0 0: the player can't walk to S 2 0 from where "
                              "they enter, and nothing else leads to GENERATED_CAVE 0 0"});
}

TEST_F(MapChecksTest, TriggersThatCantBeReadAreLeftOut) {
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    f.Data("zones.json", R"({"zones": [{"id": "corner", "map": "R", "x": 3, "y": 0}]})");
    f.Map("R", "0,0,0,0\n", "-1,990,999,-1\n");
    for (const char* triggers :
         {R"(5)", R"({"triggers": 5})", R"({"triggers": [5, null, "corner", ["corner"]]})", R"({"triggers": [{}]})",
          R"({"triggers": [{"on": "ZoneEntered", "zone": "corner"}]})",
          R"({"triggers": [{"id": ["a"], "on": "ZoneEntered", "zone": "corner"}]})",
          R"({"triggers": [{"id": "a", "on": ["ZoneEntered"], "zone": "corner"}]})",
          R"({"triggers": [{"id": "a", "on": "ZoneEntered", "zone": ["corner"]}]})",
          R"({"triggers": [{"id": "a", "on": "ZoneEntered", "zone": "corner", "map": null}]})",
          R"({"triggers": [{"id": "a", "on": "PropExamined", "map": "R", "x": 3.5, "y": 0}]})",
          R"({"triggers": [{"id": "a", "on": "PropExamined", "map": "R", "x": "three", "y": 0}]})",
          R"({"triggers": [{"id": "a", "on": "PropExamined", "map": "R", "x": 3}]})",
          R"({"triggers": [{"id": "a", "on": "PropExamined", "map": "R", "x": 99999999999999999999, "y": 0}]})",
          R"({"triggers": [{"id": "a", "on": "NpcTalkedTo", "npc": {"id": 103}}]})"}) {
        f.Data("triggers.json", triggers);
        EXPECT_EQ(CutOff(), Texts{}) << triggers;
    }
    // One of them beside a good one takes nothing from it.
    f.Data("triggers.json", R"({"triggers": [{"id": "a", "on": 5}, {"id": "look", "on": "ZoneEntered", "zone": "corner"}]})");
    EXPECT_EQ(CutOff().size(), 1u);
}

TEST_F(MapChecksTest, ThePreviewAndCheckSayTheSame) {
    f.Map("A", "0,0,0,0\n", "990,-1,-1,990\n");
    f.Connections("A 2 0 -> X 1 1\nX 0 0 -> A 1 0\n");
    const std::string text = "door (990) at A (x 0, y 0) = line 1, field 1: no warp starts next to it, so it does nothing";
    const Scene s = f.Build("A");
    ASSERT_EQ(s.diagnostics.size(), 1u);
    EXPECT_FALSE(s.diagnostics[0].error);
    EXPECT_EQ(s.diagnostics[0].text, text);
    EXPECT_EQ(s.diagnostics[0].x, 0);
    const auto warnings = ContentTools::CheckWarnings(f.catalog, f.images);
    EXPECT_NE(std::find(warnings.begin(), warnings.end(), "A_props.csv:1: " + text), warnings.end());
    // Each warning once, though a warp is seen from both of its maps.
    f.Connections("X 0 0 -> A 1 0\n");
    int count = 0;
    for (const auto& w : ContentTools::CheckWarnings(f.catalog, f.images)) count += w.find("no way back") != std::string::npos;
    EXPECT_EQ(count, 1);
}

TEST_F(MapChecksTest, ThePreviewSaysWhatIsWalledOffAsAnError) {
    f.Map("A", "0,0,0,0\n", "-1,990,999,300\n");
    f.Data("zones.json", R"({"zones": [{"id": "corner", "map": "A", "x": 3, "y": 0}]})");
    f.Data("triggers.json", R"({"triggers": [{"id": "look", "on": "ZoneEntered", "zone": "corner", "then": []}]})");
    f.Connections("A 0 0 -> X 1 1\nX 0 0 -> A 0 0\n");
    const Scene s = f.Build("A");
    ASSERT_EQ(s.diagnostics.size(), 2u);
    for (const auto& d : s.diagnostics) {
        EXPECT_TRUE(d.error);
        EXPECT_EQ(d.x, 3);   // both marked on the map
        EXPECT_EQ(d.y, 0);
    }
    EXPECT_EQ(Line(s.diagnostics[0]), "A_props.csv:1: item 300 Card at A (x 3, y 0) = line 1, field 4" + AWAY);
    EXPECT_EQ(Line(s.diagnostics[1]), "zones.json:1: zone \"corner\" at A (x 3, y 0)" + AWAY + "; the trigger \"look\" waits for it");
    EXPECT_EQ(CutOff(), (Texts{Line(s.diagnostics[0]), Line(s.diagnostics[1])}));
}

// `--check` on a copy of The Finals with a shed added to it: its far end is walled off, and a trigger waits there.
TEST_F(MapChecksTest, CheckFailsWhenAGoalIsWalledOff) {
    InitDatabasesOnce();
    const std::string real = ResourcePaths::Root();
    const fs::path dir = fs::u8path(f.Root()) / "game";
    for (const char* folder : {"data", "maps"}) {
        fs::create_directories(dir / folder);
        fs::copy(fs::u8path(real) / folder, dir / folder, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
    std::ofstream(dir / "assets-from.txt") << real << "\n";   // the pictures stay where they are
    std::ofstream(dir / "maps" / "Shed_ground.csv", std::ios::binary) << "17,17,17\n";
    std::ofstream(dir / "maps" / "Shed_props.csv", std::ios::binary) << "-1,999,-1\n";
    auto add = [&](const char* file, const char* list, const char* entry) {
        std::ifstream in(dir / "data" / file, std::ios::binary);
        auto data = nlohmann::json::parse(in);
        in.close();
        data[list].push_back(nlohmann::json::parse(entry));
        std::ofstream(dir / "data" / file, std::ios::binary) << data.dump(2);
    };
    add("zones.json", "zones", R"({"id": "far_end", "map": "Shed", "x": 2, "y": 0})");
    add("triggers.json", "triggers", R"({"id": "to_the_shed", "on": "MapEntered", "map": "Shed", "then": [{"warp": "Shed 0 0"}]})");
    add("triggers.json", "triggers", R"({"id": "find_it", "on": "ZoneEntered", "zone": "far_end", "then": [{"say": "There."}]})");
    const std::string before = ResourcePaths::Detail::UseRoot(dir.generic_u8string());
    const Texts walledOff = ContentTools::Texts(ContentTools::CheckAll());
    std::ofstream(dir / "maps" / "Shed_props.csv", std::ios::binary) << "-1,-1,-1\n";
    const Texts open = ContentTools::Texts(ContentTools::CheckAll());
    ResourcePaths::Detail::UseRoot(before);
    ASSERT_EQ(walledOff.size(), 1u);
    EXPECT_NE(walledOff[0].find(": zone \"far_end\" at Shed (x 2, y 0)" + AWAY + "; the trigger \"find_it\" waits for it"), std::string::npos)
        << walledOff[0];
    EXPECT_EQ(walledOff[0].rfind("zones.json:", 0), 0u) << walledOff[0];
    EXPECT_EQ(open, Texts{});
}

TEST_F(MapChecksTest, SomebodyWhoWatchesAWallNeverSeesThePlayer) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 110, "texture": "Chief", "name": "Guard", "sightRange": 3, "sightDirection": "Right"},
        {"id": 111, "texture": "Chief"},
        {"id": 112, "texture": "Chief", "name": "Scout", "sightRange": 3, "sightDirection": "Right", "movement": {"type": "WANDER"}},
        {"id": 113, "texture": "Chief", "name": "Lookout", "sightRange": 3, "sightDirection": "Left"}]})");
    f.Connections("");
    auto watching = [&](const std::string& props) {
        f.Map("S", "0,0,0\n", props + "\n");
        return Warnings("S");
    };
    const std::string blind = "S_props.csv:1: NPC 110 \"Guard\": looks Right at a wall, so they never see the player";
    EXPECT_EQ(watching("110,999,-1"), Texts{blind});
    EXPECT_EQ(watching("110,111,-1"),                  // somebody who always stands there
              Texts{"S_props.csv:1: NPC 110 \"Guard\": looks Right at NPC 111 \"Chief\", so they never see the player"});
    EXPECT_EQ(watching("-1,-1,110"),
              Texts{"S_props.csv:1: NPC 110 \"Guard\": looks Right off the map, so they never see the player"});
    EXPECT_EQ(watching("999,113,-1"),
              Texts{"S_props.csv:1: NPC 113 \"Lookout\": looks Left at a wall, so they never see the player"});
    EXPECT_EQ(watching("110,-1,999"), Texts{});        // one cell is enough
    EXPECT_EQ(watching("110,300,-1"), Texts{});        // an item can be picked up
    EXPECT_EQ(watching("112,999,-1"), Texts{});        // somebody who walks about looks elsewhere later
    EXPECT_EQ(watching("111,999,-1"), Texts{});        // no sightRange
}

TEST_F(MapChecksTest, SomebodyWhoWatchesTheWayInSeesThePlayer) {
    f.Data("npcs.json", R"({"npcs": [{"id": 110, "texture": "Chief", "name": "Guard", "sightRange": 3, "sightDirection": "Right"}]})");
    f.Map("S", "0,0,0\n", "110,990,-1\n");   // a door right in front
    const std::string blind = "S_props.csv:1: NPC 110 \"Guard\": looks Right at a wall, so they never see the player";
    const auto watching = [&] {
        std::vector<std::string> found;
        for (const auto& text : Warnings("S"))
            if (text.find("never see") != std::string::npos) found.push_back(text);
        return found;
    };
    f.Connections("");
    EXPECT_EQ(watching(), Texts{blind});
    f.Connections("X 0 0 -> S 1 0\n");   // the player arrives there
    EXPECT_EQ(watching(), Texts{});
    f.Connections("");
    f.Data("triggers.json", R"({"triggers": [{"id": "t", "then": [{"warp": "S 1 0"}]}]})");
    EXPECT_EQ(watching(), Texts{});
    f.Data("triggers.json", R"({"triggers": []})");
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    MapChecks::MapSet maps(catalog, StartPosition{"S", 1, 0});   // or a new game begins there
    for (const auto& d : MapChecks::Warnings("S", {}, maps)) EXPECT_EQ(d.text.find("never see"), std::string::npos) << d.text;
}

TEST_F(MapChecksTest, AnEmptySightDirectionIsDownAsInTheGame) {
    f.Data("npcs.json", R"({"npcs": [{"id": 110, "texture": "Chief", "name": "Guard", "sightRange": 3, "sightDirection": ""}]})");
    f.Connections("");
    f.Map("S", "0\n0\n", "110\n999\n");
    EXPECT_EQ(Warnings("S"),
              Texts{"S_props.csv:1: NPC 110 \"Guard\": looks Down at a wall, so they never see the player"});
}
