// Play scripts to a situation of the story (StoryScript), on The Finals. That
// the game passes them is checked by running them (CI's story step, and
// docs/CONTENT.md); here, what is written.
#include "ContentTools.hpp"
#include "MapFixture.hpp"
#include "ResourcePaths.hpp"
#include "Story.hpp"
#include "StoryScript.hpp"
#include "TestHelpers.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <sstream>

using json = nlohmann::json;

namespace {

const StoryScript::Written& Checks() {
    static const StoryScript::Written written = [] {
        InitDatabasesOnce();
        return StoryScript::ForGame(StoryScript::Ending::CHECK);
    }();
    return written;
}

std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

bool Has(const std::vector<std::string>& lines, const std::string& line) {
    return std::find(lines.begin(), lines.end(), line) != lines.end();
}

}  // namespace

TEST(StoryScriptTest, EverySituationReachedWithoutAScreenHasAScript) {
    const auto& w = Checks();
    EXPECT_EQ(w.scripts.size(), 13u);
    for (const char* ending : {"solved", "not_enough", "wrong_one"}) {   // only an accusation reaches them
        ASSERT_TRUE(w.missing.count(ending)) << ending;
        EXPECT_NE(w.missing.at(ending).find("doesn't play it"), std::string::npos) << w.missing.at(ending);
    }
    EXPECT_EQ(w.missing.size(), 3u);
}

TEST(StoryScriptTest, SealExplainedScriptSetsItsPath) {
    const auto& w = Checks();
    ASSERT_TRUE(w.scripts.count("seal_explained"));
    const auto lines = Lines(w.scripts.at("seal_explained"));
    // The clerk, shown the unbroken seal, says the professor sealed it.
    const auto talk = std::find(lines.begin(), lines.end(), "talk 142");
    ASSERT_NE(talk, lines.end());
    const auto seal = std::find(talk, lines.end(), "answer \"An unbroken seal\"");
    EXPECT_NE(seal, lines.end());
    // The folder is examined (where the seal comes from) before the clerk sees it.
    EXPECT_LT(std::find(lines.begin(), lines.end(), "talk 143"), talk);
    // It says what passing it doesn't show: that a player could walk there.
    EXPECT_EQ(lines[3], "# It warps and never walks, so it doesn't prove that a place can be reached on foot.");
    // A new game first; every step settles; it ends checking what the game holds.
    EXPECT_EQ(lines[4], "wait_until state TITLE max 600");
    EXPECT_TRUE(Has(lines, "expect modules.story.reached [\"case_assigned\",\"sent_to_ntut\",\"on_campus\","
                           "\"folder_examined\",\"clerk_questioned\",\"seal_explained\"]"));
    EXPECT_TRUE(Has(lines, "expect flags.questioned_exam_clerk true"));
    EXPECT_EQ(lines.back(), "dump reached");
    for (size_t i = 0; i + 1 < lines.size(); ++i)
        if (lines[i].rfind("talk ", 0) == 0 || lines[i].rfind("interact ", 0) == 0 || lines[i].rfind("warp ", 0) == 0) {
            size_t j = i + 1;
            while (j < lines.size() && lines[j].rfind("answer ", 0) == 0) ++j;
            ASSERT_LT(j, lines.size());
            EXPECT_EQ(lines[j], "settle") << "after line " << i + 1 << ": " << lines[i];
        }
}

TEST(StoryScriptTest, AWayHasOnlyTheStepsItNeeds) {
    InitDatabasesOnce();
    SearchScreen screen;
    ContentTools::GameRuleSet rules(&screen);
    const StoryIndex index = rules.Story();
    StorySearch::Setup setup = ContentTools::SearchSetup(rules, screen, index);
    setup.ways = true;
    const auto r = StorySearch::Run(setup);
    ASSERT_TRUE(r.ways.count("case_assigned"));
    const auto& way = r.ways.at("case_assigned");
    // From the start: go to the Chief's office and take the case file. The search's
    // own way took every step that couldn't matter as well (24 of them).
    ASSERT_EQ(way.actions.size(), 2u);
    EXPECT_EQ(way.actions[0].kind, StorySearch::Action::Kind::WARP);
    EXPECT_EQ(way.actions[0].map, "StartLab");
    EXPECT_EQ(way.actions[1].kind, StorySearch::Action::Kind::TALK);
    EXPECT_EQ(way.actions[1].npc, 116);
    EXPECT_GT(way.steps, way.actions.size());
    EXPECT_EQ(way.flags, (std::map<std::string, bool>{{"took_case_file", true}}));
    EXPECT_EQ(way.modules.at("story"), json::parse(R"({"reached": ["case_assigned"]})"));
    EXPECT_TRUE(way.modules.count("triggers"));   // the game saves its once-only triggers there too

    // The way to on_campus has the axe for the trees and the Chief's card for the
    // roadblock, and leaves out the gang boss whom the Chief's words read.
    ASSERT_TRUE(r.ways.count("on_campus"));
    std::vector<std::string> done;
    for (const auto& a : r.ways.at("on_campus").actions) done.push_back(a.text);
    EXPECT_TRUE(Has(done, "pick up Axe_Item at FirstRoute 18,4"));
    EXPECT_TRUE(Has(done, "talk to Chief (NPC 119) on StartLab") || Has(done, "talk to NPC 119 on StartLab"));
    EXPECT_FALSE(Has(done, "talk to NPC 128 on woodB1"));
}

TEST(StoryScriptTest, APlayScriptEndsWithThePlayer) {
    InitDatabasesOnce();
    StorySearch::Way way;
    StorySearch::Action talk;
    talk.kind = StorySearch::Action::Kind::TALK;
    talk.map = "StartLab";
    talk.npc = 119;
    talk.said = {"Yes # sir", "Say \"no\""};
    talk.text = "talk to NPC 119 on StartLab";
    way.actions = {talk};
    std::string error;
    const std::string script =
        StoryScript::Write(ResourcePaths::Root(), "The Finals", "x", "", way, StoryScript::Ending::PLAY, error);
    EXPECT_EQ(error, "");
    const auto lines = Lines(script);
    EXPECT_EQ(lines.back(), "play");
    EXPECT_TRUE(Has(lines, "answer \"Yes \\u0023 sir\""));   // a '#' would start a comment
    EXPECT_TRUE(Has(lines, "answer \"Say \\\"no\\\"\""));
    EXPECT_EQ(StoryScript::FileName("seal_explained"), "seal_explained.play");
}

// The search doesn't keep which `once` endings were shown, so the script doesn't ask.
TEST(StoryScriptTest, AskForWhatTheStoryReachedNotForTheEndingsShown) {
    InitDatabasesOnce();
    StorySearch::Way way;
    way.modules["story"] = json::parse(R"({"reached": ["a", "b"]})");
    way.modules["other"] = json::parse(R"({"x": 1})");
    std::string error;
    const auto lines = Lines(StoryScript::Write(ResourcePaths::Root(), "Test", "b", "", way, StoryScript::Ending::CHECK, error));
    EXPECT_EQ(error, "");
    EXPECT_TRUE(Has(lines, R"(expect modules.story.reached ["a","b"])"));
    EXPECT_TRUE(Has(lines, R"(expect modules.other {"x":1})"));
}

TEST(StoryScriptTest, TheScriptStandsWhereAPersonReallySees) {
    Fixture f;
    f.Data("npcs.json", R"({"npcs": [{"id": 110, "texture": "Chief", "sightRange": 4, "sightDirection": "Right"}]})");
    f.Connections("X 0 0 -> S 3 0\n");   // a door lands behind the wall
    f.Map("S", "0,0,0,0,0\n", "110,999,-1,-1,-1\n");
    f.WritePngs();
    StorySearch::Action action;
    action.map = "S";
    action.npc = 110;
    const auto script = [&](StorySearch::Action::Kind kind, std::string& error) {
        action.kind = kind;
        StorySearch::Way way;
        way.actions = {action};
        return StoryScript::Write(f.Root(), "Test", "x", "", way, StoryScript::Ending::PLAY, error);
    };
    // Behind the wall nobody is watched: the landing itself will do to stand on.
    std::string error;
    EXPECT_TRUE(Has(Lines(script(StorySearch::Action::Kind::WARP, error)), "warp S 3 0"));
    EXPECT_EQ(error, "");
    // And there is nowhere to be seen from.
    EXPECT_EQ(script(StorySearch::Action::Kind::SEEN, error), "");
    EXPECT_EQ(error, "no cell on S that NPC 110 sees");
}

TEST(StoryScriptTest, TheScriptDoesntStandBehindWhatIsInTheWayNow) {
    Fixture f;
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "visibleIf": [{"flag": "x"}]},
        {"id": 110, "texture": "Chief", "sightRange": 4, "sightDirection": "Right"}]})");
    f.Connections("");
    f.WritePngs();
    StorySearch::Action action;
    action.map = "S";
    action.npc = 110;
    action.kind = StorySearch::Action::Kind::SEEN;
    StorySearch::Way way;
    way.actions = {action};
    const auto script = [&](const std::string& props, std::string& error) {
        f.Map("S", "0,0,0,0,0\n", props + "\n");
        error.clear();
        return StoryScript::Write(f.Root(), "Test", "x", "", way, StoryScript::Ending::PLAY, error);
    };
    std::string error;
    for (const char* props : {"110,300,-1,-1,-1", "110,103,-1,-1,-1"}) {   // an item, somebody who can be away
        EXPECT_EQ(script(props, error), "") << props;
        EXPECT_EQ(error, "no cell on S that NPC 110 sees") << props;
    }
    // In front of it is as good as ever.
    EXPECT_TRUE(Has(Lines(script("110,-1,300,-1,-1", error)), "warp S 1 0"));
    EXPECT_EQ(error, "");
}
