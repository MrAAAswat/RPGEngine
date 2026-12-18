// MapChecks::Warnings: mistakes that break nothing but are probably not meant.
#include "MapChecks.hpp"
#include "ContentTools.hpp"
#include "MapFixture.hpp"

namespace {

class MapChecksTest : public ::testing::Test {
protected:
    // "file:line: text" for each warning seen from `map`.
    std::vector<std::string> Warnings(const std::string& map) {
        std::vector<std::string> errors, out;
        const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
        MapChecks::MapSet maps(catalog);
        for (const auto& d : MapChecks::Warnings(map, ContentTools::ReadWarps(f.Root(), nullptr), maps)) {
            EXPECT_FALSE(d.error);
            out.push_back(d.file.substr(d.file.find_last_of('/') + 1) + ":" + std::to_string(d.line) + ": " + d.text);
        }
        return out;
    }
    using Texts = std::vector<std::string>;
    Fixture f;
};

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
    EXPECT_EQ(Warnings("R"), (Texts{"R_props.csv:1: NPC 103 \"Help!\" at R (x 2, y 0) = line 1, field 3: the player can't get to it from where they enter",
                                    "R_props.csv:1: item 300 Card at R (x 3, y 0) = line 1, field 4: the player can't get to it from where they enter"}));
    // A conditional NPC in the way can go, an item can be picked up, and 24 is talked across.
    f.Map("R", "0,0,0,0,0\n0,0,0,0,0\n", "-1,104,300,24,103\n990,999,999,999,-1\n");
    EXPECT_EQ(Warnings("R"), Texts{});
    // Nothing to say, or not staying there: nobody misses them.
    f.Map("R", "0,0,0,0,0\n0,0,0,0,0\n", "-1,999,105,106,-1\n990,999,-1,-1,-1\n");
    EXPECT_EQ(Warnings("R"), Texts{});
    // A warp effect is another way in.
    f.Data("triggers.json", R"({"triggers": [{"id": "t", "then": [{"if": [], "then": [{"warp": "R 4 1"}]}]}]})");
    f.Map("R", "0,0,0,0,0\n0,0,0,0,0\n", "-1,999,103,300,-1\n990,999,-1,-1,-1\n");
    EXPECT_EQ(Warnings("R"), Texts{});
    // Nowhere to enter: nothing to judge.
    f.Map("Lone", "0,0\n", "103,-1\n");
    EXPECT_EQ(Warnings("Lone"), Texts{});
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
