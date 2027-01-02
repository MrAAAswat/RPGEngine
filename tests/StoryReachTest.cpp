// What a player can ever get to, and the checks built on it.
#include "Casebook.hpp"
#include "ContentTools.hpp"
#include "Endings.hpp"
#include "MapFixture.hpp"
#include "Story.hpp"
#include "StoryIndex.hpp"
#include "StoryReach.hpp"
#include "TestHelpers.hpp"

#include <algorithm>

using json = nlohmann::json;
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

// The flag of being seen comes only from somebody who can see the player from where they stand.
TEST_F(StoryReachTest, SomebodyWhoSeesNobodyNeverSetsTheirFlag) {
    const auto spotted = [&](const std::string& props, const std::string& more = "") {
        f.Map("T", "0,0,0,0\n", props + "\n");
        f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "sightRange": 3, "sightDirection": "Right", "flagOnInteract": "spotted")" + more + "}]}");
        return Find().Got("flag", "spotted");
    };
    EXPECT_TRUE(spotted("103,-1,-1,-1"));
    EXPECT_FALSE(spotted("103,999,-1,-1"));   // a wall in front of them
    EXPECT_FALSE(spotted("-1,-1,-1,103"));    // the map ends there
    EXPECT_TRUE(spotted("103,999,103,-1"));   // the same person at another place
    EXPECT_TRUE(spotted("103,999,-1,-1", R"(, "movement": {"type": "WANDER"})"));   // looks elsewhere later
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
    const std::string real = ResourcePaths::Detail::UseRoot(f.Root());   // where the game looks for the map
    const StoryReach r = Find();
    ResourcePaths::Detail::UseRoot(real);
    EXPECT_TRUE(r.maps.count("Far"));
    EXPECT_TRUE(r.Got("flag", "never"));   // 105 is there, so the second choice can appear
}

// Each node is walked once a pass, not once for every way to it: a conversation
// where every topic offers all the others, or with thirty choices in a row whose
// two ways meet again, has more ways than can be walked.
TEST_F(StoryReachTest, AConversationWithManyWaysThroughItEnds) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "d"}]})");
    json topics = json::object(), choices = json::object();
    for (int i = 0; i < 12; ++i) {
        json& node = topics["n" + std::to_string(i)] = {{"lines", "?"}, {"then", {{{"set_flag", "topic" + std::to_string(i)}}}}};
        for (int j = 0; j < 12; ++j) node["choices"].push_back({{"text", "?"}, {"goto", "n" + std::to_string(j)}});
    }
    f.Data("dialogues.json", json{{"dialogues", {{{"id", "d"}, {"start", "n0"}, {"nodes", topics}}}}}.dump());
    EXPECT_TRUE(Find().Got("flag", "topic11"));

    for (int i = 0; i < 30; ++i) {
        const std::string n = std::to_string(i), next = "n" + std::to_string(i + 1);
        choices["n" + n] = {{"lines", "?"}, {"choices", {{{"text", "1"}, {"goto", "l" + n}}, {{"text", "2"}, {"goto", "r" + n}}}}};
        choices["l" + n] = choices["r" + n] = {{"lines", "!"}, {"goto", next}};
    }
    choices["n30"] = {{"lines", "!"}, {"then", {{{"set_flag", "through"}}}}};
    f.Data("dialogues.json", json{{"dialogues", {{{"id", "d"}, {"start", "n0"}, {"nodes", choices}}}}}.dump());
    EXPECT_TRUE(Find().Got("flag", "through"));
}

// A conversation that only an effect starts is walked in every pass too: here
// its second choice appears only after what comes later in the first.
TEST_F(StoryReachTest, AStartedConversationIsWalkedAgain) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"start_dialogue": "d"}, {"set_flag": "later"}]}]})");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "d", "start": "a", "nodes": {
        "a": {"lines": "?", "choices": [{"text": "1", "if": [{"flag": "later"}], "then": [{"set_flag": "found"}]}, {"text": "2"}]}}}]})");
    EXPECT_TRUE(Find().Got("flag", "found"));
}

// What a kind gives is where its ArgSpec says it is, whatever the key.
TEST_F(StoryReachTest, AThingIsGivenUnderTheKindsOwnKey) {
    rules.AddEffect("hand_out", [](GameContext&, const json&, EffectResult&) {}, nullptr);
    rules.Describe("hand_out", {"hands a clue out", "{\"name\": \"clue_id\", \"by\": N}", "clue", KindInfo::Use::SETS,
                                ArgSpec::Object({ArgSpec::Name("clue").Key("name"), ArgSpec::Integer(1).Key("by")})});
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"hand_out": {"name": "receipt", "by": 1}}]}]})");
    EXPECT_TRUE(Find().Got("clue", "receipt"));
}

// A game.json that can't be read names no map to start on: none is looked for (and no error logged about "_props.csv").
TEST_F(StoryReachTest, WithoutAStartThereIsNoMapWithoutAName) {
    const auto reach = StoryReach::Find(f.Root(), "", rules, "clue");
    EXPECT_EQ(reach.maps.count(""), 0u);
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

// story.json: a situation is reached once its "after" are and its "when" can
// hold; triggers on SituationReached and the condition "situation" follow it.
TEST_F(StoryReachTest, SituationsAreReachedWhenTheirAfterAndWhenCanBe) {
    const char* text = R"({"situations": [
        {"id": "asked", "after": ["met"], "when": [{"flag": "asked"}]},
        {"id": "met", "when": {"flag": "met"}},
        {"id": "far", "when": [{"flag": "far"}]},
        {"id": "after_far", "after": "far"},
        {"id": "start"}]})";
    f.Data("story.json", text);
    f.Data("triggers.json", R"({"triggers": [
        {"id": "1", "on": "SituationReached", "situation": "asked", "then": [{"add_clue": "letter"}]},
        {"id": "2", "on": "SituationReached", "situation": "after_far", "then": [{"add_clue": "nowhere"}]},
        {"id": "3", "on": "MapEntered", "if": [{"situation": "start"}], "then": [{"add_clue": "nothing"}]}]})");
    Story story;
    story.ReadIds(json::parse(text));
    RegisterStoryRules(rules, story);
    const StoryReach r = Find();
    EXPECT_TRUE(r.Got("situation", "met"));
    EXPECT_TRUE(r.Got("situation", "asked"));   // after one later in the file
    EXPECT_TRUE(r.Got("situation", "start"));   // no "when": at once
    EXPECT_FALSE(r.Got("situation", "far"));
    EXPECT_FALSE(r.Got("situation", "after_far"));
    EXPECT_TRUE(r.Got("clue", "letter"));
    EXPECT_FALSE(r.Got("clue", "nowhere"));
    EXPECT_TRUE(r.Got("clue", "nothing"));   // the condition "situation"
}

TEST_F(StoryReachTest, OutlineChecksNameWhatCantBeReached) {
    const char* text = R"({
        "quests": [{"id": "main", "main": true}, {"id": "side"}],
        "situations": [
            {"id": "met", "quest": "main", "when": [{"flag": "met"}]},
            {"id": "far", "quest": "main", "after": "met", "when": [{"flag": "far"}]},
            {"id": "end", "quest": "main", "after": "far", "ends": true},
            {"id": "lost", "quest": "side", "when": [{"flag": "never"}]},
            {"id": "found", "quest": "side", "after": "lost", "ends": true}],
        "flags": {"met": {"about": "Met 103"}, "asked": {}, "unused": {}}})";
    f.Data("story.json", text);
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "dialogue": "ask", "then": [{"set_flag": "met"}, {"set_flag": "aksed"}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "far"}]}]})");
    Story story;
    RegisterStoryRules(rules, story);
    const json file = json::parse(text);
    Lines errors;
    story.ReadIds(file);
    story.Define(file, rules, errors);
    ASSERT_EQ(errors, Lines{});
    StoryIndex index(rules, "clue");
    index.Read(f.Root(), nullptr);
    auto found = ContentTools::CheckStoryOutline(story, Find(), index, f.Root());
    EXPECT_EQ(found.problems, (Lines{
                                  "story.json: situation \"far\" (main quest): can never be reached: its \"when\" can never hold",
                                  "story.json: situation \"end\" (main quest): can never be reached: \"far\", before it, can't be",
                                  "story.json: situation \"lost\": can never be reached: its \"when\" can never hold",
                                  "story.json: situation \"found\": can never be reached: \"lost\", before it, can't be",
                                  "story.json: quest \"main\": none of its ends (end) can be reached",
                                  "story.json: quest \"side\": none of its ends (found) can be reached",
                                  "npcs.json: NPC 103 (Chief) on T then (npc:103#/then/1/set_flag): flag \"aksed\" is not in story.json's flags; "
                                  "is it a typo of \"asked\"? (If not, list it there.)",
                              }));
    EXPECT_EQ(found.warnings, (Lines{"story.json: flags: \"unused\" is never set or read"}));   // nothing is broken by that

    // With strictFlags every flag the content uses must be listed.
    json strict = file;
    strict["strictFlags"] = true;
    story.Define(strict, rules, errors);
    found = ContentTools::CheckStoryOutline(story, Find(), index, f.Root());
    ASSERT_EQ(found.problems.size(), 9u);   // the six of the two quests, and "aksed", "far" and "never" aren't listed
    EXPECT_EQ(found.problems[6],
              "npcs.json: NPC 103 (Chief) on T then (npc:103#/then/1/set_flag): flag \"aksed\" is not in story.json's flags (strictFlags); "
              "did you mean \"asked\"?");
}

// An ending nothing leads to, or that may have only its title to show, is a warning; one whose
// way can never be walked is a problem.
TEST_F(StoryReachTest, EndingsAreJudgedWithTheOutline) {
    const char* text = R"({"situations": [], "endings": [
        {"id": "home", "title": "Home", "goOn": true, "pages": [{"lines": ["Home."]}]},
        {"id": "nobody", "title": "Nobody", "goOn": true, "pages": [{"lines": ["?"]}]},
        {"id": "far", "title": "Far", "goOn": true, "pages": [{"lines": ["?"]}]},
        {"id": "quiet", "title": "Quiet", "goOn": true, "pages": [{"if": [{"flag": "met"}], "lines": ["Met."]}, {"if": [{"flag": "asked"}], "lines": ["Asked."]}]},
        {"id": "both", "title": "Both", "goOn": true, "pages": [{"if": [{"flag": "met"}], "lines": ["Met."]}, {"if": [{"not_flag": "met"}], "lines": ["Not met."]}]},
        {"id": "not_both", "title": "Not both", "goOn": true, "pages": [{"if": [{"not": {"flag": "met"}}], "lines": ["Not met."]},
            {"if": [{"any": [{"flag": "met"}, {"flag": "asked"}]}], "lines": ["Met or asked."]}]},
        {"id": "other", "title": "Other", "goOn": true, "pages": [{"if": [{"flag": "met"}], "lines": ["Met."], "else": ["Not met."]}]},
        {"id": "empty", "title": "Empty", "goOn": true},
        {"id": "new", "title": "New", "goOn": true, "pages": [{"lines": []}]},
        {"id": "half", "title": "Half", "goOn": true, "pages": [{"lines": ["Yes."]}, {"if": [{"flag": "met"}], "lines": [], "else": []}]}]})";
    f.Data("story.json", text);
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "dialogue": "ask", "then": [{"set_flag": "met"}, {"ending": "home"}, {"ending": "quiet"},
            {"ending": "both"}, {"ending": "not_both"}, {"ending": "other"}, {"ending": "empty"}, {"ending": "new"}, {"ending": "half"}]},
        {"id": 105, "texture": "Chief", "then": [{"ending": "far"}]}]})");
    Story story;
    RegisterStoryRules(rules, story);
    RegisterEndingRules(rules, story, screen);
    Lines errors;
    story.ReadIds(json::parse(text));
    story.Define(json::parse(text), rules, errors);
    ASSERT_EQ(errors, Lines{});
    StoryIndex index(rules, "clue");
    index.Read(f.Root(), nullptr);
    const auto found = ContentTools::CheckStoryOutline(story, Find(), index, f.Root());
    EXPECT_EQ(found.problems, (Lines{"story.json: ending \"far\": can never be shown: nothing that leads to it can happen (NPC 105 (Chief) on Far then)"}));
    EXPECT_EQ(found.warnings, (Lines{"story.json: ending \"nobody\": nothing leads to it",
                                     "story.json: ending \"quiet\": may have only its title to show: every page has an \"if\" that may not hold",
                                     "story.json: ending \"empty\": has only its title to show: no page",
                                     "story.json: ending \"new\": page 1 has no words yet",
                                     "story.json: ending \"half\": page 2 has no words yet"}));
}

// A place an ending can never come from, whoever gets there: another one ends the game first
// among those steps, or the conversation before them always leaves the map.
TEST_F(StoryReachTest, AnEndingThatNeverComesFromAPlaceIsAWarning) {
    const char* text = R"({"situations": [], "endings": [
        {"id": "a", "title": "A", "pages": [{"lines": ["A."]}]}, {"id": "b", "title": "B", "pages": [{"lines": ["B."]}]},
        {"id": "on", "title": "On", "goOn": true, "pages": [{"lines": ["On."]}]}]})";
    f.Data("story.json", text);
    Story story;
    RegisterStoryRules(rules, story);
    RegisterEndingRules(rules, story, screen);
    Lines errors;
    story.ReadIds(json::parse(text));
    story.Define(json::parse(text), rules, errors);
    ASSERT_EQ(errors, Lines{});
    const auto said = [&](const std::string& then, const std::string& nodes = R"("q": {"lines": ["?"]})") {
        f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "ask", "then": )" + then + "}]}");
        f.Data("dialogues.json", R"({"dialogues": [{"id": "ask", "start": "q", "nodes": {)" + nodes + "}}]}");
        StoryIndex index(rules, "clue");
        index.Read(f.Root(), nullptr);
        Lines out;
        for (const auto& w : ContentTools::CheckStoryOutline(story, Find(), index, f.Root()).warnings)
            if (w.find("nothing leads to it") == std::string::npos) out.push_back(w);
        return out;
    };
    const Lines second = {"story.json: ending \"b\": never comes from NPC 103 (Chief) on T then: \"a\" always ends the game before it there"};
    EXPECT_EQ(said(R"([{"ending": "a"}, {"ending": "b"}])"), second);
    EXPECT_EQ(said(R"([{"ending": "a"}, {"set_flag": "met"}, {"if": [{"flag": "met"}], "then": [{"ending": "b"}]}])"), second);
    EXPECT_EQ(said(R"([{"ending": "a"}, {"if": [{"flag": "met"}], "then": [{"ending": "b"}]}, {"ending": "b"}])"), second);   // said once
    EXPECT_EQ(said(R"([{"if": [{"flag": "met"}], "then": [{"ending": "a"}]}, {"ending": "b"}])"), Lines{});
    EXPECT_EQ(said(R"([{"ending": "a"}, {"ending": "on"}])"), Lines{});   // shown first, wherever it stands
    EXPECT_EQ(said(R"([{"ending": "on"}, {"ending": "b"}])"), Lines{});
    EXPECT_EQ(said(R"([{"ending": "b"}, {"ending": "b"}])"), Lines{});

    const Lines away = {"story.json: ending \"b\": never comes from NPC 103 (Chief) on T then: their conversation always takes the player to another map first"};
    const std::string b = R"([{"ending": "b"}])";
    EXPECT_EQ(said(b, R"("q": {"lines": ["?"], "choices": [{"text": "1", "then": [{"warp": "X 0 0"}]}, {"text": "2", "goto": "r"}]},
                         "r": {"lines": ["."], "then": {"warp": "X 0 0"}})"), away);
    EXPECT_EQ(said(b, R"("q": {"lines": ["?"], "choices": [{"text": "1", "then": [{"warp": "X 0 0"}]}, {"text": "2"}]})"), Lines{});
    // None of them may be offered, and then it just ends.
    EXPECT_EQ(said(b, R"("q": {"lines": ["?"], "choices": [{"text": "1", "if": [{"flag": "met"}], "then": [{"warp": "X 0 0"}]}]})"), Lines{});
    EXPECT_EQ(said(b, R"("q": {"lines": ["?"], "then": [{"if": [{"flag": "met"}], "then": [{"warp": "X 0 0"}]}]})"), Lines{});
    EXPECT_EQ(said(b, R"("q": {"lines": ["?"], "goto": "r"}, "r": {"lines": ["."], "goto": "q"})"), Lines{});   // for ever, but on no other map
}

// A listed flag that something waits for and nothing sets: they wait for good.
TEST_F(StoryReachTest, AListedFlagNothingSetsIsAWarning) {
    const char* text = R"({"situations": [{"id": "x", "when": [{"flag": "met"}]}], "flags": {"met": {}, "burnt": {}, "kept": {}}})";
    f.Data("story.json", text);
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "dialogue": [{"if": [{"flag": "burnt"}], "lines": ["Ash."]}, {"lines": ["."]}], "then": [{"set_flag": "met"}, {"clear_flag": ["burnt", "kept"]}]}]})");
    Story story;
    RegisterStoryRules(rules, story);
    Lines errors;
    story.ReadIds(json::parse(text));
    story.Define(json::parse(text), rules, errors);
    StoryIndex index(rules, "clue");
    index.Read(f.Root(), nullptr);
    EXPECT_EQ(ContentTools::CheckStoryOutline(story, Find(), index, f.Root()).warnings,
              Lines{"story.json: flags: \"burnt\" is asked about but never set (NPC 103 (Chief) on T dialogue)"});
}

// An "after" that names no situation is an error of its own (Story::Define says it
// and leaves it out): the situation isn't out of reach as well.
TEST_F(StoryReachTest, AnAfterThatNamesNoSituationIsLeftOut) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"set_flag": "met"}]}]})");
    f.Data("story.json", R"({"quests": [{"id": "side"}], "situations": [
        {"id": "met", "quest": "side", "after": "mte", "when": [{"flag": "met"}]},
        {"id": "end", "quest": "side", "after": ["met", "mte"], "ends": true}]})");
    EXPECT_TRUE(Find().Got("situation", "met"));
    EXPECT_TRUE(Find().Got("situation", "end"));
}

// The same for one that waits for itself, or closes a circle: that one is left out, the others stay.
TEST_F(StoryReachTest, AnAfterThatClosesACircleIsLeftOut) {
    const char* text = R"({"situations": [
        {"id": "a", "after": "c"}, {"id": "b", "after": "a"}, {"id": "c", "after": "b"},
        {"id": "self", "after": "self"},
        {"id": "far", "when": [{"flag": "far"}]}, {"id": "later", "after": ["c", "far"]}]})";
    f.Data("story.json", text);
    Story story;
    RegisterStoryRules(rules, story);
    Lines errors;
    story.ReadIds(json::parse(text));
    story.Define(json::parse(text), rules, errors);
    EXPECT_EQ(errors.size(), 2u);   // one mistake each
    const StoryReach r = Find();
    for (const char* id : {"a", "b", "c", "self"}) EXPECT_TRUE(r.Got("situation", id)) << id;
    EXPECT_FALSE(r.Got("situation", "later"));   // "far" still counts
    StoryIndex index(rules, "clue");
    index.Read(f.Root(), nullptr);
    EXPECT_EQ(ContentTools::CheckStoryOutline(story, r, index, f.Root()).problems.size(), 2u);   // "far" and "later"
}

// What somebody sells can be had, whatever it costs: a quest that needs it can be finished.
TEST_F(StoryReachTest, WhatAShopSellsCanBeHad) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"shop": [{"itemName": "Axe_Item", "quantity": 1}, {"itemName": "StudentCard"}]}]}]})");
    f.Data("story.json", R"({"situations": [{"id": "armed", "when": [{"has_item": "Axe_Item"}, {"has_item": "StudentCard"}]}]})");
    EXPECT_TRUE(Find().Got("item", "Axe_Item"));
    EXPECT_TRUE(Find().Got("item", "StudentCard"));
    EXPECT_TRUE(Find().Got("situation", "armed"));
    // The story report doesn't say that nothing gives it.
    StoryIndex index(rules, "clue");
    index.Read(f.Root(), nullptr);
    const auto uses = index.Of("item", "Axe_Item");
    EXPECT_TRUE(std::any_of(uses.begin(), uses.end(), [](const StoryIndex::Entry& e) { return e.use == StoryIndex::Use::SETS && e.live; }));
}

// Buying emits ItemObtained, as finding and being given do.
TEST_F(StoryReachTest, BuyingFiresItemObtained) {
    f.Map("T", "0,0,0,0\n", "103,-1,-1,-1\n");   // nothing lies there to be picked up
    for (const char* item : {R"("item": "Axe_Item", )", ""}) {   // that item, or any
        f.Data("triggers.json", std::string(R"({"triggers": [{"id": "1", "on": "ItemObtained", )") + item + R"("then": [{"set_flag": "lit"}]}]})");
        for (const bool left : {true, false}) {   // or none left to buy
            f.Data("npcs.json", std::string(R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"shop": [{"itemName": "Axe_Item", "quantity": )") +
                                    (left ? "1" : "0") + "}]}]}]}");
            EXPECT_EQ(Find().Got("flag", "lit"), left) << item;
        }
    }
}

// The shop screen sells nothing of which there are 0, and goes by an item's first entry.
TEST_F(StoryReachTest, WhatIsOutOfStockCantBeHad) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"shop": [
        {"itemName": "Axe_Item", "quantity": 0}, {"itemName": "Axe_Item", "quantity": 2}, {"itemName": "StudentCard", "quantity": -1}]}]}]})");
    EXPECT_FALSE(Find().Got("item", "Axe_Item"));
    EXPECT_TRUE(Find().Got("item", "StudentCard"));
    StoryIndex index(rules, "clue");
    index.Read(f.Root(), nullptr);
    EXPECT_TRUE(index.Of("item", "Axe_Item").empty());
    EXPECT_FALSE(index.Of("item", "StudentCard").empty());
}

// Nor what has no buyPrice.
TEST_F(StoryReachTest, WhatHasNoPriceCantBeBought) {
    f.Data("priceless.json", R"({"items": [{"name": "Letter"}]})");
    ItemDatabase::Load(f.Root() + "/data/priceless.json");
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"shop": [{"itemName": "Letter"}, {"itemName": "StudentCard"}]}]}]})");
    EXPECT_FALSE(Find().Got("item", "Letter"));
    EXPECT_TRUE(Find().Got("item", "StudentCard"));
    StoryIndex index(rules, "clue");
    index.Read(f.Root(), nullptr);
    EXPECT_TRUE(index.Of("item", "Letter").empty());
}

// A trigger may name a person as text, as an event does; and the generated cave has its guards.
TEST_F(StoryReachTest, PeopleTheGameWouldFindAreFound) {
    f.Data("triggers.json", R"({"triggers": [{"id": "1", "on": "NpcTalkedTo", "npc": 103, "then": [{"set_flag": "talked"}]}]})");
    EXPECT_TRUE(Find().Got("flag", "talked"));
    // An id written as text: the game leaves the trigger out.
    f.Data("triggers.json", R"({"triggers": [{"id": "1", "on": "NpcTalkedTo", "npc": "103", "then": [{"set_flag": "talked"}]}]})");
    EXPECT_FALSE(Find().Got("flag", "talked"));
    f.Data("npcs.json", R"({"npcs": [{"id": 101, "texture": "Chief", "then": [{"set_flag": "guard"}]}]})");
    EXPECT_FALSE(Find().Got("flag", "guard"));
    f.Connections("T 2 0 -> GENERATED_CAVE 4 2\n");
    EXPECT_TRUE(Find().Got("flag", "guard"));
}

// The generated cave has no files: looking for what lies there would log an error.
TEST_F(StoryReachTest, TheCaveLogsNoErrors) {
    f.Connections("T 2 0 -> GENERATED_CAVE 0 0\n");
    const LoggedErrors errors;
    EXPECT_TRUE(Find().maps.count("GENERATED_CAVE"));
    EXPECT_EQ(errors.Text(), "");
}

// The real story: every situation of The Finals can be reached, and the outline has nothing to say.
TEST_F(StoryReachTest, EveryMainSituationOfTheFinalsIsReachable) {
    ContentTools::GameRuleSet set;
    const Story& story = set.Outline();
    ASSERT_GE(story.Situations().size(), 14u);
    const StoryReach reach = set.Reach();
    for (const auto& s : story.Situations()) EXPECT_TRUE(reach.Got("situation", s.id)) << s.id;
    const auto found = ContentTools::CheckStoryOutline(story, reach, set.Story(), ResourcePaths::Root());
    EXPECT_EQ(found.problems, Lines{});
    EXPECT_EQ(found.warnings, Lines{});
}

// A trigger or a zone the game leaves out can't be how the player gets something, and isn't a use of anything.
TEST_F(StoryReachTest, WhatTheLoadersLeaveOutLeadsNowhere) {
    const json triggers = json::parse(R"({"triggers": [
        {"id": "1", "on": "ZoneEntered", "zone": "corner", "once": true, "if": [{"flag": "asked"}], "then": [{"add_clue": "letter"}]}]})");
    const json zones = json::parse(R"({"zones": [{"id": "corner", "map": "X", "x": 0, "y": 0}]})");
    const auto got = [&](const json& t, const json& z) {
        f.Data("triggers.json", t.dump());
        f.Data("zones.json", z.dump());
        return Find().Got("clue", "letter");
    };
    const auto uses = [&] {
        StoryIndex index(rules, "clue");
        index.Read(f.Root(), nullptr);
        return index.Triggers().size() + index.Of("clue", "letter").size();
    };
    ASSERT_TRUE(got(triggers, zones));
    const size_t whole = uses();
    const json wrongInTrigger = json::parse(R"({"id": 7, "on": 7, "once": "yes", "zone": [1], "map": 7, "colour": "red",
                                                "if": null, "then": null})");
    for (const auto& [field, value] : wrongInTrigger.items()) {
        json broken = triggers;
        broken["triggers"][0][field] = value;
        EXPECT_FALSE(got(broken, zones)) << field;
        EXPECT_EQ(uses(), whole - 2) << field;   // the trigger, and the clue it gives
    }
    const json wrongInZone = json::parse(R"({"id": 7, "map": 7, "x": "x", "y": null, "w": 0, "h": "x"})");
    for (const auto& [field, value] : wrongInZone.items()) {
        json broken = zones;
        broken["zones"][0][field] = value;
        EXPECT_FALSE(got(triggers, broken)) << field;
    }
    json twice = triggers;   // the second is left out, the first stays
    twice["triggers"].push_back(triggers["triggers"][0]);
    twice["triggers"][1]["then"] = json::parse(R"([{"add_clue": "other"}])");
    EXPECT_TRUE(got(twice, zones));
    EXPECT_FALSE(Find().Got("clue", "other"));
}
