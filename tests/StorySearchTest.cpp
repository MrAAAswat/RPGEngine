// Playing the story in every order (StorySearch): what one order can miss for
// good, where the story can end, and the real case.
#include "Casebook.hpp"
#include "ContentTools.hpp"
#include "Endings.hpp"
#include "GameFlags.hpp"
#include "MapFixture.hpp"
#include "ResourcePaths.hpp"
#include "Story.hpp"
#include "StoryIndex.hpp"
#include "StorySearch.hpp"
#include "TestHelpers.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using json = nlohmann::json;
using Key = StorySearch::Key;

namespace {

bool AtEveryEnd(const StorySearch::Result& r, const Key& thing) {
    return !r.ends.empty() && std::all_of(r.ends.begin(), r.ends.end(), [&](const std::set<Key>& end) { return end.count(thing) > 0; });
}

bool AtSomeEnd(const StorySearch::Result& r, const Key& thing) {
    return std::any_of(r.ends.begin(), r.ends.end(), [&](const std::set<Key>& end) { return end.count(thing) > 0; });
}

std::set<Key> Missed(const StorySearch::Result& r) {
    std::set<Key> things;
    for (const auto& lockout : r.lockouts) things.insert(lockout.thing);
    return things;
}

}  // namespace

class StorySearchTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        RegisterEngineRules(rules, screen);
        RegisterDialogueRules(rules, dialogues, screen);
        RegisterCasebookRules(rules, casebook);
        Presentables clues;   // what "present" offers: the clues found, as the detective game does
        clues.topic = "clue";
        clues.list = [this](const GameContext&) {
            std::vector<std::pair<std::string, std::string>> out;
            for (const auto& c : casebook.Clues()) out.emplace_back(c, c);
            return out;
        };
        dialogues.SetPresentables(clues);
        // NPC 103 gives a clue only while got_key isn't set; NPC 105 sets it.
        f.Map("T", "0,0,0,0\n", "103,-1,105,-1\n");
        f.Data("npcs.json", R"({"npcs": [
            {"id": 103, "texture": "Chief", "then": [{"if": [{"not_flag": "got_key"}], "then": [{"add_clue": "early"}]}]},
            {"id": 105, "texture": "Chief", "then": [{"set_flag": "got_key"}]}]})");
    }

    StorySearch::Result Search(int cap = StorySearch::CAP, bool reduce = true, size_t maxMoves = 0) {
        std::vector<std::string> errors;
        std::ifstream in(fs::u8path(f.Root() + "/data/dialogues.json"), std::ios::binary);
        if (in) {
            const json file = json::parse(in, nullptr, false);
            dialogues.ReadIds(file);
            dialogues.Define(file, rules, errors);
        }
        index = std::make_unique<StoryIndex>(rules, "clue");
        index->Read(f.Root(), nullptr);
        const StorySearch::Setup setup{f.Root(), "T", rules, dialogues, game, screen, *index, {}, cap, reduce, false, maxMoves};
        return StorySearch::Run(setup);
    }

    // An effect of a game's own that takes a thing the player holds, with an
    // argument of the shape `spec`; `key` is where it has the thing's name.
    void AddHandIn(const std::string& kind, const std::string& key, ArgSpec spec) {
        rules.AddEffect(
            kind, [key](GameContext& g, const json& arg, EffectResult&) { g.TakeItem(arg.at(key).get<std::string>()); }, nullptr);
        rules.Describe(kind, {"hands a thing in", "{\"" + key + "\": \"Thing\", \"by\": N}", "item", KindInfo::Use::CLEARS, std::move(spec)});
    }

    // One card, and two people who each give a clue for it: whoever gets it
    // first, the other's clue is missed.
    void TwoWantTheCard(const std::string& handIn) {
        f.Data("items.json", R"({"items": [{"id": 300, "name": "StudentCard", "category": "KEY_ITEMS", "texture": "Card.png"}]})");
        f.Map("T", "0,0,0,0\n", "103,300,105,-1\n");
        const std::string start = R"("texture": "Chief", "then": [{"if": [{"has_item": "StudentCard"}], "then": [)" + handIn;
        f.Data("npcs.json", R"({"npcs": [{"id": 103, )" + start + R"(, {"add_clue": "a"}]}]}, {"id": 105, )" + start + R"(, {"add_clue": "b"}]}]}]})");
    }

    // Taking the steps that change nothing order-sensitive at once must find
    // the same endings and the same lockouts as trying every order. Returns
    // the lockouts.
    std::set<Key> SameBothWays() {
        const StorySearch::Result plain = Search(StorySearch::CAP, false), reduced = Search();
        EXPECT_FALSE(plain.capped);
        EXPECT_FALSE(reduced.capped);
        EXPECT_TRUE(reduced.reduced);
        EXPECT_LE(reduced.states, plain.states);
        EXPECT_EQ(std::set<std::set<Key>>(reduced.ends.begin(), reduced.ends.end()),
                  std::set<std::set<Key>>(plain.ends.begin(), plain.ends.end()));
        EXPECT_EQ(Missed(reduced), Missed(plain));
        return Missed(reduced);
    }

    Fixture f;
    SearchScreen screen;
    Rules rules;
    DialogueLibrary dialogues;
    TestCharacter player;
    GameContext game{player};
    Casebook& casebook = game.AddModule(std::make_unique<Casebook>());
    std::unique_ptr<StoryIndex> index;
};

TEST_F(StorySearchTest, DetectsALockoutInAFixture) {
    const StorySearch::Result r = Search();
    EXPECT_FALSE(r.capped);
    ASSERT_EQ(r.lockouts.size(), 1u);
    const StorySearch::Lockout& lockout = r.lockouts[0];
    EXPECT_EQ(lockout.thing, Key("clue", "early"));
    ASSERT_LT(lockout.closedBy, lockout.moves.size());
    EXPECT_EQ(lockout.moves[lockout.closedBy], "talk to NPC 105 on T");
    EXPECT_EQ(r.ends.size(), 2u);   // with the clue, and without it
    const std::string warning = StorySearch::Describe(lockout, *index, f.Root());
    EXPECT_EQ(warning.rfind("npcs.json: NPC 103", 0), 0u) << warning;
    EXPECT_NE(warning.find("the clue \"early\" can be missed for good"), std::string::npos) << warning;
    EXPECT_NE(warning.find("talk to NPC 105 on T"), std::string::npos) << warning;
}

TEST_F(StorySearchTest, NoLockoutWhenOrderDoesNotMatter) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"add_clue": "early"}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "got_key"}]}]})");
    const StorySearch::Result r = Search();
    EXPECT_TRUE(r.lockouts.empty());
    ASSERT_EQ(r.ends.size(), 1u);
    EXPECT_TRUE(r.ends[0].count({"clue", "early"}));
    EXPECT_TRUE(r.ends[0].count({"flag", "got_key"}));
}

TEST_F(StorySearchTest, MonotoneFixtureHasOneEnd) {
    // A chain: 103's clue makes a trigger set a flag, which brings 105 out, whose
    // conversation gives the last clue; 106 stands on X, through the warps.
    f.Map("X", "0,0,0\n0,0,0\n", "-1,990,-1\n106,-1,-1\n");
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"add_clue": "a"}]},
        {"id": 105, "texture": "Chief", "visibleIf": [{"flag": "b"}], "dialogue": "last"},
        {"id": 106, "texture": "Chief", "then": [{"set_flag": "visited"}]}]})");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "last", "start": "a", "nodes": {
        "a": {"lines": ["Well?"], "choices": [{"text": "Tell me.", "then": [{"add_clue": "c"}]}, {"text": "Nothing."}]}}}]})");
    f.Data("triggers.json", R"({"triggers": [{"id": "1", "on": "ClueAdded", "clue": "a", "then": [{"set_flag": "b"}]}]})");
    const StorySearch::Result r = Search();
    EXPECT_TRUE(r.lockouts.empty());
    ASSERT_EQ(r.ends.size(), 1u);
    for (const Key& thing : {Key("clue", "a"), Key("flag", "b"), Key("clue", "c"), Key("flag", "visited")})
        EXPECT_TRUE(r.ends[0].count(thing)) << thing.first << " " << thing.second;
}

TEST_F(StorySearchTest, CapIsReportedNotFailed) {
    // Four people, each with a flag of their own: sixteen states, more than the cap.
    f.Map("T", "0,0,0,0\n", "103,104,105,106\n");
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"set_flag": "a"}]}, {"id": 104, "texture": "Chief", "then": [{"set_flag": "b"}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "c"}]}, {"id": 106, "texture": "Chief", "then": [{"set_flag": "d"}]}]})");
    const StorySearch::Result r = Search(5, false);   // every order
    EXPECT_TRUE(r.capped);
    EXPECT_GE(r.states, 5u);
    EXPECT_LT(r.states, 16u);
    EXPECT_TRUE(r.lockouts.empty());   // a state not looked at might still get anything
    EXPECT_EQ(Search(StorySearch::CAP, false).states, 16u);
    EXPECT_EQ(Search().states, 1u);   // no order of the four matters: all taken at once
}

TEST_F(StorySearchTest, ConversationWalkerTriesEveryChoiceAndPresent) {
    // StoryReachTest's conversation: two choices (one needs "far", from someone
    // on a map nothing joins) and a letter to show, found in a zone on X.
    f.Map("T", "0,0,0,0\n", "103,-1,-1,-1\n");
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
        {"id": "1", "on": "ZoneEntered", "zone": "corner", "if": [{"flag": "asked"}], "then": [{"add_clue": "letter"}]}]})");
    const StorySearch::Result r = Search();
    EXPECT_TRUE(AtSomeEnd(r, {"flag", "asked"}));
    EXPECT_TRUE(AtSomeEnd(r, {"clue", "answer"}));   // the letter, shown
    EXPECT_FALSE(AtSomeEnd(r, {"flag", "never"}));
    EXPECT_TRUE(r.lockouts.empty());
    EXPECT_EQ(r.cut, 0u);
}

TEST_F(StorySearchTest, FlagsAreRestoredAfterTheSearch) {
    GameFlags::Flags = {{"outside", true}, {"off", false}};
    casebook.Add("before");
    player.SetMoney(42);
    const auto flags = GameFlags::Flags;
    Search();
    EXPECT_EQ(GameFlags::Flags, flags);
    EXPECT_EQ(casebook.Clues(), std::vector<std::string>{"before"});
    EXPECT_EQ(player.GetMoney(), 42);
    EXPECT_FALSE(game.HasEvents());
    GameFlags::Flags.clear();
}

// ---- Taking steps at once: the same answers as every order ----

TEST_F(StorySearchTest, ReductionKeepsANotLockout) {
    EXPECT_EQ(SameBothWays(), (std::set<Key>{{"clue", "early"}}));
}

TEST_F(StorySearchTest, ReductionKeepsAnElseLockout) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"if": [{"flag": "k"}], "then": [{"add_clue": "x"}], "else": [{"add_clue": "y"}]}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "k"}]}]})");
    EXPECT_EQ(SameBothWays(), (std::set<Key>{{"clue", "y"}}));
}

TEST_F(StorySearchTest, ReductionKeepsAWayInLockout) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "dialogue": "t"},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "k"}]}]})");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "t", "start": [{"if": [{"flag": "k"}], "node": "again"}, {"node": "first"}],
        "nodes": {"first": {"lines": ["Hello."], "then": [{"add_clue": "y"}]}, "again": {"lines": ["You again."]}}}]})");
    EXPECT_EQ(SameBothWays(), (std::set<Key>{{"clue", "y"}}));
}

TEST_F(StorySearchTest, ReductionKeepsATriggerLockout) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"set_flag": "a"}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "k"}]}]})");
    f.Data("triggers.json", R"({"triggers": [{"id": "1", "on": "FlagChanged", "flag": "a", "if": [{"not_flag": "k"}], "once": true,
        "then": [{"add_clue": "z"}]}]})");
    EXPECT_EQ(SameBothWays(), (std::set<Key>{{"clue", "z"}}));
}

TEST_F(StorySearchTest, ReductionKeepsWhatGoesWithAPersonWhoLeaves) {
    // 103 goes away once talked to, and what they give besides depends on k.
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "visibleIf": [{"not_flag": "seen"}],
         "then": [{"set_flag": "seen"}, {"if": [{"flag": "k"}], "then": [{"add_clue": "w"}]}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "k"}]}]})");
    EXPECT_EQ(SameBothWays(), (std::set<Key>{{"clue", "w"}}));
}

TEST_F(StorySearchTest, ReductionKeepsAPersonsTrigger) {
    // What a trigger does when 103 is talked to goes away with them.
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "visibleIf": [{"not_flag": "k"}], "dialogue": [{"lines": ["Hello."]}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "k"}]}]})");
    f.Data("triggers.json", R"({"triggers": [{"id": "1", "on": "DialogueEnded", "npc": 103, "once": true, "then": [{"add_clue": "d"}]}]})");
    EXPECT_EQ(SameBothWays(), (std::set<Key>{{"clue", "d"}}));
}

TEST_F(StorySearchTest, ReductionKeepsATakenAwayLockout) {
    f.Map("T", "0,0,0,0\n", "103,104,105,-1\n");
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"if": [{"flag": "k"}], "then": [{"add_clue": "c"}]}]},
        {"id": 104, "texture": "Chief", "visibleIf": [{"not_flag": "used"}], "then": [{"set_flag": "k"}, {"set_flag": "used"}]},
        {"id": 105, "texture": "Chief", "then": [{"clear_flag": "k"}]}]})");
    EXPECT_TRUE(SameBothWays().count({"clue", "c"}));
}

TEST_F(StorySearchTest, ReductionTakesAPersonWhoLeavesAtOnce) {
    // Nothing is lost by talking to 103 late: they only give what hides them.
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "visibleIf": [{"not_flag": "gone"}], "then": [{"set_flag": "gone"}]},
        {"id": 105, "texture": "Chief", "then": [{"if": [{"flag": "gone"}], "then": [{"add_clue": "q"}]}]}]})");
    EXPECT_EQ(SameBothWays(), std::set<Key>{});
    EXPECT_EQ(Search().states, 1u);
}

TEST_F(StorySearchTest, ReductionTakesAnItemAndAChoiceAtOnce) {
    // 103 needs the card, lying on X; 105's question waits for k.
    f.Data("items.json", R"({"items": [{"id": 300, "name": "StudentCard", "category": "KEY_ITEMS", "texture": "Card.png"}]})");
    f.Map("X", "0,0,0\n0,0,0\n", "-1,990,-1\n300,-1,-1\n");
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"if": [{"has_item": "StudentCard"}], "then": [{"add_clue": "r"}, {"set_flag": "k"}]}]},
        {"id": 105, "texture": "Chief", "dialogue": "t"}]})");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "t", "start": "a", "nodes": {
        "a": {"lines": ["Well?"], "choices": [{"text": "Ask", "if": [{"flag": "k"}], "goto": "b"}, {"text": "Bye."}]},
        "b": {"lines": ["Fine."], "then": [{"add_clue": "s"}]}}}]})");
    EXPECT_EQ(SameBothWays(), std::set<Key>{});
    EXPECT_EQ(Search().states, 1u);
}

TEST_F(StorySearchTest, ReductionKeepsWhatIsShown) {
    // Showing a thing found later opens a way: the node's offer depends on what there is to show.
    f.Map("T", "0,0,0,0\n", "103,-1,-1,-1\n");
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "ask"}]})");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "ask", "start": "a", "nodes": {
        "a": {"lines": ["?"], "choices": [{"text": "1", "goto": "b"}], "present": {"letter": "d", "default": "a"}},
        "b": {"lines": ["!"], "then": [{"set_flag": "asked"}]},
        "d": {"lines": ["!"], "then": [{"add_clue": "answer"}]}}}]})");
    f.Data("zones.json", R"({"zones": [{"id": "corner", "map": "X", "x": 0, "y": 0}]})");
    f.Data("triggers.json", R"({"triggers": [
        {"id": "1", "on": "ZoneEntered", "zone": "corner", "if": [{"flag": "asked"}], "then": [{"add_clue": "letter"}]}]})");
    EXPECT_EQ(SameBothWays(), std::set<Key>{});
    EXPECT_TRUE(AtEveryEnd(Search(), {"clue", "answer"}));
}

// ---- Which thing an argument names ----

// A kind's ArgSpec says where its argument names the thing: the search must
// find the same lockouts whatever the kind calls it there.
TEST_F(StorySearchTest, TheThingIsFoundUnderTheKindsOwnKey) {
    const auto shape = [](const char* key) { return ArgSpec::Object({ArgSpec::Name("item").Key(key), ArgSpec::Integer(1).Key("by")}); };
    AddHandIn("hand_in", "item", shape("item"));
    AddHandIn("hand_over_by_name", "name", shape("name"));
    const std::set<Key> either{{"clue", "a"}, {"clue", "b"}};
    TwoWantTheCard(R"({"hand_in": {"item": "StudentCard", "by": 1}})");
    EXPECT_EQ(SameBothWays(), either);
    TwoWantTheCard(R"({"hand_over_by_name": {"name": "StudentCard", "by": 1}})");
    EXPECT_EQ(SameBothWays(), either);
}

// A kind that has a topic but doesn't say where the thing is can't be relied
// on: every order is tried, and the result says why.
TEST_F(StorySearchTest, AnEffectThatDoesntSayWhatItTakesMakesEveryOrderTried) {
    AddHandIn("hand_in", "what", ArgSpec::Object({ArgSpec::Lines().Key("what"), ArgSpec::Integer(1).Key("by")}));
    TwoWantTheCard(R"({"hand_in": {"what": "StudentCard", "by": 1}})");
    const StorySearch::Result r = Search();
    EXPECT_FALSE(r.reduced);
    EXPECT_EQ(r.whyEveryOrder, "the effect \"hand_in\" doesn't say what it changes");
    EXPECT_TRUE(Missed(r).count({"clue", "a"}));
    EXPECT_TRUE(Missed(r).count({"clue", "b"}));
}

// ---- Where the search stops ----

// A count of moves, not a time: it stops at the same place every time, and
// what it then says of lockouts is no more than a whole search says.
TEST_F(StorySearchTest, StopsAfterSoManyMovesAtTheSamePlace) {
    for (const bool reduce : {true, false}) {
        const StorySearch::Result whole = Search(StorySearch::CAP, reduce);
        EXPECT_FALSE(whole.spent);
        EXPECT_FALSE(Search(StorySearch::CAP, reduce, whole.moves).spent) << "as many as it needs";
        ASSERT_GT(whole.moves, 2u);
        for (size_t most = 1; most < whole.moves; ++most) {
            const StorySearch::Result r = Search(StorySearch::CAP, reduce, most), again = Search(StorySearch::CAP, reduce, most);
            EXPECT_TRUE(r.spent) << most;
            EXPECT_EQ(r.moves, most);
            EXPECT_EQ(r.states, again.states) << most;
            for (const Key& thing : Missed(r)) EXPECT_TRUE(Missed(whole).count(thing)) << most << " moves: " << thing.second;
        }
    }
}

// Something handed out every time makes a new state every time: only the limit
// ends it, and the result says what it was. Whether the search takes it at once
// (nothing asks for the axe), in every order (105 takes it), or tries every order.
TEST_F(StorySearchTest, SaysWhatIsHandedOutWithoutEnd) {
    f.Data("items.json", R"({"items": [{"id": 300, "name": "Axe_Item", "category": "GENERAL", "texture": "Card.png"}]})");
    const std::string giver = R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"give_item": "Axe_Item"}]},
        {"id": 105, "texture": "Chief", "then": [)";
    for (const std::string other : {R"({"set_flag": "k"})", R"({"if": [{"has_item": "Axe_Item"}], "then": [{"take_item": "Axe_Item"}, {"set_flag": "k"}]})"})
        for (const bool reduce : {true, false}) {
            f.Data("npcs.json", giver + other + "]}]}");
            const StorySearch::Result r = Search(StorySearch::CAP, reduce, 100);
            EXPECT_TRUE(r.spent);
            EXPECT_NE(r.busyWith.find("the item \"Axe_Item\""), std::string::npos) << other << ": " << r.busyWith;
            EXPECT_NE(r.busyWith.find("talk to NPC 103 on T"), std::string::npos) << other << ": " << r.busyWith;
        }
}

// One conversation can have more ways through it than all the rest of a story:
// eight questions, each asked whenever the others haven't been. So each answer
// picked counts as a move, and the search stops in the middle of the talk.
TEST_F(StorySearchTest, AnswersPickedInAConversationAreMoves) {
    std::string choices, nodes;
    for (const char q : std::string("abcdefgh")) {
        choices += std::string(R"({"text": "About )") + q + R"(?", "goto": ")" + q + "\"}, ";
        nodes += std::string(", \"") + q + R"(": {"lines": ["Well."], "then": [{"set_flag": "asked_)" + q + R"("}], "goto": "ask"})";
    }
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "t"}]})");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "t", "start": "ask", "nodes": {"ask": {"lines": ["?"], "choices": [)" + choices +
                                 R"({"text": "Bye."}]})" + nodes + "}}]}");
    const StorySearch::Result r = Search(StorySearch::CAP, true, 1000);
    EXPECT_TRUE(r.spent);
    EXPECT_EQ(r.moves, 1000u);
    EXPECT_EQ(r.busyWith.rfind("one step (talk to NPC 103 on T: ", 0), 0u) << r.busyWith;
    EXPECT_TRUE(r.lockouts.empty());
}

// Quests that don't depend on each other multiply: the ones it was in the
// middle of are named, those that are the same whatever is done next aren't.
TEST_F(StorySearchTest, SaysWhichQuestsItWasInTheMiddleOf) {
    Story& story = game.AddModule(std::make_unique<Story>());
    RegisterStoryRules(rules, story);
    std::string npcs, map, quests = R"({"id": "calm"})", situations = R"({"id": "begun", "quest": "calm"})";
    for (int k = 1; k <= 3; ++k) {   // each: a clue only while its flag isn't set, and somebody who sets it
        const std::string n = std::to_string(k), flag = "\"k" + n + "\"";
        map += "10" + n + ",11" + n + ",";
        npcs += (k > 1 ? ", " : "") + (R"({"id": 10)" + n) + R"(, "texture": "Chief", "then": [{"if": [{"not_flag": )" + flag +
                R"(}], "then": [{"add_clue": "c)" + n + R"("}]}]}, {"id": 11)" + n + R"(, "texture": "Chief", "then": [{"set_flag": )" + flag + "}]}";
        quests += R"(, {"id": "q)" + n + "\"}";
        situations += R"(, {"id": "s)" + n + R"(", "quest": "q)" + n + R"(", "when": [{"flag": )" + flag + "}]}";
    }
    f.Map("T", "0,0,0,0,0,0,0\n", map + "-1\n");
    f.Data("npcs.json", R"({"npcs": [)" + npcs + "]}");
    const json outline = json::parse(R"({"quests": [)" + quests + R"(], "situations": [)" + situations + "]}");
    std::vector<std::string> errors;
    story.ReadIds(outline);
    story.Define(outline, rules, errors);
    ASSERT_EQ(errors, std::vector<std::string>{});

    const StorySearch::Result whole = Search();
    EXPECT_EQ(whole.busyWith, "");   // it wasn't stopped
    const StorySearch::Result r = Search(StorySearch::CAP, true, whole.moves / 2);
    EXPECT_TRUE(r.spent);
    EXPECT_EQ(r.busyWith, "the quests \"q1\", \"q2\" and \"q3\"");
}

// A way not followed is named by the move it is in, and by why.
TEST_F(StorySearchTest, SaysWhichWaysWerentFollowed) {
    std::string nodes;
    for (int i = 0; i < 14; ++i)   // fourteen questions, one after another
        nodes += (i ? ", \"n" : "\"n") + std::to_string(i) + R"(": {"lines": ["?"], "choices": [{"text": "Go on.", "goto": "n)" +
                 std::to_string(i + 1) + "\"}]}";
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "long"}]})");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "long", "start": "n0", "nodes": {)" + nodes +
                                 R"(, "n14": {"lines": ["!"], "then": [{"add_clue": "at_last"}]}}}]})");
    const StorySearch::Result r = Search();
    EXPECT_GT(r.cut, 0u);
    EXPECT_EQ(r.notFollowed, std::vector<std::string>{"a conversation 12 choices deep (talk to NPC 103 on T)"});
}

// Working out what the order can matter for ends too, however many ways there are
// through a conversation: here each of twelve topics offers the others, unless the
// way back was taken before.
TEST_F(StorySearchTest, TopicsThatAllLeadToEachOtherEnd) {
    json nodes;
    for (int i = 0; i < 12; ++i) {
        const std::string n = std::to_string(i);
        nodes["n" + n]["lines"] = "?";
        for (int j = 0; j < 12; ++j)
            nodes["n" + n]["choices"].push_back({{"text", "?"}, {"goto", "n" + std::to_string(j)},
                                                 {"if", {{"not_flag", "f" + std::to_string(j) + "_" + n}}},
                                                 {"then", {{"set_flag", "f" + n + "_" + std::to_string(j)}}}});
    }
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "d"}]})");
    f.Data("dialogues.json", json{{"dialogues", {{{"id", "d"}, {"start", "n0"}, {"nodes", nodes}}}}}.dump());
    EXPECT_TRUE(Search(StorySearch::CAP, true, 300).spent);
}

// Twelve conversations that each start any of the others: too many ways to look at
// for what the order can matter for, so every order is tried, and the result says so.
TEST_F(StorySearchTest, ConversationsThatAllStartEachOtherEnd) {
    json trees = json::array();
    for (int i = 0; i < 12; ++i) {
        json node = {{"lines", "?"}, {"choices", {{{"text", "Bye."}, {"then", {{"set_flag", "bye" + std::to_string(i)}}}}}}};
        for (int j = 0; j < 12; ++j)
            node["choices"].push_back({{"text", "?"}, {"then", {{"start_dialogue", "d" + std::to_string(j)}}}});
        trees.push_back({{"id", "d" + std::to_string(i)}, {"start", "a"}, {"nodes", {{"a", node}}}});
    }
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "d0"}]})");
    f.Data("dialogues.json", json{{"dialogues", trees}}.dump());
    const StorySearch::Result r = Search(StorySearch::CAP, true, 300);
    EXPECT_TRUE(r.spent);
    EXPECT_FALSE(r.reduced);
    EXPECT_NE(r.whyEveryOrder.find("conversations start each other"), std::string::npos) << r.whyEveryOrder;
}

// Each item given makes two more: the events of one talk double every round.
// The talk isn't followed, whether the search has a limit or not, and the rest is.
TEST_F(StorySearchTest, EventsThatMultiplyEndTheMove) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"give_item": "Axe_Item"}]},
                                     {"id": 105, "texture": "Chief", "then": [{"set_flag": "k"}]}]})");
    f.Data("triggers.json", R"({"triggers": [{"id": "more", "on": "ItemObtained", "then": [{"give_item": "Axe_Item"}, {"give_item": "Axe_Item"}]}]})");
    for (const bool reduce : {true, false}) {
        const StorySearch::Result r = Search(StorySearch::CAP, reduce);
        EXPECT_GT(r.cut, 0u);
        EXPECT_EQ(r.notFollowed, std::vector<std::string>{"triggers that keep causing each other (talk to NPC 103 on T)"});
        EXPECT_TRUE(AtEveryEnd(r, {"flag", "k"}));
        const StorySearch::Result limited = Search(StorySearch::CAP, reduce, 1000);   // the events count towards it
        EXPECT_TRUE(limited.spent);
        EXPECT_EQ(limited.moves, 1000u);
        EXPECT_NE(limited.busyWith.find("talk to NPC 103 on T"), std::string::npos) << limited.busyWith;
    }
}

// Two conversations asked for in one go come one after the other, as in the game, whether two
// events ask for them or one; so does what is behind a shop.
TEST_F(StorySearchTest, WhatWaitsBehindAConversationOrAShopStillComes) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"set_flag": "a"}, {"set_flag": "b"}, {"set_flag": "c"}]}]})");
    f.Data("dialogues.json", R"({"dialogues": [
        {"id": "d1", "start": "n", "nodes": {"n": {"lines": ["1"], "then": [{"add_clue": "one"}]}}},
        {"id": "d2", "start": "n", "nodes": {"n": {"lines": ["2"], "then": [{"add_clue": "two"}]}}},
        {"id": "d3", "start": "n", "nodes": {"n": {"lines": ["3"], "then": [{"add_clue": "three"}]}}}]})");
    f.Data("triggers.json", R"({"triggers": [
        {"id": "1", "on": "FlagChanged", "flag": "a", "once": true, "then": [{"start_dialogue": "d1"}]},
        {"id": "2", "on": "FlagChanged", "flag": "a", "once": true, "then": [{"start_dialogue": "d2"}]},
        {"id": "3", "on": "FlagChanged", "flag": "b", "once": true, "then": [{"shop": [{"itemName": "StudentCard"}]}]},
        {"id": "4", "on": "FlagChanged", "flag": "c", "once": true, "then": [{"start_dialogue": "d3"}]}]})");
    for (const bool reduce : {true, false}) {
        const StorySearch::Result r = Search(StorySearch::CAP, reduce);
        EXPECT_EQ(r.cut, 0u);
        for (const char* clue : {"one", "two", "three"}) EXPECT_TRUE(AtEveryEnd(r, {"clue", clue})) << clue;
    }
}

// Being seen is a step only on a map where they see somebody: here on X, not on T, where they look at a wall.
TEST_F(StorySearchTest, IsSeenOnlyWhereSomebodySees) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "sightRange": 2, "sightDirection": "Right", "flagOnInteract": "spotted"}]})");
    f.Data("triggers.json", R"({"triggers": [{"id": "1", "on": "FlagChanged", "flag": "spotted", "then": [{"add_clue": "seen"}]}]})");
    f.Map("T", "0,0,0,0\n", "103,999,-1,990\n");
    for (const bool reduce : {true, false}) {
        EXPECT_FALSE(AtSomeEnd(Search(StorySearch::CAP, reduce), {"clue", "seen"}));
        f.Map("X", "0,0,0\n0,0,0\n", "-1,990,-1\n103,-1,-1\n");
        EXPECT_TRUE(AtEveryEnd(Search(StorySearch::CAP, reduce), {"clue", "seen"}));
        f.Map("X", "0,0,0\n0,0,0\n", "-1,990,-1\n-1,-1,-1\n");
    }
}

// ---- What it can't be sure of ----

// 103 gives the flag x at the end of a talk too long to follow; 104 gives it
// (and a) unless b is set; 105 sets b. After 105, 103 may still give it.
TEST_F(StorySearchTest, ALockoutBesideAWayNotFollowedIsNotStatedAsAFact) {
    std::string nodes;
    for (int i = 0; i < 14; ++i)
        nodes += (i ? ", \"n" : "\"n") + std::to_string(i) + R"(": {"lines": ["?"], "choices": [{"text": "Go on.", "goto": "n)" +
                 std::to_string(i + 1) + "\"}]}";
    f.Data("dialogues.json", R"({"dialogues": [{"id": "long", "start": "n0", "nodes": {)" + nodes +
                                 R"(, "n14": {"lines": ["!"], "then": [{"set_flag": "x"}]}}}]})");
    f.Map("T", "0,0,0,0\n", "103,104,105,-1\n");
    const auto people = [&](const std::string& there) {
        f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", )" + there + R"("dialogue": "long"},
            {"id": 104, "texture": "Chief", "then": [{"if": [{"not_flag": "b"}], "then": [{"set_flag": ["a", "x"]}]}]},
            {"id": 105, "texture": "Chief", "then": [{"set_flag": "b"}]}]})");
    };
    const auto said = [&](bool reduce) {
        const StorySearch::Result r = Search(StorySearch::CAP, reduce);
        EXPECT_GT(r.cut, 0u);
        for (const auto& lockout : r.lockouts)
            if (lockout.thing == Key("flag", "x")) return StorySearch::Describe(lockout, *index, f.Root());
        return std::string("nothing of x");
    };
    for (const bool reduce : {true, false}) {
        people("");
        std::string text = said(reduce);
        EXPECT_NE(text.find("\"x\" may be missed for good"), std::string::npos) << text;
        EXPECT_NE(text.find("; not every way from there was followed"), std::string::npos) << text;
        EXPECT_EQ(text.find("can never"), std::string::npos) << text;

        people(R"("visibleIf": [{"not_flag": "b"}], )");   // gone after 105: nothing that wasn't followed can give it
        text = said(reduce);
        EXPECT_NE(text.find("\"x\" can be missed for good: a player who does this can never get it any more: "), std::string::npos) << text;
        EXPECT_EQ(text.find("not every way"), std::string::npos) << text;
    }
}

// The same where the steps taken at once have no end.
TEST_F(StorySearchTest, ALockoutBesideStepsWithoutEndIsNotStatedAsAFact) {
    f.Map("T", "0,0,0,0\n", "103,104,105,-1\n");
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"if": [{"not_flag": "b"}], "then": [{"add_clue": "early"}]}]},
        {"id": 104, "texture": "Chief", "then": [{"give_item": "Axe_Item"}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "b"}]}]})");
    const StorySearch::Result r = Search();
    EXPECT_GT(r.cut, 0u);
    ASSERT_EQ(Missed(r), std::set<Key>({{"clue", "early"}}));
    const std::string text = StorySearch::Describe(r.lockouts[0], *index, f.Root());
    EXPECT_NE(text.find("may be missed for good"), std::string::npos) << text;
}

// The search buys nothing: what can hang on a thing somebody sells isn't
// stated as a fact, what can't is.
TEST_F(StorySearchTest, ALockoutThatBuyingCouldUndoIsNotStatedAsAFact) {
    for (const bool sells : {false, true})
        for (const bool reduce : {true, false}) {
            TwoWantTheCard(R"({"take_item": "StudentCard"})");
            f.Map("T", "0,0,0,0\n", "103,300,105,106\n");
            std::ifstream in(fs::u8path(f.Root() + "/data/npcs.json"));
            json npcs = json::parse(in);
            in.close();
            npcs["npcs"].push_back({{"id", 106}, {"texture", "Chief"}, {"then", {{{"shop", {{{"itemName", sells ? "StudentCard" : "Axe_Item"}}}}}}}});
            f.Data("npcs.json", npcs.dump());
            const StorySearch::Result r = Search(StorySearch::CAP, reduce);
            ASSERT_TRUE(Missed(r).count({"clue", "a"}));
            for (const auto& lockout : r.lockouts) {
                const std::string text = StorySearch::Describe(lockout, *index, f.Root());
                EXPECT_EQ(text.find("may be missed for good") != std::string::npos, sells) << text;
                EXPECT_EQ(text.find("; what shops sell wasn't bought") != std::string::npos, sells) << text;
            }
        }
}

// Only a lockout that a bought thing could undo, itself or through other
// things, is unsure: the clue "early" goes when flag b is set.
TEST_F(StorySearchTest, OnlyALockoutThatHangsOnABoughtThingIsUnsure) {
    f.Map("T", "0,0,0,0,0,0\n", "103,104,105,106,107,-1\n");
    const std::string always = R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"if": [{"not_flag": "b"}], "then": [{"add_clue": "early"}]}]},
        {"id": 104, "texture": "Chief", "then": [{"set_flag": "b"}]},
        {"id": 105, "texture": "Chief", "then": [{"shop": [{"itemName": "Axe_Item", "quantity": QUANTITY}]}]},)";
    struct Case {
        const char* npcs;       // 106 and 107
        const char* triggers;
        const char* quantity;
        bool unsure;
    };
    const char* greets = R"({"id": 106, "texture": "Chief", "dialogue": [{"if": [{"has_item": "Axe_Item"}], "lines": ["An axe!"]}]})";
    const char* clears = R"({"id": 106, "texture": "Chief", "then": [{"if": [{"has_item": "Axe_Item"}], "then": [{"clear_flag": "b"}]}]})";
    const char* chain = R"({"id": 106, "texture": "Chief", "then": [{"if": [{"has_item": "Axe_Item"}], "then": [{"set_flag": "c"}]}]},
                           {"id": 107, "texture": "Chief", "visibleIf": [{"flag": "c"}], "then": [{"add_clue": "early"}]})";
    const char* flag = R"({"id": 106, "texture": "Chief", "then": [{"if": [{"has_item": "Axe_Item"}], "then": [{"set_flag": "c"}]}]})";
    const char* nobody = R"({"id": 106, "texture": "Chief"})";
    const char* away = R"({"id": 106, "texture": "Chief", "then": [{"if": [{"has_item": "Axe_Item"}], "then": [{"warp": "NTUT 1 0"}]}]})";
    for (const Case& c : {Case{greets, "", "1", false}, Case{clears, "", "1", true}, Case{clears, "", "0", false}, Case{chain, "", "1", true},
                          Case{flag, "", "1", false}, Case{away, "", "1", true},
                          Case{flag, R"({"id": "t", "on": "FlagChanged", "flag": "c", "then": [{"add_clue": "early"}]})", "1", true},
                          Case{flag, R"({"id": "t", "on": "FlagChanged", "flag": "d", "then": [{"add_clue": "early"}]})", "1", false},
                          Case{flag, R"({"id": "t", "on": "NpcTalkedTo", "npc": 106, "if": [{"flag": "never"}], "then": [{"add_clue": "early"}]})", "1", true},
                          Case{nobody, R"({"id": "t", "on": "ItemObtained", "item": "Axe_Item", "then": [{"add_clue": "early"}]})", "1", true},
                          Case{nobody, R"({"id": "t", "on": "ItemObtained", "then": [{"add_clue": "early"}]})", "1", true},
                          Case{nobody, R"({"id": "t", "on": "ItemObtained", "then": [{"add_clue": "early"}]})", "0", false}})
        for (const bool reduce : {true, false}) {
            SCOPED_TRACE(std::string(c.npcs) + c.triggers + c.quantity + (reduce ? " reduced" : " plain"));
            std::string npcs = always + c.npcs + "]}";
            npcs.replace(npcs.find("QUANTITY"), 8, c.quantity);
            f.Data("npcs.json", npcs);
            f.Data("triggers.json", std::string(R"({"triggers": [)") + c.triggers + "]}");
            screen.sold.clear();
            const StorySearch::Result r = Search(StorySearch::CAP, reduce);
            EXPECT_EQ(r.unbought.empty(), std::string(c.quantity) == "0");
            const auto lost = std::find_if(r.lockouts.begin(), r.lockouts.end(), [](const auto& l) { return l.thing == Key{"clue", "early"}; });
            ASSERT_NE(lost, r.lockouts.end());
            EXPECT_EQ(lost->unsure, c.unsure ? "what shops sell wasn't bought" : "");
        }
}

// A "present" with a "default" takes whatever is shown, so also what was only bought.
TEST_F(StorySearchTest, WhatADefaultTakesMayHaveBeenBought) {
    Presentables things;
    things.topic = "item";
    things.list = [](const GameContext& g) {
        std::vector<std::pair<std::string, std::string>> out;
        for (const auto& [name, item] : g.Player().GetInventory())
            if (item.quantity > 0) out.emplace_back(name, name);
        return out;
    };
    dialogues.SetPresentables(things);
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"if": [{"not_flag": "b"}], "then": [{"add_clue": "early"}]}]},
        {"id": 104, "texture": "Chief", "then": [{"set_flag": "b"}]},
        {"id": 105, "texture": "Chief", "then": [{"shop": [{"itemName": "Axe_Item"}]}]},
        {"id": 106, "texture": "Chief", "dialogue": "shown"}]})");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "shown", "start": "a", "nodes": {
        "a": {"lines": ["?"], "present": {"StudentCard": "u", "default": "t"}},
        "u": {"lines": ["No."]},
        "t": {"lines": ["!"], "then": [{"add_clue": "early"}]}}}]})");
    for (const bool there : {true, false}) {   // whoever takes it stands on a map or not
        f.Map("T", "0,0,0,0\n", there ? "103,104,105,106\n" : "103,104,105,-1\n");
        const StorySearch::Result r = Search();
        EXPECT_EQ(r.unbought, there ? std::set<std::string>{"Axe_Item"} : std::set<std::string>{});
        ASSERT_EQ(Missed(r), std::set<Key>({{"clue", "early"}}));
        EXPECT_EQ(r.lockouts[0].unsure, there ? "what shops sell wasn't bought" : "");
    }
}

// What an NPC does after a talk waits for its end, and only a bought thing may end it.
TEST_F(StorySearchTest, ATalkThatABoughtThingEndsMakesItUnsure) {
    f.Map("T", "0,0,0,0\n", "103,104,105,106\n");
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "then": [{"if": [{"not_flag": "b"}], "then": [{"add_clue": "early"}]}]},
        {"id": 104, "texture": "Chief", "then": [{"set_flag": "b"}]},
        {"id": 105, "texture": "Chief", "then": [{"shop": [{"itemName": "Axe_Item"}]}]},
        {"id": 106, "texture": "Chief", "dialogue": "hub", "then": [{"add_clue": "early"}]}]})");
    f.Data("dialogues.json", R"({"dialogues": [{"id": "hub", "start": "a", "nodes": {
        "a": {"lines": ["?"], "choices": [{"text": "Here.", "if": [{"has_item": "Axe_Item"}], "goto": "out"}, {"text": "Again.", "goto": "a"}]},
        "out": {"lines": ["!"]}}}]})");
    const StorySearch::Result r = Search();
    ASSERT_EQ(Missed(r), std::set<Key>({{"clue", "early"}}));
    EXPECT_NE(r.lockouts[0].unsure.find("what shops sell wasn't bought"), std::string::npos) << r.lockouts[0].unsure;
}

// ---- The Finals ----

namespace {

// The search takes seconds in a Debug build: the tests share one.
const ContentTools::StoryCheck& Finals() {
    InitDatabasesOnce();
    static const ContentTools::StoryCheck check = ContentTools::SearchStory();
    return check;
}

}  // namespace

// A story.json with endings and remembered choices, and somebody with a letter: bring it, or
// burn it. Once answered there is nothing more to choose.
class EndingSearchTest : public StorySearchTest {
protected:
    void SetUp() override {
        StorySearchTest::SetUp();
        RegisterStoryRules(rules, story);
        RegisterEndingRules(rules, story, screen);
    }
    void Outline(const std::string& text) {
        f.Data("story.json", text);
        std::vector<std::string> errors;
        story.ReadIds(json::parse(text));
        story.Define(json::parse(text), rules, errors);
        EXPECT_EQ(errors, std::vector<std::string>{});
    }
    void Letter() {
        f.Map("T", "0,0,0,0\n", "103,-1,-1,-1\n");
        f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "letter"}]})");
        f.Data("dialogues.json", R"({"dialogues": [{"id": "letter",
            "start": [{"if": [{"any": [{"flag": "picked_bring"}, {"flag": "picked_burn"}]}], "node": "done"}, {"node": "ask"}],
            "nodes": {"done": {"lines": ["Well."]}, "ask": {"lines": ["The letter?"], "choices": [
                {"text": "Bring it.", "then": [{"set_flag": "picked_bring"}, {"clear_flag": "picked_burn"}, {"ending": "home"}]},
                {"text": "Burn it.", "then": [{"set_flag": "picked_burn"}, {"clear_flag": "picked_bring"}, {"ending": "ashes"}]}]}}}]})");
    }

    Story& story = game.AddModule(std::make_unique<Story>());
};

constexpr const char* LETTER_STORY = R"({"situations": [],
    "flags": {"picked_bring": {"about": "Brought the letter"CHOICE}, "picked_burn": {"about": "Burned it"CHOICE}},
    "endings": [{"id": "home", "title": "Home", "pages": [{"lines": ["Home."]}]},
                {"id": "ashes", "title": "Ashes", "pages": [{"if": [{"flag": "picked_burn"}], "lines": ["Smoke."], "else": ["Nothing."]}]}]})";

std::string LetterStory(bool choice) {
    std::string text = LETTER_STORY;
    for (size_t at; (at = text.find("CHOICE")) != std::string::npos;) text.replace(at, 6, choice ? R"(, "choice": true)" : "");
    return text;
}

// One answer shuts out the other: that is what a choice is for. A flag story.json calls one isn't missed.
TEST_F(EndingSearchTest, ARememberedChoiceIsMeantToBeMissed) {
    Letter();
    Outline(LetterStory(false));
    EXPECT_EQ(Missed(Search()), (std::set<Key>{{"flag", "picked_bring"}, {"flag", "picked_burn"}}));
    Outline(LetterStory(true));
    const StorySearch::Result r = Search();
    EXPECT_EQ(Missed(r), std::set<Key>{});
    EXPECT_TRUE(r.reduced) << r.whyEveryOrder;   // the quick search stays on with endings
}

// What else is lost beside it still is.
TEST_F(EndingSearchTest, ALockoutBesideAChoiceIsStillFound) {
    Letter();
    f.Map("T", "0,0,0,0\n", "103,-1,104,105\n");
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "letter"},
        {"id": 104, "texture": "Chief", "then": [{"if": [{"not_flag": "got_key"}], "then": [{"add_clue": "early"}]}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "got_key"}]}]})");
    Outline(LetterStory(true));
    EXPECT_EQ(SameBothWays(), std::set<Key>({{"clue", "early"}}));
}

// An ending costs the search nothing: it plays on, in as many moves as without.
TEST_F(EndingSearchTest, PlaysOnAfterAnEnding) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"if": [{"not_flag": "got_key"}], "then": [{"add_clue": "early"}]}]},
        {"id": 105, "texture": "Chief", "then": [{"set_flag": "got_key"}]}]})");
    Outline(LetterStory(true));
    const StorySearch::Result without = Search();
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "then": [{"ending": "ashes"}, {"if": [{"not_flag": "got_key"}], "then": [{"add_clue": "early"}]}]},
        {"id": 105, "texture": "Chief", "then": [{"ending": "home"}, {"set_flag": "got_key"}]}]})");
    const StorySearch::Result with = Search();
    EXPECT_TRUE(with.reduced) << with.whyEveryOrder;
    EXPECT_EQ(with.moves, without.moves);
    EXPECT_EQ(with.states, without.states);
    EXPECT_EQ(with.sensitive, without.sensitive);
    EXPECT_EQ(Missed(with), Missed(without));
}

// A page that asks about a thing only chooses its words: buying or selling the thing opens nothing.
TEST_F(EndingSearchTest, APageThatAsksAboutAThingOnSaleWaitsForNothing) {
    Letter();
    f.Map("T", "0,0,0,0\n", "103,-1,105,-1\n");
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "letter"},
        {"id": 105, "texture": "Chief", "then": [{"shop": [{"itemName": "Axe_Item", "quantity": 1}]}]}]})");
    json outline = json::parse(LetterStory(true));
    outline["endings"][0]["pages"].push_back({{"if", {{{"has_item", "Axe_Item"}}}}, {"lines", {"An axe."}}});
    Outline(outline.dump());
    const StorySearch::Result r = Search();
    EXPECT_EQ(r.unbought, std::set<std::string>{});
    EXPECT_EQ(r.unsold, std::set<std::string>{});
}

TEST(StorySearchFinals, ProofIsReachableInEveryEnd) {
    const ContentTools::StoryCheck& check = Finals();
    EXPECT_FALSE(check.result.capped);
    EXPECT_EQ(check.result.cut, 0u);
    EXPECT_TRUE(AtEveryEnd(check.result, {"clue", "sealed_by_professor"}));
    EXPECT_TRUE(AtEveryEnd(check.result, {"clue", "red_ink"}));
    EXPECT_TRUE(AtEveryEnd(check.result, {"screen", "accusation"}));
}

// Any new lockout fails this: fix the content, or (if it is meant) add it here
// and to the warnings counted in CLAUDE.md and CONTENT.md.
TEST(StorySearchFinals, FinalsLockoutsAreTheKnownOnes) {
    const ContentTools::StoryCheck& check = Finals();
    EXPECT_EQ(Missed(check.result), std::set<Key>{});
    for (const auto& w : check.warnings) ADD_FAILURE() << w;
}

TEST(StorySearchFinals, ReportsSearchTime) {
    const ContentTools::StoryCheck& check = Finals();
    std::cout << "story search: " << check.result.states << " states, " << check.result.moves << " moves, "
              << check.result.ends.size() << " end(s), " << check.result.sensitive << " order-sensitive things, "
              << check.result.seconds << " s\n";
    EXPECT_TRUE(check.result.reduced);
    EXPECT_LT(check.result.seconds, 10.0);
}

// --check stops at CHECK_MOVES (StorySearch.hpp), four times what this story needed when
// that was measured (3,265 moves; the limit takes 10 to 15 s in a Debug build). If it is
// no longer twice as much, the story has grown: measure again and raise it.
TEST(StorySearchFinals, NeedsLessThanHalfOfWhatCheckPlays) {
    EXPECT_FALSE(Finals().result.spent);
    EXPECT_LT(Finals().result.moves * 2, StorySearch::CHECK_MOVES);
}

// Phase 12's bug, put back on a copy of the game: a player who gets the card
// from the Chief first never meets the TA (met_ta1), so never gets the TA's
// clue. The search must say so.
TEST(StorySearchFinals, FindsTheTaLockoutWithoutTheFix) {
    InitDatabasesOnce();
    const std::string real = ResourcePaths::Root();
    const fs::path dir = fs::temp_directory_path() /
                         ("rpgengine_story_search_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    for (const char* folder : {"data", "maps"}) fs::copy(fs::u8path(real) / folder, dir / folder, fs::copy_options::recursive);
    {
        std::ifstream in(dir / "data" / "npcs.json", std::ios::binary);
        json npcs = json::parse(in);
        for (auto& npc : npcs["npcs"])
            if (npc["id"] == 101) npc["then"][0].erase("else");
        std::ofstream(dir / "data" / "npcs.json", std::ios::binary) << npcs.dump(2);
    }
    const std::string before = ResourcePaths::Detail::UseRoot(dir.generic_u8string());
    const ContentTools::StoryCheck check = ContentTools::SearchStory();
    ResourcePaths::Detail::UseRoot(before);
    std::error_code ec;
    fs::remove_all(dir, ec);

    EXPECT_EQ(Missed(check.result), (std::set<Key>{{"clue", "ta_handed_over_card"}, {"flag", "met_ta1"}}));
    ASSERT_EQ(check.warnings.size(), 2u);
    const auto names = [&](const std::string& text) {
        return std::any_of(check.warnings.begin(), check.warnings.end(), [&](const std::string& w) { return w.find(text) != std::string::npos; });
    };
    EXPECT_TRUE(names("the clue \"ta_handed_over_card\" can be missed for good"));
    EXPECT_TRUE(names("talk to NPC 119")) << check.warnings[0];   // the Chief, who closes it
}
