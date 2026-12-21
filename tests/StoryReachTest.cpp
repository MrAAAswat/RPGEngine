// What a player can ever get to, and the checks built on it.
#include "Casebook.hpp"
#include "ContentTools.hpp"
#include "MapFixture.hpp"
#include "StoryReach.hpp"
#include "TestHelpers.hpp"

using Lines = std::vector<std::string>;

class StoryReachTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        RegisterEngineRules(rules, screen);
        RegisterCasebookRules(rules, casebook);
        // T (NPC 103, item 300) joins X (nobody); Far is joined to nothing.
        f.Map("Far", "0,0\n", "105,-1\n");
        f.Data("npcs.json", R"({"npcs": [
            {"id": 103, "texture": "Chief", "dialogue": "ask", "then": [{"set_flag": "met"}]},
            {"id": 105, "texture": "Chief", "then": [{"set_flag": "far"}]}]})");
        f.Data("dialogues.json", R"({"dialogues": [{"id": "ask", "start": "a", "nodes": {
            "a": {"lines": ["?"], "choices": [{"text": "1", "goto": "b"}, {"text": "2", "if": [{"flag": "far"}], "goto": "c"}],
                  "present": {"letter": "d", "default": "a"}},
            "b": {"lines": ["!"], "then": [{"set_flag": "asked"}]},
            "c": {"lines": ["!"], "then": [{"set_flag": "never"}]},
            "d": {"lines": ["!"], "then": [{"add_clue": "answer"}]}}}]})");
        f.Data("zones.json", R"({"zones": [{"id": "corner", "map": "X", "x": 0, "y": 0}]})");
        f.Data("triggers.json", R"({"triggers": [
            {"id": "1", "on": "ZoneEntered", "zone": "corner", "if": [{"flag": "asked"}], "then": [{"add_clue": "letter"}]},
            {"id": "2", "on": "MapEntered", "map": "Far", "then": [{"add_clue": "nowhere"}]},
            {"id": "3", "on": "FlagChanged", "flag": "never", "then": [{"add_clue": "nothing"}]}]})");
    }
    StoryReach Find() { return StoryReach::Find(f.Root(), "T", rules, "clue"); }

    Fixture f;
    RecordingScreen screen;
    Rules rules;
    Casebook casebook;
};

TEST_F(StoryReachTest, FollowsMapsPeopleTalkAndTriggers) {
    const StoryReach r = Find();
    EXPECT_EQ(r.maps, (std::set<std::string>{"T", "X"}));
    EXPECT_EQ(r.npcs, std::set<int>{103});
    EXPECT_TRUE(r.Got("flag", "met"));
    EXPECT_TRUE(r.Got("flag", "asked"));     // a choice
    EXPECT_TRUE(r.Got("clue", "letter"));    // then a zone on the other map
    EXPECT_TRUE(r.Got("clue", "answer"));    // then the letter shown to 103
    EXPECT_TRUE(r.Got("item", "Card"));      // lies on T
}

TEST_F(StoryReachTest, WhatNothingLeadsToIsOutOfReach) {
    const StoryReach r = Find();
    EXPECT_FALSE(r.Got("flag", "never"));
    EXPECT_FALSE(r.Got("clue", "nowhere"));
    EXPECT_FALSE(r.Got("clue", "nothing"));
    EXPECT_FALSE(r.Possible({{{"flag", "never"}}}, rules));
    EXPECT_FALSE(r.Possible({{{"any", {{{"flag", "never"}}, {{"flag", "far"}}}}}}, rules));
    EXPECT_TRUE(r.Possible({{{"any", {{{"flag", "never"}}, {{"flag", "met"}}}}}}, rules));
    EXPECT_TRUE(r.Possible({{{"not", {{"flag", "met"}}}}}, rules));
    EXPECT_TRUE(r.Possible({{{"not_flag", "met"}}}, rules));
}

TEST_F(StoryReachTest, PickingAChoiceHasEffectsToo) {
    f.Data("dialogues.json", R"({"dialogues": [{"id": "d", "start": "a", "nodes": {"a": {"lines": "Well?", "choices": [
        {"text": "Yes.", "then": [{"set_flag": "agreed"}]}, {"text": "No.", "if": {"flag": "never"}, "then": [{"set_flag": "refused"}]}]}}}]})");
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "d"}]})");
    const StoryReach r = Find();
    EXPECT_TRUE(r.Got("flag", "agreed"));
    EXPECT_FALSE(r.Got("flag", "refused"));
}

TEST_F(StoryReachTest, AWarpEffectOpensAMap) {
    f.Data("triggers.json", R"({"triggers": [{"id": "1", "on": "FlagChanged", "flag": "met", "then": [{"warp": "Far 1 0"}]}]})");
    const StoryReach r = Find();
    EXPECT_TRUE(r.maps.count("Far"));
    EXPECT_TRUE(r.Got("flag", "never"));   // 105 is there, so the second choice can appear
}

// The real case: every clue can be found, and the culprit accused and proved.
TEST_F(StoryReachTest, TheCaseCanBeSolved) {
    ContentTools::GameRuleSet set;
    const auto reach = set.Reach();
    EXPECT_EQ(set.Definition().CheckStory(set.Get(), reach), Lines{});

    StoryReach poor = reach;
    poor.got.erase({"clue", "red_ink"});
    poor.got.erase({"flag", "questioned_professor"});
    poor.got.erase({"screen", "accusation"});
    EXPECT_EQ(set.Definition().CheckStory(set.Get(), poor),
              (Lines{"clues.json: clue \"red_ink\": the player can never get it",
                     "case.json: the case can't be solved: nothing opens the screen \"accusation\"",
                     "case.json: the case can't be solved: the culprit \"professor\" can never be accused",
                     "case.json: the case can't be solved: the player can never get the proof \"red_ink\""}));
}
