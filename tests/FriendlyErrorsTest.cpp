#include <gtest/gtest.h>

#include "ContentTools.hpp"
#include "FriendlyErrors.hpp"
#include "MapChecks.hpp"
#include "MapFixture.hpp"
#include "MapPreview.hpp"
#include "NpcRules.hpp"
#include "PngIO.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"

#include <nlohmann/json.hpp>

namespace {

// What a person who never opened a JSON file shouldn't have to read.
::testing::AssertionResult IsPlain(const std::string& message, const std::string& plain) {
    if (plain == message) return ::testing::AssertionFailure() << "no plain version of: " << message;
    for (const char* jargon : {"{", "}", "[", "]", ".json", "NPC ", "visibleIf", "then[", "expected", "_item", "_flag"})
        if (plain.find(jargon) != std::string::npos)
            return ::testing::AssertionFailure() << "\"" << jargon << "\" in: " << plain << "\n  (from: " << message << ")";
    return ::testing::AssertionSuccess();
}

}  // namespace

TEST(FriendlyErrorsTest, EveryCheckNpcsMessageHasAPlainVersion) {
    InitDatabasesOnce();
    ContentTools::GameRuleSet game;   // The Finals' rules: clues, situations and screens too
    // One entry for each thing CheckNpcs (ParseNpcRules and the rules' parsers) can say.
    const auto npcs = nlohmann::json::parse(R"({"npcs": [
        {"id": 1, "action": "GIVE_ITEM"},
        {"id": 2, "flagToShow": "x"},
        {"id": 3, "looks": 5},
        {"id": 4, "looks": [5]},
        {"id": 5, "dialogue": 5},
        {"id": 6, "dialogue": [5]},
        {"id": 7, "dialogue": [{"lines": [5]}]},
        {"id": 8, "dialogue": [{"lines": ["Hello."], "say": 1}]},
        {"id": 9, "dialogue": "no_such_conversation"},
        {"id": 10, "visibleIf": [5]},
        {"id": 11, "visibleIf": [{"nope": 1}]},
        {"id": 12, "visibleIf": [{"flag": 5}]},
        {"id": 13, "visibleIf": [{"all": 5}]},
        {"id": 14, "visibleIf": [{"any": [{"has_item": "Nothing"}]}]},
        {"id": 15, "visibleIf": [{"not": {"situation": "nowhere"}}]},
        {"id": 16, "then": [{"nope": 1}]},
        {"id": 17, "then": [{"give_item": "Nothing"}]},
        {"id": 18, "then": [{"give_item": 5}]},
        {"id": 19, "then": [{"set_flag": []}]},
        {"id": 20, "then": [{"say": 5}]},
        {"id": 21, "then": [{"warp": 5}]},
        {"id": 22, "then": [{"warp": "Nowhere 1 2"}]},
        {"id": 23, "then": [{"shop": 5}]},
        {"id": 24, "then": [{"add_clue": "no_such_clue"}]},
        {"id": 25, "then": [{"open_screen": "no_such_screen"}]},
        {"id": 26, "then": [{"if": [], "say": 1}]},
        {"id": 27, "then": [{"if": []}]},
        {"id": 28, "then": [{"if": [{"flag": 1}], "then": [{"give_item": "Nothing"}], "else": [{"nope": 1}]}]},
        {"id": 29, "looks": [{"if": [{"case_outcome": 5}], "texture": "Chief"}]},
        {"id": 30, "dialogue": [{"if": [{"has_clue": "no_such_clue"}], "lines": ["Hm."]}]},
        {"id": 31, "then": 5}
    ]})");
    const auto messages = CheckNpcs(npcs, game.Get());
    ASSERT_GE(messages.size(), 31u);   // each entry is wrong at least once
    FriendlyErrors::Words words;
    words.person = [](int id) { return id == 17 ? std::string("Janitor") : std::string(); };
    for (const auto& m : messages) EXPECT_TRUE(IsPlain(m, FriendlyErrors::Plain(m, words)));

    // A file without people in it.
    const auto none = CheckNpcs(nlohmann::json::array(), game.Get());
    ASSERT_EQ(none.size(), 1u);
    EXPECT_EQ(FriendlyErrors::Plain(none[0]), "The file has no list of people in it");

    // A few in full: the place said as what it does, the problem as what to do.
    EXPECT_EQ(FriendlyErrors::Plain("npcs.json: NPC 17: then[0]: give_item: unknown item \"Nothing\" (not in items.json)", words),
              "Janitor: after talking, step 1, \"give item\": there is no item called \"Nothing\": add it to the items first, "
              "or choose one that is there");
    EXPECT_EQ(FriendlyErrors::Plain("npcs.json: NPC 9: dialogue: start_dialogue: no dialogue \"x\" in dialogues.json"),
              "Person 9: what they say: there is no conversation called \"x\"");
    EXPECT_EQ(FriendlyErrors::Plain("npcs.json: NPC 12: visibleIf[0]: flag: expected a name, got 5"),
              "Person 12: when they are there, condition 1, the condition \"flag\": it needs a name");
    EXPECT_EQ(FriendlyErrors::Plain("npcs.json: NPC 30: dialogue[0].if[0]: has_clue: no clue \"x\" in clues.json"),
              "Person 30: what they say, entry 1, its condition 1, the condition \"has clue\": there is no clue called \"x\"");
    EXPECT_EQ(FriendlyErrors::Plain("npcs.json: NPC 1: \"action\" was replaced by then"),
              "Person 1: it is written the old way (\"action\"), which the game doesn't read any more: set what happens "
              "after talking again");

    // A message it doesn't know is kept as it was.
    EXPECT_EQ(FriendlyErrors::Plain("NTUT_props.csv:3:4: an unused door"), "NTUT_props.csv:3:4: an unused door");
}

TEST(FriendlyErrorsTest, EveryZoneErrorHasAPlainVersion) {
    Fixture f;
    f.Data("zones.json", R"({"zones": [
  {"id": "outside", "map": "T", "x": 3, "y": 2, "w": 2},
  {"id": "in_a_wall", "map": "T", "x": 3, "y": 2},
  {"id": "nowhere", "map": "Tt", "x": 0, "y": 0},
  {"id": "far", "map": "Somewhere_else", "x": 0, "y": 0}]})");
    f.Build("T");
    MapChecks::MapSet maps(f.catalog);
    const auto errors = MapChecks::ZoneErrors(maps);
    ASSERT_EQ(errors.size(), 4u);
    for (const auto& e : errors) EXPECT_TRUE(IsPlain(e.text, FriendlyErrors::Plain(e.text)));
    EXPECT_EQ(FriendlyErrors::Plain(errors[0].text),
              "The zone \"outside\" goes past the edge of T: make it smaller, or move it onto the map");
    EXPECT_EQ(FriendlyErrors::Plain(errors[1].text),
              "The zone \"in_a_wall\" can never be entered: the player can't stand on any of its cells");
    EXPECT_EQ(FriendlyErrors::Plain(errors[2].text),
              "The zone \"nowhere\" is on a map called \"Tt\", but there is no such map; did you mean \"T\"?");
    // As --check writes them, with the file and line first.
    EXPECT_EQ(FriendlyErrors::Plain("zones.json:5: " + errors[3].text),
              "The zone \"far\" is on a map called \"Somewhere_else\", but there is no such map");
}

TEST(FriendlyErrorsTest, EverythingWalledOffHasAPlainVersion) {
    Fixture f;
    f.Map("R", "0,0,0,0,0,0\n0,0,0,0,0,0\n", "-1,999,103,104,300,7\n990,999,-1,-1,-1,-1\n");
    f.Connections("X 0 0 -> R 0 0\nR 0 0 -> X 1 1\n");
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"set_flag": "x"}]},
                                     {"id": 104, "texture": "Chief", "name": "Porter", "dialogue": [{"lines": ["Hm."]}]}]})");
    f.Data("zones.json", R"({"zones": [{"id": "fuse_box", "map": "R", "x": 2, "y": 1, "w": 2}]})");
    f.Data("triggers.json", R"({"triggers": [
        {"id": "fit_fuse", "on": "ZoneEntered", "zone": "fuse_box", "then": []},
        {"id": "desk", "on": "PropExamined", "map": "R", "x": 5, "y": 0, "then": []},
        {"id": "lamp", "on": "PropExamined", "map": "R", "x": 5, "y": 0, "then": []},
        {"id": "floor", "on": "PropExamined", "map": "R", "x": 5, "y": 1, "then": []},
        {"id": "hello", "on": "NpcTalkedTo", "npc": 104, "then": []},
        {"id": "far", "on": "PropExamined", "map": "R", "x": 9, "y": 0, "then": []}]})");
    f.Build("R");
    MapChecks::MapSet maps(f.catalog);
    FriendlyErrors::Words words;
    words.person = [](int id) { return id == 104 ? std::string("Porter") : std::string(); };
    words.thing = [](const std::string&, int id) { return id == 7 ? std::string("filing cabinet") : std::string(); };
    std::vector<std::string> plain;
    for (const auto& e : MapChecks::ReachErrors(maps)) {
        EXPECT_TRUE(IsPlain(e.text, FriendlyErrors::Plain(e.text, words)));
        plain.push_back(FriendlyErrors::Plain(e.text, words));
        // As --check writes them, with the file and line first.
        EXPECT_EQ(FriendlyErrors::Plain("R_props.csv:1: " + e.text, words), plain.back());
    }
    const std::string away = " can't be reached: the player can't get there from where they come in";
    EXPECT_EQ(plain, (std::vector<std::string>{
                         "The trigger \"far\" waits at 9,0, which is past the edge of R",
                         "The person at 2,0 on R" + away, "Porter at 3,0 on R" + away + ". The trigger \"hello\" waits for it",
                         "The item at 4,0 on R" + away,
                         "The filing cabinet at 5,0 on R" + away + ". The triggers \"desk\" and \"lamp\" wait for it",
                         "The cell at 5,1 on R" + away + ". The trigger \"floor\" waits for it",
                         "The zone \"fuse_box\" on R" + away + ". The trigger \"fit_fuse\" waits for it"}));
}

TEST(FriendlyErrorsTest, ADoorBehindAWallHasAPlainVersion) {
    const std::string walled = "connections.txt:4: S 3 0 -> My Room 1 0: the player can't walk to S 3 0 from where they enter";
    EXPECT_EQ(FriendlyErrors::Plain(walled + ", and nothing else leads to My Room 1 0"),
              "The way from S to My Room at 3,0 can't be reached: the player can't walk there from where they come in, and "
              "nothing else leads where it goes");
    EXPECT_EQ(FriendlyErrors::Plain(walled + ", but My Room can be reached another way"),
              "The way from S to My Room at 3,0 can't be reached: the player can't walk there from where they come in. My Room "
              "can be reached another way");
}

TEST(FriendlyErrorsTest, EveryRealMapWarningHasAPlainVersion) {
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    ASSERT_TRUE(errors.empty());
    PngIO images;
    const auto warps = ContentTools::ReadWarps(ResourcePaths::Root(), nullptr);
    int seen = 0;
    for (const auto& map : ContentTools::MapNames(ResourcePaths::Root())) {
        if (map.rfind("GENERATED_", 0) == 0) continue;
        for (const auto& d : MapPreview::Build(map, catalog, images, warps).diagnostics) {
            ++seen;
            EXPECT_TRUE(IsPlain(d.text, FriendlyErrors::Plain(d.text))) << map;
        }
    }
    EXPECT_GT(seen, 10);   // draw order, doors, music and the culling margin are all there today
}

TEST(FriendlyErrorsTest, MapWarningsNameThingsAsThePaletteDoes) {
    FriendlyErrors::Words words;
    words.person = [](int id) { return id == 103 ? std::string("Chief") : std::string(); };
    words.thing = [](const std::string& kind, int id) {
        return kind == "tile" ? "floor" : id == 88 ? "filing cabinet" : id == 7 ? "student card" : "";
    };
    auto plain = [&](const std::string& m) { return FriendlyErrors::Plain(m, words); };
    EXPECT_EQ(plain("draw order of tile 19 (x 0, y 0) and prop 88 (x 2, y 0) depends on where the camera is; the image "
                    "shows the order seen from prop 88"),
              "The floor at 0,0 and the filing cabinet at 2,0 overlap: which one is drawn on top changes as the camera "
              "moves. Move one of them a little apart");
    EXPECT_EQ(plain("draw order of prop 88 (x 1, y 1) and prop 5 (x 2, y 1): equal z 0.5: the game may draw either on top"),
              "The filing cabinet at 1,1 and the prop at 2,1 overlap at the same depth: the game may draw either one on top");
    EXPECT_EQ(plain("NTUT_props.csv:34: door (990) at NTUT (x 42, y 33) = line 34, field 43: no warp starts next to it, so "
                    "it does nothing"),
              "The door at 42,33 on NTUT leads nowhere: no warp starts next to it. Join it to a map with the Warp tool, or "
              "take it away");
    EXPECT_EQ(plain("bgm_mapping.json:1: no music for church: walking in from level changes the music to DEFAULT"),
              "church has no music of its own: walking in from level, the default music plays");
    EXPECT_EQ(plain("props.json: prop 88 (Cabinet.png): 396 world units from its centre to its edge, more than the 383 "
                    "the game keeps drawn off-screen; it pops in at the screen edge"),
              "The filing cabinet is so big that it can pop into view at the edge of the screen");
    EXPECT_EQ(plain("NPC 103 \"Chief\" at Hall (x 3, y 4) = line 5, field 4: the player can't get to it from where they enter"),
              "Chief at 3,4 on Hall can't be reached: the player can't get there from where they come in");
    EXPECT_EQ(plain("item 7 Card at Hall (x 1, y 1) = line 2, field 2: the player can't get to it from where they enter"),
              "The student card at 1,1 on Hall can't be reached: the player can't get there from where they come in");
    EXPECT_EQ(plain("warp Hall (x 1, y 2) -> Yard (x 3, y 4): there is no way back: no warps lead from Yard to Hall"),
              "There is no way back from Yard to Hall: no warp in Yard leads back");
}

TEST(FriendlyErrorsTest, EndingsAreSaidInWords) {
    EXPECT_EQ(FriendlyErrors::Plain("story.json: ending \"gone\": nothing leads to it"),
              "The ending \"gone\" never happens: nothing leads to it yet. Choose when it happens in Endings");
    EXPECT_EQ(FriendlyErrors::Plain("story.json: ending \"gone\": can never be shown: nothing that leads to it can happen (NPC 105 (Chief) on Far then)"),
              "The ending \"gone\" can never happen: the player can't get to what leads to it, or what it asks for never holds");
    EXPECT_EQ(FriendlyErrors::Plain("story.json: ending \"gone\": may have only its title to show: every page has an \"if\" that may not hold"),
              "The ending \"gone\" may have only its title to show: give a page words for \"otherwise\", or one that is always shown");
    EXPECT_EQ(FriendlyErrors::Plain("story.json: ending \"gone\": has only its title to show: no page"),
              "The ending \"gone\" has only its title to show: write a page for it");
    EXPECT_EQ(FriendlyErrors::Plain("story.json: ending \"gone\": page 2 has no words yet"),
              "The ending \"gone\" has nothing on page 2 yet: write what the player reads there");
    EXPECT_EQ(FriendlyErrors::Plain("story.json: ending \"gone\": never comes from NPC 103 (Chief) on T then: \"a\" always ends the game before it there"),
              "The ending \"gone\" never comes from one of its places: another ending always ends the game first there. Look at \"Where it happens\" in Endings");
    EXPECT_EQ(FriendlyErrors::Plain("story.json: ending \"gone\": never comes from NPC 103 (Chief) on T then: their conversation always takes the player to another map first"),
              "The ending \"gone\" never comes from one of its places: the conversation there always takes the player to another map first. Look at \"Where it happens\" in Endings");
}

TEST(FriendlyErrorsTest, TriggersArePlacesToo) {
    EXPECT_EQ(FriendlyErrors::Plain("triggers.json: trigger \"first_clue\": then[1]: add_clue: no clue \"x\" in clues.json"),
              "The trigger \"first_clue\": what it does, step 2, \"add clue\": there is no clue called \"x\"");
    EXPECT_EQ(FriendlyErrors::Plain("triggers.json: trigger \"t\": if[0]: unknown condition \"flg\""),
              "The trigger \"t\": when it may happen, condition 1: \"flg\" isn't a condition the game knows");
}

TEST(FriendlyErrorsTest, SomebodyWatchingAWallIsSaidInWords) {
    FriendlyErrors::Words words;
    words.person = [](int id) { return id == 133 ? std::string("Lookout") : std::string(); };
    const std::string message = "NPC 133 \"Lookout\": looks Left at a wall, so they never see the player";
    const std::string plain = "Lookout is looking left, straight into a wall, so they never see the player. Turn them towards open floor";
    EXPECT_EQ(FriendlyErrors::Plain(message, words), plain);
    EXPECT_EQ(FriendlyErrors::Plain("maze_props.csv:6: " + message, words), plain);
}

TEST(FriendlyErrorsTest, SomebodyWatchingAPersonOrOffTheMapIsSaidInWords) {
    FriendlyErrors::Words words;
    words.person = [](int id) { return id == 133 ? std::string("Lookout") : id == 111 ? std::string("Porter") : std::string(); };
    const std::string start = "NPC 133 \"Lookout\": looks Left ", never = ", so they never see the player";
    EXPECT_EQ(FriendlyErrors::Plain(start + "at NPC 111 \"Porter\"" + never, words),
              "Lookout is looking left, straight at Porter, who always stands there, so they never see the player. "
              "Turn them towards open floor");
    EXPECT_EQ(FriendlyErrors::Plain(start + "off the map" + never, words),
              "Lookout is looking left, off the edge of the map, so they never see the player. Turn them towards open floor");
}

TEST(FriendlyErrorsTest, AWayThatCantBeUsedIsSaidInWords) {
    const std::string warp = "connections.txt:1: Room1 7 8 -> Room2 5 2: ";
    const auto plain = [&](const std::string& why) { return FriendlyErrors::Plain(warp + why); };
    const std::string again = ". Take it away with Remove in the Warp tool's list, then join the two maps again";
    EXPECT_EQ(plain("there is no map \"Room2\"; did you mean \"Room1\"?"),
              "The way from Room1 to Room2 leads nowhere: there is no map called \"Room2\". Did you mean \"Room1\"? Take it away with Remove in the Warp tool's list");
    EXPECT_EQ(plain("there is no map \"Room2\""),
              "The way from Room1 to Room2 leads nowhere: there is no map called \"Room2\". Take it away with Remove in the Warp tool's list");
    EXPECT_EQ(plain("never used, because line 4 starts from the same cell and replaces it"),
              "The way from Room1 to Room2 is never used: another one starts from the same place, 7,8 on Room1. "
              "Take one of them away with Remove in the Warp tool's list");
    for (const char* raw : {"connections.txt: missing, so no door leads anywhere", "connections.txt:3: expected \"src x y -> dst x y\""})
        EXPECT_NE(FriendlyErrors::Plain(raw), raw);
    EXPECT_EQ(plain("5 2 is outside Room2, which is 4x4 cells (x 0-3, y 0-3)"),
              "The way from Room1 to Room2 can't be used: 5,2 is past the edge of Room2" + again);
    EXPECT_EQ(plain("Room1 7 8 is the door (990) itself; use the walkable cell in front of it, where the player stands: 7 7"),
              "The way from Room1 to Room2 can't be used: it starts on the door itself, not in front of it" + again);
    EXPECT_EQ(plain("Room1 7 8 is not walkable (prop 999 WALL), so the warp can never trigger"),
              "The way from Room1 to Room2 can't be used: nobody can stand at 7,8 on Room1" + again);
    EXPECT_EQ(plain("Room1 7 8 has no door (990) next to it, so the warp can never trigger"),
              "The way from Room1 to Room2 can't be used: there is no door next to 7,8 on Room1" + again);
    EXPECT_EQ(plain("it lands on a cell that is not walkable (prop 999 WALL)"),
              "The way from Room1 to Room2 ends where nobody can stand, at 5,2 on Room2" + again);
}
