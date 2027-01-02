// Play scripts and the runner, against a fake game (no window).
#include "GameInput.hpp"
#include "LookAtPage.hpp"
#include "MapViewerModel.hpp"
#include "PlayScript.hpp"
#include "Playtest.hpp"
#include "ResourcePaths.hpp"
#include "StoryScript.hpp"
#include <filesystem>
#include <fstream>
#include <utility>
#include <gtest/gtest.h>

using json = nlohmann::json;
using Kind = PlayCommand::Kind;
using Util::Keycode;
namespace fs = std::filesystem;

// ---- Parsing ----

TEST(PlayScriptTest, ParsesEveryCommand) {
    const auto script = ParsePlayScript(R"(# a comment
wait 30
press Z
press up X        # two keys
hold Down LShift 12
walk Left 3
wait_until state OVERWORLD
wait_until dialogue "Hi # there" max 90
expect flags.met_ta1 true
expect items.StudentCard 1
expect map level
dump after_talk
flag met_ta1
give StudentCard 2
warp level 16 21
do {"give_item": "Axe_Item"}
do [{"say": "a # b"}, {"set_flag": "x"}]
quit
)",
                                        "t.play");
    ASSERT_TRUE(script.errors.empty()) << script.errors[0];
    const auto& c = script.commands;
    ASSERT_EQ(c.size(), 17u);

    EXPECT_EQ(c[0].kind, Kind::WAIT);
    EXPECT_EQ(c[0].count, 30);
    EXPECT_EQ(c[0].line, 2);
    EXPECT_EQ(c[1].keys, std::vector<Keycode>{Keycode::Z});
    EXPECT_EQ(c[2].keys, (std::vector<Keycode>{Keycode::UP, Keycode::X}));
    EXPECT_EQ(c[3].kind, Kind::HOLD);
    EXPECT_EQ(c[3].keys, (std::vector<Keycode>{Keycode::DOWN, Keycode::LSHIFT}));
    EXPECT_EQ(c[3].count, 12);
    EXPECT_EQ(c[4].kind, Kind::WALK);
    EXPECT_EQ(c[4].keys, std::vector<Keycode>{Keycode::LEFT});
    EXPECT_EQ(c[4].count, 3);
    EXPECT_EQ(c[5].path, "state");
    EXPECT_EQ(c[5].value, "OVERWORLD");
    EXPECT_EQ(c[5].count, 600);
    EXPECT_EQ(c[6].value, "Hi # there");
    EXPECT_EQ(c[6].count, 90);
    EXPECT_EQ(c[7].value, true);
    EXPECT_EQ(c[8].value, 1);
    EXPECT_EQ(c[9].value, "level");
    EXPECT_EQ(c[10].name, "after_talk");
    for (int i = 11; i <= 15; ++i) EXPECT_EQ(c[i].kind, Kind::DO);
    EXPECT_EQ(c[11].value, json::parse(R"({"set_flag": "met_ta1"})"));
    EXPECT_EQ(c[12].value, json::parse(R"({"give_item": {"item": "StudentCard", "count": 2}})"));
    EXPECT_EQ(c[13].value, json::parse(R"({"warp": "level 16 21"})"));
    EXPECT_EQ(c[14].value, json::parse(R"({"give_item": "Axe_Item"})"));
    EXPECT_EQ(c[15].value, json::parse(R"([{"say": "a # b"}, {"set_flag": "x"}])"));
    EXPECT_EQ(c[16].kind, Kind::QUIT);
}

TEST(PlayScriptTest, PlayIsTheLastCommand) {
    const auto ok = ParsePlayScript("press Z\nplay\n# a comment after it is fine\n", "t.play");
    ASSERT_TRUE(ok.errors.empty()) << ok.errors[0];
    EXPECT_EQ(ok.commands.back().kind, Kind::PLAY);
    const auto after = ParsePlayScript("play\nwait 1\n", "t.play");
    ASSERT_EQ(after.errors.size(), 1u);
    EXPECT_EQ(after.errors[0], "t.play:2: nothing can come after play (line 1): the player has the game then");
    const auto words = ParsePlayScript("play now\n", "t.play");
    ASSERT_EQ(words.errors.size(), 1u);
    EXPECT_EQ(words.errors[0], "t.play:1: expected: play (nothing after it)");
}

TEST(PlayScriptTest, ErrorsNameTheFileAndLine) {
    const auto script =
        ParsePlayScript("wait\npress Q9\nwalk North 2\njump\nwarp level x 3\nexpect state\ndo set_flag\ndo 3\n", "s.play");
    EXPECT_TRUE(script.commands.empty());
    EXPECT_EQ(script.errors, (std::vector<std::string>{
                                 "s.play:1: expected: wait FRAMES",
                                 "s.play:2: unknown key \"Q9\"",
                                 "s.play:3: expected: walk Up|Down|Left|Right TILES",
                                 "s.play:4: unknown command \"jump\"",
                                 "s.play:5: expected: warp MAP X Y",
                                 "s.play:6: expected: expect PATH VALUE",
                                 "s.play:7: expected: do {effect} or do [effects] (JSON)",
                                 "s.play:8: expected: do {effect} or do [effects]",
                             }));
}

TEST(PlayScriptTest, AMissingFileIsAnError) {
    const auto script = LoadPlayScript("does/not/exist.play");
    ASSERT_EQ(script.errors.size(), 1u);
    EXPECT_NE(script.errors[0].find("cannot open"), std::string::npos);
}

TEST(PlayScriptTest, KeyNames) {
    EXPECT_EQ(KeyFromName("z"), Keycode::Z);
    EXPECT_EQ(KeyFromName("Up"), Keycode::UP);
    EXPECT_EQ(KeyFromName("esc"), Keycode::ESCAPE);
    EXPECT_EQ(KeyFromName("Enter"), Keycode::RETURN);
    EXPECT_EQ(KeyFromName("5"), Keycode::NUM_5);
    EXPECT_EQ(KeyFromName("0"), Keycode::NUM_0);
    EXPECT_FALSE(KeyFromName("F13").has_value());
}

TEST(PlayScriptTest, LookupStatePath) {
    const json state = {{"state", "OVERWORLD"}, {"flags", {{"a", true}}}, {"x", 3}};
    EXPECT_EQ(LookupStatePath(state, "state"), "OVERWORLD");
    EXPECT_EQ(LookupStatePath(state, "flags.a"), true);
    EXPECT_TRUE(LookupStatePath(state, "flags.b").is_null());
    EXPECT_TRUE(LookupStatePath(state, "x.y").is_null());
    EXPECT_TRUE(LookupStatePath(state, "nothing").is_null());
}

// ---- The runner, against a fake game ----

namespace {

// A player on a grid: holding a direction key starts a 4-frame step (the grid
// position changes when the step starts, as in Character). Row y = 5 is a wall.
class FakeGame : public PlaytestHost {
public:
    int x = 0, y = 0;
    int stepFrames = 0;
    std::string state = "OVERWORLD";
    std::vector<json> done;
    std::vector<std::string> screenshots;
    int missingPixels = 0;
    std::string doError;
    json render;   // App's "render": what the map drew this frame; none if null

    void Update(const InputSource& in) {
        if (stepFrames > 0) {
            --stepFrames;
            return;
        }
        int dy = in.IsKeyPressed(Keycode::DOWN) ? 1 : in.IsKeyPressed(Keycode::UP) ? -1 : 0;
        if (dy != 0 && y + dy != 5) {
            y += dy;
            stepFrames = 3;
        }
        if (in.IsKeyDown(Keycode::Z)) state = state == "OVERWORLD" ? "DIALOGUE" : "OVERWORLD";
    }

    json Snapshot() const override {
        json j = {{"state", state}, {"map", "test"}, {"x", x}, {"y", y}, {"moving", stepFrames > 0}};
        if (!render.is_null()) j["render"] = render;
        return j;
    }
    bool SaveScreenshot(const std::string& path, int& missingTexturePixels) override {
        screenshots.push_back(path);
        missingTexturePixels = missingPixels;
        return true;
    }
    std::string Do(const json& effects) override {
        done.push_back(effects);
        return doError;
    }
    std::vector<std::string> CheckMap(const std::string& map) override {
        checkedMaps.push_back(map);
        return mapProblems;
    }
    std::vector<std::string> checkedMaps, mapProblems;
};

// A temp folder for the running test alone. ctest runs every test in a process
// of its own, several at once, and each removes its folder when it is done.
fs::path OwnFolder() {
    const auto* test = ::testing::UnitTest::GetInstance()->current_test_info();
    return fs::temp_directory_path() / (std::string("rpgengine_") + test->test_suite_name() + "_" + test->name() + "_" +
                                        std::to_string(MapViewerModel::CurrentProcessId()));
}

class PlaytestTest : public ::testing::Test {
protected:
    FakeGame game;
    std::unique_ptr<Playtest> run;
    fs::path out = OwnFolder();

    void SetUp() override { fs::create_directories(out); }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(out, ec);
    }

    void Start(const std::string& text) {
        auto script = ParsePlayScript(text, "t.play");
        ASSERT_TRUE(script.errors.empty()) << script.errors[0];
        run = std::make_unique<Playtest>(std::move(script), out.u8string());
    }

    // Runs frames as main() does (update, then EndFrame) until the script ends.
    // Returns the keys held in each frame, as a string per frame ("", "Z", ...).
    std::vector<std::string> RunAll(int maxFrames = 1000) {
        std::vector<std::string> held;
        for (int i = 0; i < maxFrames && !run->Finished(); ++i) {
            std::string keys;
            for (auto [key, name] : {std::pair{Keycode::Z, "Z"}, {Keycode::DOWN, "D"}, {Keycode::UP, "U"}})
                if (run->IsKeyPressed(key)) keys += name;
            if (i > 0) held.push_back(keys);   // frame 0 is App::Start: no script keys yet
            game.Update(*run);
            run->EndFrame(game);
        }
        return held;
    }
};

}  // namespace

TEST_F(PlaytestTest, PressHoldsForOneFrameThenReleases) {
    Start("press Z\npress Z\nwait 2");
    EXPECT_EQ(RunAll(), (std::vector<std::string>{"Z", "", "Z", "", "", ""}));
    EXPECT_EQ(game.state, "OVERWORLD");   // pressed twice: dialogue opened and closed
    EXPECT_EQ(run->Failures(), 0);
}

TEST_F(PlaytestTest, KeyDownIsOnlyTheFirstFrameOfAHold) {
    Start("hold Z 5");
    RunAll();
    EXPECT_EQ(game.state, "DIALOGUE");   // toggled once, not five times
}

TEST_F(PlaytestTest, HoldThenRelease) {
    Start("hold Down 3");
    EXPECT_EQ(RunAll(), (std::vector<std::string>{"D", "D", "D", ""}));
}

TEST_F(PlaytestTest, FrameTimeIsFixed) {
    Start("wait 1");
    EXPECT_FLOAT_EQ(run->DeltaMs(), 1000.0f / 60.0f);
}

TEST_F(PlaytestTest, WalkMovesExactlyNTilesAndWaitsForTheStepToEnd) {
    Start("walk Down 3\nexpect y 3\nexpect moving false");
    RunAll();
    EXPECT_EQ(game.y, 3);
    EXPECT_EQ(run->Failures(), 0) << run->Report().back();
}

TEST_F(PlaytestTest, WalkIntoAWallStopsTheRun) {
    Start("walk Down 8\nexpect y 8");
    RunAll(2000);
    EXPECT_TRUE(run->Finished());
    EXPECT_EQ(run->Failures(), 1);   // the walk; the expect never runs
    EXPECT_NE(run->Report().back().find("moved 4 of 8 tiles"), std::string::npos) << run->Report().back();
}

TEST_F(PlaytestTest, WaitUntilWaitsForTheValue) {
    Start("hold Down 2\nwait_until moving false max 30\nexpect y 1");
    RunAll();
    EXPECT_EQ(run->Failures(), 0) << run->Report().back();
}

TEST_F(PlaytestTest, WaitUntilTimesOut) {
    Start("wait_until state SHOP max 10\nexpect state OVERWORLD");
    const auto frames = RunAll();
    EXPECT_EQ(run->Failures(), 1);
    EXPECT_EQ(frames.size(), 10u);
    EXPECT_NE(run->Report().back().find("still \"OVERWORLD\" after 10 frames"), std::string::npos);
}

TEST_F(PlaytestTest, FailedExpectationsAreCountedAndTheScriptGoesOn) {
    Start("expect state SHOP\nexpect flags.x true\nexpect state OVERWORLD\nexpect flags.x null");
    RunAll();
    EXPECT_TRUE(run->Finished());
    EXPECT_EQ(run->Failures(), 2);
    ASSERT_EQ(run->Report().size(), 4u);
    EXPECT_EQ(run->Report()[0], "t.play:1: expect state SHOP: FAILED: is \"OVERWORLD\"");
    EXPECT_EQ(run->Report()[2], "t.play:3: expect state OVERWORLD: OK");
}

TEST_F(PlaytestTest, EffectCommandsGoToTheGameAndTakeAFrameEach) {
    Start("flag met_ta1\ngive StudentCard 2\nwarp level 16 21\ndo {\"add_clue\": \"x\"}");
    const auto frames = RunAll();
    EXPECT_EQ(frames.size(), 4u);
    ASSERT_EQ(game.done.size(), 4u);
    EXPECT_EQ(game.done[2], json::parse(R"({"warp": "level 16 21"})"));
    EXPECT_EQ(game.done[3], json::parse(R"({"add_clue": "x"})"));
    EXPECT_EQ(run->Failures(), 0);
}

TEST_F(PlaytestTest, AFailedEffectStopsTheRun) {
    game.doError = "only in the overworld";
    Start("warp nowhere 1 1\nexpect state OVERWORLD");
    RunAll();
    EXPECT_EQ(run->Failures(), 1);
    EXPECT_EQ(run->Report().size(), 1u);
}

TEST_F(PlaytestTest, DumpWritesTheStateAndAScreenshot) {
    Start("walk Down 1\ndump step");
    RunAll();
    std::ifstream f(out / "step.json");
    ASSERT_TRUE(f.is_open());
    json j;
    f >> j;
    EXPECT_EQ(j["y"], 1);
    EXPECT_GT(j["frame"].get<int>(), 0);
    ASSERT_EQ(game.screenshots.size(), 1u);
    EXPECT_EQ(fs::u8path(game.screenshots[0]), out / "step.png");
}

TEST_F(PlaytestTest, QuitEndsTheRun) {
    Start("quit\nexpect state SHOP");
    RunAll();
    EXPECT_TRUE(run->Finished());
    EXPECT_EQ(run->Failures(), 0);
}

TEST_F(PlaytestTest, PlayHandsTheKeyboardBack) {
    Start("press Z\nplay");
    EXPECT_EQ(RunAll(), (std::vector<std::string>{"Z", ""}));
    EXPECT_TRUE(run->Finished());
    EXPECT_TRUE(run->HandedOver());
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_FALSE(run->IsKeyPressed(Keycode::Z));   // nothing left held for the player
    ASSERT_FALSE(run->Report().empty());
    EXPECT_EQ(run->Report().back(), "t.play:2: play: the player has the game now");

    Start("quit");
    RunAll();
    EXPECT_FALSE(run->HandedOver());
}

TEST_F(PlaytestTest, ALoggedErrorFailsTheRunAndIsReportedOnce) {
    Start("wait 2");
    run->Logged("items.json: could not open");   // while the game starts, before any frame
    for (int i = 0; i < 37; ++i) run->Logged("no such image:\nUI/x.png");
    RunAll();
    EXPECT_EQ(run->Failures(), 2);   // one for each text, however often it came
    EXPECT_EQ(run->Report(), (std::vector<std::string>{
                                 "the game logged an error: items.json: could not open",
                                 "the game logged an error: no such image: UI/x.png (37 times)",
                             }));
}

TEST_F(PlaytestTest, TheRunnersOwnMessagesDontCountTwice) {
    Start("expect state SHOP");
    RunAll();
    run->Logged("[play] " + run->Report().back());
    EXPECT_EQ(run->Failures(), 1);
    EXPECT_EQ(run->Report().size(), 1u);
}

TEST_F(PlaytestTest, ErrorsAfterPlayDontCount) {
    Start("play");
    RunAll();
    ASSERT_TRUE(run->HandedOver());
    run->Logged("something the player ran into");
    EXPECT_EQ(run->Failures(), 0);
}

TEST(GameInputTest, AScriptReplacesTheKeyboardAndFrameTime) {
    Playtest run(ParsePlayScript("press Z", "t.play"), ".");
    FakeGame game;
    EXPECT_FALSE(GameInput::IsScripted());
    GameInput::SetSource(&run);
    run.EndFrame(game);   // the script's first frame: Z down
    EXPECT_TRUE(GameInput::IsScripted());
    EXPECT_TRUE(GameInput::IsKeyDown(Keycode::Z));
    EXPECT_TRUE(GameInput::IsKeyPressed(Keycode::Z));
    EXPECT_FALSE(GameInput::IsKeyPressed(Keycode::X));
    EXPECT_FLOAT_EQ(GameInput::DeltaMs(), 1000.0f / 60.0f);
    GameInput::SetSource(nullptr);
    EXPECT_FALSE(GameInput::IsScripted());
}

TEST(MissingTextureTest, CountsOnlyTheMissingTexturePink) {
    const std::vector<unsigned char> pixels = {
        255, 0,   220, 255,   // the pattern's pink
        202, 0,   174, 255,   // a darker shade of it
        30,  0,   26,  255,   // its near-black squares: not counted
        255, 0,   0,   255,   // red
        255, 255, 255, 255,   // white
        200, 40,  200, 255,   // a purple with green in it
    };
    EXPECT_EQ(CountMissingTexturePixels(pixels.data(), pixels.size() / 4), 2);
}

TEST_F(PlaytestTest, ADumpShowingAMissingTextureFails) {
    game.missingPixels = Playtest::MISSING_TEXTURE_LIMIT + 1;
    Start("dump broken");
    RunAll();
    EXPECT_EQ(run->Failures(), 1);
    game.missingPixels = Playtest::MISSING_TEXTURE_LIMIT;
    Start("dump fine");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
}

// What the map drew this frame (App's Snapshot "render") is checked like any state.
TEST_F(PlaytestTest, RenderCountsCanBeExpected) {
    game.render = {{"tiles", 375}, {"npcs", 11}, {"drawn", 506}, {"objects", 3702}, {"drawCalls", 520}};
    Start("expect render.npcs 11\nexpect render.tiles 375\nexpect render.drawn 507\nexpect render.drawCalls 520");
    RunAll();
    EXPECT_EQ(run->Failures(), 1);
    std::string report;
    for (const auto& line : run->Report()) report += line + "\n";
    EXPECT_NE(report.find("render.drawn"), std::string::npos) << report;
    EXPECT_NE(report.find("506"), std::string::npos) << report;
}

// ---- Talking: talk, interact, answer, settle ----

TEST(PlayScriptTest, ParsesTalkInteractAnswerAndSettle) {
    const auto script = ParsePlayScript("talk 119\ninteract 3 4\nanswer \"Yes # sure\"\nanswer No thanks\nsettle\nsettle max 90\n", "t.play");
    ASSERT_TRUE(script.errors.empty()) << script.errors[0];
    const auto& c = script.commands;
    ASSERT_EQ(c.size(), 6u);
    EXPECT_EQ(c[0].kind, Kind::TALK);
    EXPECT_EQ(c[0].value, 119);
    EXPECT_EQ(c[1].kind, Kind::INTERACT);
    EXPECT_EQ(c[1].value, json::parse("[3, 4]"));
    EXPECT_EQ(c[2].kind, Kind::ANSWER);
    EXPECT_EQ(c[2].name, "Yes # sure");   // a JSON string keeps its '#'
    EXPECT_EQ(c[3].name, "No thanks");
    EXPECT_EQ(c[4].kind, Kind::SETTLE);
    EXPECT_EQ(c[4].count, 600);
    EXPECT_EQ(c[5].count, 90);

    const auto bad = ParsePlayScript("talk\ninteract 1\nanswer\nanswer \"open\nsettle soon\n", "s.play");
    EXPECT_EQ(bad.errors, (std::vector<std::string>{"s.play:1: expected: talk NPC_ID", "s.play:2: expected: interact X Y",
                                                    "s.play:3: expected: answer TEXT",
                                                    "s.play:4: expected: answer TEXT (a quoted one is JSON: \"Yes.\")",
                                                    "s.play:5: expected: settle [max FRAMES]"}));
}

namespace {

// A game whose dialogues are lines, then choices; a trigger can open another
// one a few frames after one closes, and an NPC can be walking up.
class TalkingGame : public PlaytestHost {
public:
    std::string state = "OVERWORLD";
    std::vector<std::string> lines, choices, picked;
    std::vector<std::string> after;   // choices shown at once after one is picked (the next question)
    int cursor = 0;
    int nextIn = 0;   // overworld frames until the next dialogue opens; 0: none
    std::vector<std::string> nextLines, nextChoices;
    int walkingUp = 0;   // overworld frames until an NPC who saw the player arrives
    std::vector<int> talkedTo;
    std::vector<std::pair<int, int>> used;
    std::vector<bool> pages;   // an ending's pages still to come, the one shown first: whether it ends the game
    std::vector<bool> first;   // those a new game starts with

    void ShowPages(std::vector<bool> over) {
        pages = std::move(over);
        state = "SCREEN";
    }
    void Open(std::vector<std::string> l, std::vector<std::string> c = {}) {
        lines = std::move(l);
        choices = std::move(c);
        cursor = 0;
        state = "DIALOGUE";
    }
    void Update(const InputSource& in) {
        if (state == "TITLE") {
            if (!in.IsKeyDown(Keycode::Z)) return;
            state = "OVERWORLD";
            if (!first.empty()) ShowPages(first);
            return;
        }
        if (state == "SCREEN") {
            if (!in.IsKeyDown(Keycode::Z) || pages.empty()) return;
            const bool over = pages.front();
            pages.erase(pages.begin());
            if (pages.empty()) state = over ? "TITLE" : "OVERWORLD";
            return;
        }
        if (state == "OVERWORLD") {
            if (walkingUp > 0 && --walkingUp == 0) Open({"I saw you."});
            else if (nextIn > 0 && --nextIn == 0) Open(nextLines, nextChoices);
            return;
        }
        if (!lines.empty()) {
            if (in.IsKeyDown(Keycode::Z)) lines.erase(lines.begin());
        } else if (!choices.empty()) {
            if (in.IsKeyDown(Keycode::DOWN) && cursor + 1 < static_cast<int>(choices.size())) ++cursor;
            if (in.IsKeyDown(Keycode::UP) && cursor > 0) --cursor;
            if (in.IsKeyDown(Keycode::Z)) {
                picked.push_back(choices[static_cast<size_t>(cursor)]);
                choices = std::exchange(after, {});
                cursor = 0;
            }
        }
        if (lines.empty() && choices.empty()) state = "OVERWORLD";
    }

    json Snapshot() const override {
        json j = {{"state", state}, {"choices", json::array()}, {"choice", nullptr}, {"approaching", walkingUp > 0}};
        if (state == "SCREEN" && !pages.empty()) j["screen"] = {{"name", "ending"}, {"title", "Home"}, {"over", static_cast<bool>(pages.front())}};
        else if (state == "SCREEN") j["screen"] = {{"name", "notebook"}};   // a screen of the game's own
        if (state == "DIALOGUE" && lines.empty()) {
            j["choices"] = choices;
            if (!choices.empty()) j["choice"] = choices[static_cast<size_t>(cursor)];
        }
        return j;
    }
    bool SaveScreenshot(const std::string&, int& missing) override {
        missing = 0;
        return true;
    }
    std::string Do(const json&) override { return ""; }
    std::vector<std::string> CheckMap(const std::string&) override { return {}; }
    std::string Talk(int npc) override {
        if (npc == 99) return "NPC 99 isn't on test now";
        talkedTo.push_back(npc);
        Open({"Hello."}, {"Who are you?", "Bye."});
        return "";
    }
    std::string Interact(int x, int y) override {
        used.push_back({x, y});
        Open({"A folder."});
        return "";
    }
};

class TalkTest : public ::testing::Test {
protected:
    TalkingGame game;
    std::unique_ptr<Playtest> run;
    fs::path out = OwnFolder();

    void SetUp() override { fs::create_directories(out); }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(out, ec);
    }
    void Start(const std::string& text) {
        auto script = ParsePlayScript(text, "t.play");
        ASSERT_TRUE(script.errors.empty()) << script.errors[0];
        run = std::make_unique<Playtest>(std::move(script), out.u8string());
    }
    int RunAll(int maxFrames = 2000) {
        int frames = 0;
        for (; frames < maxFrames && !run->Finished(); ++frames) {
            game.Update(*run);
            run->EndFrame(game);
        }
        return frames;
    }
    bool Reported(const std::string& part) const {
        for (const auto& line : run->Report())
            if (line.find(part) != std::string::npos) return true;
        return false;
    }
};

}  // namespace

// The scripts the Studio writes start a new game, which may be over at once: they stop with its page up.
TEST_F(TalkTest, TheStudiosScriptsCanStartOnAGameOver) {
    StoryEnding gone;
    gone.id = "gone";
    std::string error;
    const std::string situation = StoryScript::Write(ResourcePaths::Root(), "Test", "x", "", StorySearch::Way(), StoryScript::Ending::PLAY, error);
    for (const std::string& script : {situation, LookAtPage::Script(gone, {}, LookAtPage::End::PLAY, true)}) {
        SCOPED_TRACE(script);
        for (const std::vector<bool>& first : {std::vector<bool>{true}, {false, true}}) {
            game = TalkingGame();
            game.state = "TITLE";
            game.first = first;
            Start(script);
            RunAll();
            EXPECT_EQ(run->Failures(), 0) << run->Report().back();
            EXPECT_EQ(game.pages, std::vector<bool>{true});   // the one that ends it is up
        }
    }
    game = TalkingGame();   // and on one that isn't
    game.state = "TITLE";
    Start(situation);
    RunAll();
    EXPECT_EQ(run->Failures(), 0) << run->Report().back();
    EXPECT_EQ(game.state, "OVERWORLD");
}

TEST_F(TalkTest, SettleClosesDialoguesUntilNothingIsAboutToHappen) {
    game.Open({"One.", "Two."});
    game.nextLines = {"A trigger speaks."};
    game.nextIn = 2;   // opens two overworld frames after the first closes
    Start("settle");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_EQ(game.state, "OVERWORLD");
    EXPECT_EQ(game.nextIn, 0);   // the trigger's dialogue opened, and was closed too
    EXPECT_TRUE(Reported("settle: OK"));

    game.walkingUp = 10;   // nothing on screen, but someone is coming
    Start("settle");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_EQ(game.walkingUp, 0);
    EXPECT_EQ(game.state, "OVERWORLD");
}

// Pages after which the player goes on are gone through as lines are; one that ends the game is
// where the script stops pressing, with the page still up.
TEST_F(TalkTest, SettleGoesThroughEndingsUntilTheGameIsOver) {
    game.ShowPages({false, false});
    Start("settle\nexpect state OVERWORLD");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_EQ(game.state, "OVERWORLD");

    game.ShowPages({false, true, true});
    Start("settle\nexpect state SCREEN\nexpect screen.over true");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_EQ(game.pages.size(), 2u);
    EXPECT_TRUE(Reported("the game is over (\"Home\")"));
}

// A page after which the player goes on can open while a script waits: as somebody walks up, say.
TEST_F(TalkTest, WaitingGoesThroughPagesThatGoOn) {
    game.ShowPages({false});
    game.nextLines = {"Well?"};
    game.nextChoices = {"No.", "Yes."};
    game.nextIn = 2;
    Start("answer Yes.");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_EQ(game.picked, std::vector<std::string>{"Yes."});

    game.nextIn = 0;
    game.walkingUp = 3;
    game.ShowPages({false, false});
    Start("wait_until state DIALOGUE max 60\npress Z\nexpect state OVERWORLD");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
}

// Once the game is over nothing more comes: a script that waits says which ending it was.
TEST_F(TalkTest, WaitingAtAGameOverNamesTheEnding) {
    for (const char* text : {"answer Yes.", "wait_until state DIALOGUE max 30"}) {
        game.ShowPages({true});
        Start(text);
        RunAll();
        EXPECT_EQ(run->Failures(), 1) << text;
        EXPECT_TRUE(Reported("the game is over (\"Home\")")) << text;
        EXPECT_EQ(game.pages.size(), 1u) << text;   // the page is still up
    }
    Start("wait_until screen.over true max 30");   // it may be what the script waits for
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
}

TEST_F(TalkTest, SettleStillStopsAtAScreenOfTheGames) {
    game.ShowPages({});
    Start("settle");
    RunAll();
    EXPECT_EQ(run->Failures(), 1);
    EXPECT_TRUE(Reported("the game is in SCREEN"));
}

TEST_F(TalkTest, SettlePicksTheChoiceUnderTheCursorAndSaysSo) {
    game.Open({"Well?"}, {"Yes.", "No."});
    Start("settle");
    RunAll();
    EXPECT_EQ(game.picked, std::vector<std::string>{"Yes."});
    EXPECT_TRUE(Reported("picked \"Yes.\" of [\"Yes.\",\"No.\"]"));
}

TEST_F(TalkTest, SettleGivesUpAfterItsFrames) {
    game.Open(std::vector<std::string>(100, "Blah."));
    Start("settle max 20\nexpect state OVERWORLD");
    RunAll();
    EXPECT_EQ(run->Failures(), 1);   // it stopped the run: the expect after it didn't run
    EXPECT_TRUE(Reported("still DIALOGUE after 20 frames (run stopped)"));
}

TEST_F(TalkTest, AnswerMovesToTheChoiceAndPicksIt) {
    game.Open({"Well?", "Choose."}, {"Yes.", "No.", "Maybe # so."});
    Start("answer \"Maybe \\u0023 so.\"\nsettle");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_EQ(game.picked, std::vector<std::string>{"Maybe # so."});

    game.nextLines = {"Later."};
    game.nextChoices = {"Here.", "There."};
    game.nextIn = 5;   // a dialogue about to open: answer waits for it
    Start("answer There.");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_EQ(game.picked.back(), "There.");
}

TEST_F(TalkTest, AnswersInARowAreEachANewPress) {
    game.Open({}, {"Show a clue.", "Bye."});
    game.after = {"A seal", "Never mind."};   // the next list comes in the frame the first is picked
    Start("answer \"Show a clue.\"\nanswer \"A seal\"\nsettle");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_EQ(game.picked, (std::vector<std::string>{"Show a clue.", "A seal"}));
}

TEST_F(TalkTest, AnswerStopsTheRunWhenTheChoiceIsNotThere) {
    game.Open({}, {"Yes.", "No."});
    Start("answer Perhaps.");
    RunAll();
    EXPECT_EQ(run->Failures(), 1);
    EXPECT_TRUE(Reported("the choices are [\"Yes.\",\"No.\"] (run stopped)"));
}

TEST_F(TalkTest, TalkAndInteractGoToTheGame) {
    Start("talk 5\nanswer Bye.\ninteract 3 4\nsettle");
    RunAll();
    EXPECT_EQ(run->Failures(), 0);
    EXPECT_EQ(game.talkedTo, std::vector<int>{5});
    EXPECT_EQ(game.picked, std::vector<std::string>{"Bye."});
    EXPECT_EQ(game.used, (std::vector<std::pair<int, int>>{{3, 4}}));

    Start("talk 99\nsettle");
    RunAll();
    EXPECT_EQ(run->Failures(), 1);
    EXPECT_TRUE(Reported("NPC 99 isn't on test now (run stopped)"));
}
