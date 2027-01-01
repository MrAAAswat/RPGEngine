// The story's outline (story.json): situations reached in order, latched,
// saved as a module, and checked with errors that name the file and the field.
#include "GameContext.hpp"
#include "GameFlags.hpp"
#include "ContentTools.hpp"
#include "Story.hpp"
#include "StoryStatus.hpp"
#include "TestHelpers.hpp"

#include <nlohmann/json.hpp>

using json = nlohmann::json;
using Lines = std::vector<std::string>;

class StoryTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        GameFlags::Flags.clear();
        RegisterEngineRules(rules, screen);
        RegisterStoryRules(rules, *story);
    }
    void TearDown() override { GameFlags::Flags.clear(); }

    Lines Define(const std::string& text) {
        const json file = json::parse(text);
        Lines errors;
        story->ReadIds(file);
        story->Define(file, rules, errors);
        return errors;
    }
    Lines Reached() const { return story->ReachedInOrder(); }
    // The situations of the SituationReached events waiting in the queue.
    Lines Events() {
        Lines out;
        for (const auto& e : game.TakeEvents())
            if (e.type == "SituationReached") out.push_back(e.fields.at("situation"));
        return out;
    }

    TestCharacter player;
    GameContext game{player};
    RecordingScreen screen;
    Rules rules;
    Story* story = &game.AddModule(std::make_unique<Story>());
};

const char* CASE = R"({
  "quests": [{ "id": "main", "title": "The case", "main": true }, { "id": "side" }],
  "situations": [
    { "id": "solved", "quest": "main", "after": ["clue", "hired"], "ends": true, "when": [{ "flag": "named" }] },
    { "id": "hired", "quest": "main", "title": "A file on the desk", "when": [{ "flag": "took_file" }] },
    { "id": "clue", "quest": "main", "after": "hired", "when": [{ "has_item": "Axe_Item" }] },
    { "id": "rumour", "quest": "side" }
  ],
  "flags": { "took_file": { "about": "Picked up the file", "situation": "hired" }, "named": {} }
})";

TEST_F(StoryTest, ReachedWhenConditionsHoldAndAfterReached) {
    ASSERT_EQ(Define(CASE), Lines{});
    ASSERT_EQ(story->Situations().size(), 4u);
    EXPECT_EQ(story->Find("clue")->after, Lines{"hired"});   // one name or a list
    EXPECT_TRUE(story->Find("solved")->ends);
    EXPECT_EQ(story->FindQuest("main")->title, "The case");
    EXPECT_EQ(story->Flags().at("took_file").situation, "hired");
    EXPECT_EQ(story->Flags().count("named"), 1u);

    EXPECT_EQ(story->Update(game, rules), Lines{"rumour"});   // no "when": at once
    game.SetFlag("named");   // too early: solved waits for clue and hired
    EXPECT_TRUE(story->Update(game, rules).empty());
    game.GiveItem("Axe_Item", ItemCategory::KEY_ITEMS);
    EXPECT_TRUE(story->Update(game, rules).empty());   // clue waits for hired
    game.SetFlag("took_file");
    // In the order they become ready; "solved" comes first in the file, so it takes another round.
    EXPECT_EQ(story->Update(game, rules), (Lines{"hired", "clue", "solved"}));
    EXPECT_EQ(Reached(), (Lines{"solved", "hired", "clue", "rumour"}));   // file order
}

TEST_F(StoryTest, LatchesAndEmitsOnce) {
    ASSERT_EQ(Define(CASE), Lines{});
    game.SetFlag("took_file");
    game.TakeEvents();
    story->Update(game, rules);
    EXPECT_EQ(Events(), (Lines{"hired", "rumour"}));
    game.SetFlag("took_file", false);   // reached stays reached
    story->Update(game, rules);
    EXPECT_TRUE(Events().empty());
    EXPECT_TRUE(story->Reached("hired"));

    // The condition "situation" sees it.
    Lines errors;
    const Conditions when = rules.ParseConditions(json::parse(R"([{"situation": "hired"}])"), "t", errors);
    ASSERT_EQ(errors, Lines{});
    EXPECT_TRUE(rules.Holds(when, game));
    EXPECT_FALSE(rules.Holds(rules.ParseConditions(json::parse(R"({"situation": "clue"})"), "t", errors), game));
}

TEST_F(StoryTest, SavesReachedAsAModule) {
    ASSERT_EQ(Define(CASE), Lines{});
    game.SetFlag("took_file");
    story->Update(game, rules);
    const auto sections = game.SaveModules();
    ASSERT_EQ(sections.count("story"), 1u);
    EXPECT_EQ(sections.at("story"), json::parse(R"({"reached": ["hired", "rumour"]})"));

    GameFlags::Flags.clear();
    game.ResetModules();
    EXPECT_TRUE(Reached().empty());
    EXPECT_TRUE(game.LoadModules(sections));
    EXPECT_EQ(Reached(), (Lines{"hired", "rumour"}));
}

// A save from before the story existed (or before this situation did): the
// game catches up without events, so no trigger fires for what happened long ago.
TEST_F(StoryTest, MissingSectionCatchesUpSilently) {
    ASSERT_EQ(Define(CASE), Lines{});
    game.SetFlag("took_file");
    game.GiveItem("Axe_Item", ItemCategory::KEY_ITEMS);
    game.TakeEvents();
    EXPECT_TRUE(game.LoadModules({}));   // no "story" section
    EXPECT_TRUE(Reached().empty());
    story->CatchUp(game, rules);
    EXPECT_EQ(Reached(), (Lines{"hired", "clue", "rumour"}));
    EXPECT_TRUE(Events().empty());
    game.SetFlag("named");
    game.TakeEvents();
    story->Update(game, rules);
    EXPECT_EQ(Events(), Lines{"solved"});   // what happens next is an event again
}

TEST_F(StoryTest, UnknownIdsAreDroppedOnLoad) {
    ASSERT_EQ(Define(CASE), Lines{});
    story->Load(json::parse(R"({"reached": ["hired", "renamed_long_ago"]})"));
    EXPECT_EQ(Reached(), Lines{"hired"});
    // A broken section is the module's to refuse; LoadModules then starts it fresh.
    EXPECT_THROW(story->Load(json::parse(R"({"reached": [3]})")), json::exception);
    EXPECT_THROW(story->Load(json::parse(R"({})")), json::exception);
    EXPECT_FALSE(game.LoadModules({{"story", json::parse(R"({"reached": "hired"})")}}));
    EXPECT_TRUE(Reached().empty());
}

TEST_F(StoryTest, ErrorsNameFileAndField) {
    EXPECT_EQ(Define(R"({
      "quests": [{ "id": "main" }, { "id": "main" }, { "title": "no id" }, { "id": "q", "main": "yes", "colour": 1 }],
      "situations": [
        { "id": "a", "quest": "mian", "when": [{ "flg": "x" }] },
        { "id": "b", "after": ["a", "nowhere", "b", "a"], "when": { "has_item": "Lamb" }, "ends": 1 },
        { "id": "a" },
        { "title": "no id" },
        "c",
        { "id": "d", "wen": [], "title": 4 }
      ],
      "flags": { "x": { "about": "x", "situation": "e" }, "y": "the y flag", "z": { "note": "", "choice": 1 } },
      "strictFlags": "no",
      "chapters": []
    })"),
              (Lines{
                  "story.json: unexpected \"chapters\" ($schema, quests, situations, flags, strictFlags, endings)",
                  "story.json: quest \"main\": the id is used twice",
                  "story.json: quests[2]: needs an \"id\"",
                  "story.json: quest \"q\": main: expected true or false",
                  "story.json: quest \"q\": unexpected \"colour\" (id, title, main)",
                  "story.json: situation \"a\": quest: no quest \"mian\" in quests (main, q)",
                  "story.json: situation \"a\": when[0]: unknown condition \"flg\"",
                  "story.json: situation \"b\": after: no situation \"nowhere\"",
                  "story.json: situation \"b\": after: itself",
                  "story.json: situation \"b\": after: \"a\" twice",
                  "story.json: situation \"b\": when: has_item: unknown item \"Lamb\" (not in items.json)",
                  "story.json: situation \"b\": ends: expected true or false",
                  "story.json: situation \"a\": the id is used twice",
                  "story.json: situations[3]: needs an \"id\"",
                  "story.json: situations[4]: expected an object",
                  "story.json: situation \"d\": title: expected text",
                  "story.json: situation \"d\": unexpected \"wen\" (id, quest, title, about, after, when, ends)",
                  "story.json: flags: \"x\": situation: no situation \"e\"",
                  "story.json: flags: \"y\": expected an object with \"about\" and/or \"situation\"",
                  "story.json: flags: \"z\": choice: expected true or false",
                  "story.json: flags: \"z\": unexpected \"note\" (about, situation, was, choice)",
                  "story.json: strictFlags: expected true or false",
              }));
    // What was fine is kept.
    ASSERT_EQ(story->Situations().size(), 3u);
    EXPECT_EQ(story->Find("b")->after, Lines{"a"});
    EXPECT_TRUE(story->Find("a")->when.empty());   // the broken condition is left out

    // The condition knows the situations, and only those.
    Lines errors;
    rules.ParseConditions(json::parse(R"([{"situation": "b"}, {"situation": "f"}, {"situation": ""}])"), "t", errors);
    ASSERT_EQ(errors.size(), 2u);
    EXPECT_EQ(errors[0], "t[1]: situation: no situation \"f\" in story.json");

    EXPECT_EQ(Define(R"({"quests": []})"), Lines{"story.json: missing the top-level \"situations\" list"});
    EXPECT_EQ(Define(R"([])"), Lines{"story.json: expected an object with \"situations\""});
    story->Define(nullptr, rules, errors);   // no story.json: no story, no problem
    EXPECT_TRUE(story->Situations().empty());
}

TEST_F(StoryTest, CycleInAfterIsAnError) {
    EXPECT_EQ(Define(R"({ "situations": [
        { "id": "start" },
        { "id": "a", "after": ["start", "c"] },
        { "id": "b", "after": "a" },
        { "id": "c", "after": ["b"] },
        { "id": "end", "after": ["c"] }
    ]})"),
              Lines{"story.json: situation \"b\": after: a circle, a after c after b after a: none of them could ever be reached"});
    // The `after` that closed the circle (found from the first situation in it) is dropped, so the rest can be reached.
    EXPECT_EQ(story->Find("b")->after, Lines{});
    EXPECT_EQ(story->Find("a")->after, (Lines{"start", "c"}));
    EXPECT_EQ(story->Update(game, rules), (Lines{"start", "b", "c", "end", "a"}));
}

// A flag renamed with "was": a save made before carries over to the new name, quietly.
TEST_F(StoryTest, AFlagRenamedWithWasCarriesOverASave) {
    EXPECT_TRUE(Define(R"({"situations": [], "flags": {
        "heard_alibi": {"about": "Heard it", "was": ["questioned", "asked"]}, "other": {}}})").empty());
    EXPECT_EQ(story->Renamed(), (std::map<std::string, std::string>{{"asked", "heard_alibi"}, {"questioned", "heard_alibi"}}));
    GameFlags::Flags = {{"questioned", true}, {"other", true}};   // as a save made before loads them
    story->CarryOver(game);
    EXPECT_TRUE(game.Flag("heard_alibi"));
    EXPECT_EQ(game.Flags().count("questioned"), 0u);
    EXPECT_TRUE(game.Flag("other"));
    EXPECT_TRUE(game.TakeEvents().empty());   // no FlagChanged: nothing reacts to a load
    GameFlags::Flags = {{"questioned", true}, {"heard_alibi", false}};   // the new name has a value of its own
    story->CarryOver(game);
    EXPECT_FALSE(game.Flag("heard_alibi"));

    const Lines errors = Define(R"({"situations": [], "flags": {
        "a": {"was": ["b", 3]}, "b": {}, "c": {"was": ["d"]}, "e": {"was": ["d"]}, "f": {"was": "g"}}})");
    EXPECT_EQ(errors, (Lines{"story.json: flags: \"a\": was[0]: \"b\" is a flag of its own",
                             "story.json: flags: \"a\": was[1]: expected a flag's old name",
                             "story.json: flags: \"e\": was[0]: \"d\" was already renamed to \"c\"",
                             "story.json: flags: \"f\": was: expected a list of the names it had before"}));
}

namespace {
Lines IdsOf(const std::vector<StoryStatus::Situation>& list) {
    Lines ids;
    for (const auto& s : list) ids.push_back(s.id);
    return ids;
}
const StoryStatus::Situation* Find(const std::vector<StoryStatus::Situation>& list, const std::string& id) {
    for (const auto& s : list)
        if (s.id == id) return &s;
    return nullptr;
}
}  // namespace

// The developer overlay's Story pane (StoryStatusNow) on The Finals: what is
// reached, what could come next and what its `when` still lacks, in words.
TEST_F(StoryTest, StatusExplainsWhatIsMissing) {
    ContentTools::GameRuleSet finals;   // the game's own rules and story.json, a new game
    GameContext& g = finals.Context();
    Story& live = *g.GetModule<Story>();
    StoryStatus status = StoryStatusNow(live, finals.Get(), g);
    EXPECT_TRUE(status.reached.empty());
    EXPECT_EQ(IdsOf(status.next), (Lines{"case_assigned", "gang_tip", "boss_confronted"}));   // nothing before them
    EXPECT_EQ(status.next[0].missing, (Lines{"flag took_case_file"}));
    EXPECT_EQ(status.next[1].missing, (Lines{"has_clue tip_wooden_house"}));
    const auto* campus = Find(status.later, "on_campus");
    ASSERT_NE(campus, nullptr);
    EXPECT_EQ(campus->waitingFor, (Lines{"sent_to_ntut"}));

    g.SetFlag("took_case_file");
    g.SetFlag("received_notebook");
    g.SetFlag("treeblock1_cleared");   // one of the two roadblocks
    live.Update(g, finals.Get());
    status = StoryStatusNow(live, finals.Get(), g);
    EXPECT_EQ(IdsOf(status.reached), (Lines{"case_assigned", "sent_to_ntut"}));
    campus = Find(status.next, "on_campus");
    ASSERT_NE(campus, nullptr);
    EXPECT_EQ(campus->missing, (Lines{"flag roadblock_cleared"}));
    EXPECT_EQ(campus->holding, (Lines{"flag treeblock1_cleared"}));
    ASSERT_NE(Find(status.later, "seal_explained"), nullptr);
    EXPECT_EQ(Find(status.later, "seal_explained")->waitingFor, (Lines{"folder_examined", "clerk_questioned"}));
}

// Its "set up" button: the game holds what the story search's way to a
// situation ends with, and the situation is reached, without events.
TEST_F(StoryTest, SetUpPutsTheGameWhereTheWayEnds) {
    const StoryStatusTools::Ways ways = StoryStatusTools::FindWays();
    ASSERT_EQ(ways.ways.count("seal_explained"), 1u);
    const StorySearch::Way& way = ways.ways.at("seal_explained");
    ContentTools::GameRuleSet finals;
    GameContext& g = finals.Context();
    g.SetFlag("stray_flag");   // what the game held before is replaced
    g.TakeEvents();
    EXPECT_EQ(StoryStatusTools::SetUp(g, finals.Get(), way), "");
    EXPECT_FALSE(g.Flag("stray_flag"));
    for (const auto& [flag, on] : way.flags) EXPECT_EQ(g.Flag(flag), on) << flag;
    for (const auto& [item, count] : way.items) EXPECT_EQ(g.ItemCount(item), count) << item;
    EXPECT_EQ(g.SaveModules().at("casebook"), way.modules.at("casebook"));
    const StoryStatus status = StoryStatusNow(*g.GetModule<Story>(), finals.Get(), g);
    EXPECT_NE(Find(status.reached, "seal_explained"), nullptr);
    EXPECT_NE(Find(status.reached, "folder_examined"), nullptr);
    EXPECT_FALSE(g.HasEvents());
    GameFlags::Flags.clear();
}
