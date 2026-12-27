// Conditions, effects, events, NPC rules, triggers and the Casebook, without a window.
#include "Casebook.hpp"
#include "GameFlags.hpp"
#include "NpcRules.hpp"
#include "ContentTools.hpp"
#include "Rules.hpp"
#include "StoryState.hpp"
#include "Story.hpp"
#include "TestHelpers.hpp"
#include "Triggers.hpp"

#include <algorithm>

using json = nlohmann::json;

class RulesTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        GameFlags::Flags.clear();
        RegisterEngineRules(rules, screen);
        RegisterCasebookRules(rules, casebook);
    }
    void TearDown() override { GameFlags::Flags.clear(); }

    Conditions When(const json& j) {
        std::vector<std::string> errors;
        auto c = rules.ParseConditions(j, "test", errors);
        EXPECT_TRUE(errors.empty()) << errors.front();
        return c;
    }
    bool Holds(const json& j) { return rules.Holds(When(j), game); }

    // Runs effects; returns the `say` lines.
    std::vector<std::string> Run(const json& j) {
        std::vector<std::string> errors;
        const auto effects = rules.ParseEffects(j, "test", errors);
        EXPECT_TRUE(errors.empty()) << errors.front();
        EffectResult out;
        rules.Run(effects, game, out);
        return out.dialogue;
    }

    // The errors from parsing `j` as effects.
    std::vector<std::string> EffectErrors(const json& j) {
        std::vector<std::string> errors;
        rules.ParseEffects(j, "f.json: then", errors);
        return errors;
    }

    TestCharacter player;
    GameContext game{player};
    RecordingScreen screen;
    Casebook casebook;
    Rules rules;
};

// ---- Registration ----

TEST_F(RulesTest, EngineAndCasebookKindsAreRegistered) {
    EXPECT_EQ(rules.ConditionKinds(), (std::vector<std::string>{"all", "any", "flag", "has_clue", "has_item",
                                                                "not", "not_flag"}));
    EXPECT_EQ(rules.EffectKinds(), (std::vector<std::string>{"add_clue", "clear_flag", "give_item", "if", "say",
                                                             "set_flag", "shop", "take_item", "warp"}));
    EXPECT_EQ(rules.EventTypes(), (std::vector<std::string>{"ClueAdded", "DialogueEnded", "FlagChanged",
                                                            "ItemObtained", "MapEntered", "NpcTalkedTo", "PropExamined", "ZoneEntered"}));
    ASSERT_NE(rules.EventFields("MapEntered"), nullptr);
    EXPECT_EQ(*rules.EventFields("MapEntered"), std::vector<std::string>{"map"});
    EXPECT_EQ(rules.EventFields("Nope"), nullptr);
}

TEST_F(RulesTest, RegisteringAKindAgainReplacesIt) {
    rules.AddEffect("say", [](GameContext&, const json&, EffectResult& out) { out.dialogue.push_back("replaced"); },
                    {});
    EXPECT_EQ(Run({{"say", "hi"}}), std::vector<std::string>{"replaced"});
}

// ---- Conditions ----

TEST_F(RulesTest, FlagConditions) {
    EXPECT_TRUE(Holds(json::array()));   // nothing to check
    EXPECT_FALSE(Holds({{"flag", "a"}}));
    EXPECT_TRUE(Holds({{"not_flag", "a"}}));
    game.SetFlag("a");
    EXPECT_TRUE(Holds({{"flag", "a"}}));
    EXPECT_TRUE(Holds(json::array({{{"flag", "a"}}, {{"not_flag", "b"}}})));   // all must hold
    EXPECT_FALSE(Holds(json::array({{{"flag", "a"}}, {{"flag", "b"}}})));
}

TEST_F(RulesTest, AWatcherHearsEveryConditionTestedAndEffectRun) {
    std::vector<std::string> heard;
    rules.Watch([&](const std::string& kind, const json& arg) { heard.push_back(kind + " " + arg.dump()); });
    game.SetFlag("a");
    EXPECT_TRUE(Holds({{"any", {{{"flag", "b"}}, {{"not", {{"flag", "c"}}}}}}}));
    Run({{{"if", {{{"flag", "a"}}}}, {"then", {{{"set_flag", "d"}}}}}});
    EXPECT_EQ(heard, (std::vector<std::string>{"flag \"b\"", "flag \"c\"", "flag \"a\"", "set_flag \"d\""}));   // any, not and if are not told
    EXPECT_TRUE(game.Flag("d"));   // watching changes nothing
    rules.Watch(nullptr);
    Holds({{"flag", "b"}});
    EXPECT_EQ(heard.size(), 4u);
}

TEST_F(RulesTest, AnyAllAndNot) {
    game.SetFlag("a");
    EXPECT_TRUE(Holds({{"any", {{{"flag", "b"}}, {{"flag", "a"}}}}}));
    EXPECT_FALSE(Holds({{"any", {{{"flag", "b"}}, {{"flag", "c"}}}}}));
    EXPECT_FALSE(Holds({{"any", json::array()}}));
    EXPECT_TRUE(Holds({{"all", {{{"flag", "a"}}, {{"not", {{"flag", "b"}}}}}}}));
    EXPECT_FALSE(Holds({{"not", {{"flag", "a"}}}}));
}

TEST_F(RulesTest, HasItemCountsItems) {
    EXPECT_FALSE(Holds({{"has_item", "StudentCard"}}));
    player.AddItem("StudentCard", ItemCategory::KEY_ITEMS, 2);
    EXPECT_TRUE(Holds({{"has_item", "StudentCard"}}));
    EXPECT_TRUE(Holds({{"has_item", {{"item", "StudentCard"}, {"count", 2}}}}));
    EXPECT_FALSE(Holds({{"has_item", {{"item", "StudentCard"}, {"count", 3}}}}));
}

// ---- Effects ----

TEST_F(RulesTest, FlagEffects) {
    Run(json::array({{{"set_flag", "a"}}, {{"set_flag", {"b", "c"}}}}));
    EXPECT_TRUE(game.Flag("a") && game.Flag("b") && game.Flag("c"));
    Run({{"clear_flag", {"a", "b"}}});
    EXPECT_FALSE(game.Flag("a") || game.Flag("b"));
    EXPECT_TRUE(game.Flag("c"));
}

TEST_F(RulesTest, GiveItemUsesTheCategoryFromItemsJson) {
    Run({{"give_item", "StudentCard"}});
    Run({{"give_item", {{"item", "Axe_Item"}, {"count", 3}}}});
    EXPECT_EQ(game.ItemCount("StudentCard"), 1);
    EXPECT_EQ(game.ItemCount("Axe_Item"), 3);
    EXPECT_EQ(player.GetInventory().at("StudentCard").category, ItemCategory::KEY_ITEMS);
}

TEST_F(RulesTest, TakeItemTakesOnlyWhatThePlayerHas) {
    player.AddItem("Axe_Item", ItemCategory::KEY_ITEMS, 2);
    Run({{"take_item", {{"item", "Axe_Item"}, {"count", 3}}}});
    EXPECT_EQ(game.ItemCount("Axe_Item"), 2);   // not enough: nothing taken
    Run({{"take_item", "Axe_Item"}});
    EXPECT_EQ(game.ItemCount("Axe_Item"), 1);
}

TEST_F(RulesTest, SayCollectsLinesInOrder) {
    EXPECT_EQ(Run(json::array({{{"say", "one"}}, {{"say", {"two", "three"}}}})),
              (std::vector<std::string>{"one", "two", "three"}));
}

TEST_F(RulesTest, ScreenEffectsCallTheScreen) {
    Run({{"warp", "Class12F 4 7"}});
    Run({{"shop", {{{"itemName", "StudentCard"}, {"quantity", 2}}, {{"itemName", "Axe_Item"}}}}});
    EXPECT_EQ(screen.calls, (std::vector<std::string>{"Warp Class12F 4 7", "OpenShop"}));
    ASSERT_EQ(screen.shopItems.size(), 2u);
    EXPECT_EQ(screen.shopItems[0].quantity, 2);
    EXPECT_EQ(screen.shopItems[1].quantity, -1);   // unlimited
}

TEST_F(RulesTest, IfThenElse) {
    const json effect = {{"if", {{{"flag", "met"}}}}, {"then", {{{"say", "again"}}}}, {"else", {{{"say", "hello"}}, {{"set_flag", "met"}}}}};
    EXPECT_EQ(Run(effect), std::vector<std::string>{"hello"});
    EXPECT_EQ(Run(effect), std::vector<std::string>{"again"});
}

TEST_F(RulesTest, OnceOnlyGiftAsInNpcsJson) {
    // What the TA does: give the card the first time only.
    const json then = {{{"if", {{{"not_flag", "met_ta1"}}}}, {"then", {{{"give_item", "StudentCard"}}, {{"set_flag", "met_ta1"}}}}}};
    Run(then);
    Run(then);
    EXPECT_EQ(game.ItemCount("StudentCard"), 1);
}

// ---- Errors name the file and field ----

TEST_F(RulesTest, UnknownKindsAndBadArgumentsAreReported) {
    EXPECT_EQ(EffectErrors({{"giv_item", "StudentCard"}}),
              std::vector<std::string>{"f.json: then: unknown effect \"giv_item\""});
    EXPECT_EQ(EffectErrors(json::array({{{"say", "ok"}}, {{"give_item", "Lamb"}}})),
              std::vector<std::string>{"f.json: then[1]: give_item: unknown item \"Lamb\" (not in items.json)"});
    EXPECT_EQ(EffectErrors({{"warp", "Nowhere 1 2"}}),
              std::vector<std::string>{"f.json: then: warp: no map \"Nowhere\" in Resources/maps"});
    EXPECT_EQ(EffectErrors({{"warp", "Class12F 1"}}),
              std::vector<std::string>{"f.json: then: warp: expected \"MAP X Y\", got \"Class12F 1\""});
    EXPECT_EQ(EffectErrors({{"set_flag", ""}}),
              std::vector<std::string>{"f.json: then: set_flag: expected a name, got \"\""});
    EXPECT_EQ(EffectErrors({{"set_flag", "a"}, {"say", "b"}}).size(), 1u);   // two kinds in one object
    EXPECT_EQ(EffectErrors({{"shop", {{{"itemName", "Potion"}}}}}),
              std::vector<std::string>{"f.json: then: shop: unknown item \"Potion\" (not in items.json)"});
}

TEST_F(RulesTest, ErrorsInsideAnIfNameThePath) {
    EXPECT_EQ(EffectErrors({{"if", {{{"flagg", "a"}}}}, {"then", {{{"say", "x"}}}}}),
              std::vector<std::string>{"f.json: then.if[0]: unknown condition \"flagg\""});
    EXPECT_EQ(EffectErrors({{"if", {{"flag", "a"}}}, {"then", {{{"say", 3}}}}}),
              std::vector<std::string>{"f.json: then.then[0]: say: expected a line or a list of lines"});
    EXPECT_EQ(EffectErrors({{"if", {{"flag", "a"}}}, {"than", json::array()}}).size(), 1u);
    EXPECT_EQ(EffectErrors({{"if", {{"flag", "a"}}}}),
              std::vector<std::string>{"f.json: then: an if needs \"then\" or \"else\""});
}

TEST_F(RulesTest, BrokenPartsAreLeftOut) {
    std::vector<std::string> errors;
    const auto effects =
        rules.ParseEffects(json::array({{{"say", "ok"}}, {{"nope", 1}}, {{"set_flag", "x"}}}), "w", errors);
    EXPECT_EQ(errors.size(), 1u);
    ASSERT_EQ(effects.size(), 2u);
    EXPECT_EQ(effects[1].kind, "set_flag");
}

// ---- Events ----

TEST_F(RulesTest, FlagsAndItemsEmitEvents) {
    game.SetFlag("a");
    game.SetFlag("a");             // no change: no event
    game.SetFlag("never", false);  // unset counts as false: no event
    player.AddItem("Axe_Item", ItemCategory::KEY_ITEMS, 1);   // not through GameContext: no event
    game.GiveItem("StudentCard", ItemCategory::KEY_ITEMS, 2);
    game.SetFlag("a", false);
    EXPECT_EQ(game.TakeEvents(), (std::vector<GameEvent>{
                                     {"FlagChanged", {{"flag", "a"}, {"value", "true"}}},
                                     {"ItemObtained", {{"item", "StudentCard"}, {"count", "2"}}},
                                     {"FlagChanged", {{"flag", "a"}, {"value", "false"}}},
                                 }));
    EXPECT_TRUE(game.TakeEvents().empty());
    EXPECT_FALSE(game.HasEvents());
}

// ---- NPC rules (npcs.json) ----

TEST_F(RulesTest, NpcRulesFromJson) {
    const json npc = json::parse(R"({
        "id": 7,
        "visibleIf": [{ "not_flag": "gone" }],
        "dialogue": [
            { "if": [{ "flag": "met" }], "lines": ["Again?"] },
            { "lines": ["Hello.", "Nice to meet you."] }
        ],
        "then": [{ "set_flag": "met" }]
    })");
    std::vector<std::string> errors;
    const NpcRules r = ParseNpcRules(npc, rules, "npcs.json: NPC 7", errors);
    ASSERT_TRUE(errors.empty()) << errors.front();

    EXPECT_TRUE(rules.Holds(r.visibleIf, game));
    EXPECT_EQ(ChooseSpeech(r, rules, game).lines, (std::vector<std::string>{"Hello.", "Nice to meet you."}));
    EffectResult out;
    rules.Run(r.then, game, out);
    EXPECT_EQ(ChooseSpeech(r, rules, game).lines, std::vector<std::string>{"Again?"});
    game.SetFlag("gone");
    EXPECT_FALSE(rules.Holds(r.visibleIf, game));
}

TEST_F(RulesTest, NpcWithoutAMatchingLineSaysNothing) {
    std::vector<std::string> errors;
    const NpcRules r = ParseNpcRules(json::parse(R"({"dialogue": [{"if": {"flag": "x"}, "lines": ["hi"]}]})"),
                                     rules, "n", errors);
    EXPECT_TRUE(ChooseSpeech(r, rules, game).lines.empty());
}

TEST_F(RulesTest, NpcLooksChangeWithTheFirstThatHolds) {
    std::vector<std::string> errors;
    const NpcRules r = ParseNpcRules(json::parse(R"({"texture": "Boy", "looks": [
        {"if": {"flag": "wet"}, "texture": "Boy_Wet"}, {"if": {"flag": "warm"}, "texture": "Boy_Warm"}]})"), rules, "n", errors);
    ASSERT_TRUE(errors.empty()) << errors.front();
    EXPECT_EQ(LookNow(r, rules, game), "");   // its own texture
    game.SetFlag("warm");
    EXPECT_EQ(LookNow(r, rules, game), "Boy_Warm");
    game.SetFlag("wet");
    EXPECT_EQ(LookNow(r, rules, game), "Boy_Wet");
}

TEST_F(RulesTest, NpcLooksAreChecked) {
    std::vector<std::string> errors;
    ParseNpcRules(json::parse(R"({"looks": [{"texture": ""}, {"if": {"flg": "x"}, "texture": "A"}]})"), rules, "n", errors);
    EXPECT_EQ(errors, (std::vector<std::string>{"n: looks[0]: expected {\"if\": [...], \"texture\": \"Name\"}",
                                                "n: looks[1].if: unknown condition \"flg\""}));
    errors.clear();
    ParseNpcRules(json::parse(R"({"looks": "A"})"), rules, "n", errors);
    EXPECT_EQ(errors, std::vector<std::string>{"n: looks: expected a list of {\"if\": [...], \"texture\": \"Name\"}"});
}

TEST_F(RulesTest, NpcProblemsNameTheNpcAndField) {
    const json file = json::parse(R"({ "npcs": [
        { "id": 101, "action": "GIVE_ITEM", "flagToHide": "x" },
        { "id": 102, "dialogue": { "default": ["old format"] } },
        { "id": 103, "dialogue": [{ "if": [{ "flag": "a" }], "lines": ["ok"], "mood": "sad" }],
          "then": [{ "give_item": "Lamb" }], "visibleIf": [{ "hasitem": "x" }] }
    ]})");
    EXPECT_EQ(CheckNpcs(file, rules), (std::vector<std::string>{
                                          "npcs.json: NPC 101: \"action\" was replaced by then",
                                          "npcs.json: NPC 101: \"flagToHide\" was replaced by visibleIf",
                                          "npcs.json: NPC 102: dialogue: expected a list of {\"if\": [...], \"lines\": [...]} or the id of a dialogue",
                                          "npcs.json: NPC 103: visibleIf[0]: unknown condition \"hasitem\"",
                                          "npcs.json: NPC 103: then[0]: give_item: unknown item \"Lamb\" (not in items.json)",
                                          "npcs.json: NPC 103: dialogue[0]: unexpected \"mood\" (if, lines)",
                                      }));
    EXPECT_EQ(CheckNpcs(json::object(), rules),
              std::vector<std::string>{"npcs.json: missing the top-level \"npcs\" array"});
}

// ---- Triggers ----

class TriggersTest : public RulesTest {
protected:
    std::vector<std::string> Define(const std::string& text) {
        std::vector<std::string> errors;
        triggers.Define(json::parse(text), rules, errors);
        return errors;
    }
    // Handles one event; returns the `say` lines.
    std::vector<std::string> Fire(const GameEvent& event) {
        EffectResult out;
        triggers.Handle(event, game, rules, out);
        return out.dialogue;
    }
    Triggers triggers;
};

// What asks for a shop keeps the rest waiting: the later triggers on the same event, not fired
// yet, and the events behind it, before those the effects added.
TEST_F(TriggersTest, WhatOpensSomethingKeepsTheRestWaiting) {
    ASSERT_TRUE(Define(R"({ "triggers": [
        { "id": "other", "on": "MapEntered", "map": "Hall", "once": true, "then": [{ "say": "Hall." }] },
        { "id": "shop", "on": "MapEntered", "map": "Study", "once": true, "then": [{ "set_flag": "open" }, { "say": "Shop." }] },
        { "id": "after", "on": "MapEntered", "map": "Study", "once": true, "then": [{ "say": "After." }] }
    ]})").empty());
    game.SetFlag("open", false);
    game.TakeEvents();
    game.Emit({"MapEntered", {{"map", "Study"}}});
    game.Emit({"MapEntered", {{"map", "Hall"}}});
    const auto next = [&](bool stops) {
        EffectResult out;
        triggers.HandleNext(game, rules, out, [&] { return stops && game.Flag("open"); });
        return out.dialogue;
    };
    EXPECT_EQ(next(true), std::vector<std::string>{"Shop."});
    EXPECT_FALSE(triggers.HasFired("after"));
    EXPECT_FALSE(triggers.HasFired("other"));
    EXPECT_EQ(next(false), std::vector<std::string>{"After."});   // the same event goes on, the first trigger isn't run again
    EXPECT_EQ(next(false), std::vector<std::string>{"Hall."});
    ASSERT_EQ(game.Events().size(), 1u);
    EXPECT_EQ(game.Events()[0].type, "FlagChanged");
}

TEST_F(TriggersTest, MatchingEventsRunTheEffects) {
    ASSERT_TRUE(Define(R"({ "triggers": [
        { "id": "study", "on": "MapEntered", "map": "Study", "then": [{ "say": "Dusty." }] },
        { "id": "any_map", "on": "MapEntered", "then": [{ "say": "Somewhere." }] },
        { "id": "ta", "on": "DialogueEnded", "npc": 101, "then": [{ "say": "Bye TA." }] }
    ]})").empty());
    EXPECT_EQ(Fire({"MapEntered", {{"map", "Study"}}}), (std::vector<std::string>{"Dusty.", "Somewhere."}));
    EXPECT_EQ(Fire({"MapEntered", {{"map", "Hall"}}}), std::vector<std::string>{"Somewhere."});
    EXPECT_EQ(Fire({"DialogueEnded", {{"npc", "101"}}}), std::vector<std::string>{"Bye TA."});   // 101 matches "101"
    EXPECT_TRUE(Fire({"DialogueEnded", {{"npc", "102"}}}).empty());
    EXPECT_TRUE(Fire({"NpcTalkedTo", {{"npc", "101"}}}).empty());
}

TEST_F(TriggersTest, ConditionsAndOnce) {
    ASSERT_TRUE(Define(R"({ "triggers": [
        { "id": "late", "on": "MapEntered", "if": [{ "flag": "night" }], "once": true, "then": [{ "say": "Dark." }] },
        { "id": "always", "on": "MapEntered", "then": [{ "say": "Here." }] }
    ]})").empty());
    const GameEvent enter{"MapEntered", {{"map", "Study"}}};
    EXPECT_EQ(Fire(enter), std::vector<std::string>{"Here."});   // condition false: "late" doesn't fire (or count)
    game.SetFlag("night");
    EXPECT_EQ(Fire(enter), (std::vector<std::string>{"Dark.", "Here."}));
    EXPECT_EQ(Fire(enter), std::vector<std::string>{"Here."});   // once
    EXPECT_TRUE(triggers.HasFired("late"));
    EXPECT_FALSE(triggers.HasFired("always"));
}

TEST_F(TriggersTest, FiredOnceTriggersAreSavedAsAModule) {
    ASSERT_TRUE(Define(R"({ "triggers": [{ "id": "t", "on": "MapEntered", "once": true, "then": [{ "say": "x" }] }]})").empty());
    Fire({"MapEntered", {{"map", "A"}}});
    const json saved = triggers.Save();
    EXPECT_EQ(saved, json::parse(R"({"fired": ["t"]})"));

    triggers.Reset();
    EXPECT_EQ(Fire({"MapEntered", {{"map", "A"}}}), std::vector<std::string>{"x"});
    triggers.Load(saved);
    EXPECT_TRUE(Fire({"MapEntered", {{"map", "A"}}}).empty());
}

TEST_F(TriggersTest, ProblemsAreReportedAndBrokenTriggersLeftOut) {
    const auto errors = Define(R"({ "triggers": [
        { "on": "MapEntered", "then": [] },
        { "id": "a", "on": "MapEnter", "then": [] },
        { "id": "b", "on": "MapEntered", "room": "Study", "then": [] },
        { "id": "c", "on": "MapEntered" },
        { "id": "d", "on": "MapEntered", "then": [{ "say": 1 }] },
        { "id": "d", "on": "MapEntered", "once": "yes", "then": [] },
        { "id": "ok", "on": "MapEntered", "then": [] }
    ]})");
    EXPECT_EQ(errors, (std::vector<std::string>{
                          "triggers.json: triggers[0]: needs an \"id\"",
                          "triggers.json: trigger \"a\": unknown event \"MapEnter\" (ClueAdded, DialogueEnded, "
                          "FlagChanged, ItemObtained, MapEntered, NpcTalkedTo, PropExamined, ZoneEntered)",
                          "triggers.json: trigger \"b\": MapEntered has no field \"room\"",
                          "triggers.json: trigger \"c\": needs \"then\": the effects",
                          "triggers.json: trigger \"d\": then[0]: say: expected a line or a list of lines",
                          "triggers.json: trigger \"d\": the id is used twice",
                          "triggers.json: trigger \"d\": \"once\" must be true or false",
                      }));
    ASSERT_EQ(triggers.All().size(), 1u);
    EXPECT_EQ(triggers.All()[0].id, "ok");
}

// ---- Story (story.json) ----

TEST_F(RulesTest, SituationConditionChecksTheId) {
    Story story;
    story.ReadIds(json::parse(R"({"situations": [{"id": "hired"}, {"id": "solved"}]})"));
    RegisterStoryRules(rules, story);
    std::vector<std::string> errors;
    const Conditions hired = rules.ParseConditions(json::parse(R"({"situation": "hired"})"), "npcs.json: NPC 7: visibleIf", errors);
    rules.ParseConditions(json::parse(R"([{"situation": "fired"}, {"situation": 3}])"), "npcs.json: NPC 7: visibleIf", errors);
    EXPECT_EQ(errors, (std::vector<std::string>{
                          "npcs.json: NPC 7: visibleIf[0]: situation: no situation \"fired\" in story.json",
                          "npcs.json: NPC 7: visibleIf[1]: situation: expected a name, got 3",
                      }));
    EXPECT_FALSE(rules.Holds(hired, game));
    story.Define(json::parse(R"({"situations": [{"id": "hired"}, {"id": "solved", "after": "hired"}]})"), rules, errors);
    story.Update(game, rules);
    EXPECT_TRUE(rules.Holds(hired, game));
    ASSERT_NE(rules.Info("situation"), nullptr);
    EXPECT_EQ(rules.Info("situation")->topic, "situation");
    EXPECT_EQ(rules.Names("situation"), (std::vector<std::string>{"hired", "solved"}));
}

TEST_F(TriggersTest, SituationReachedTriggersFire) {
    Story story;
    const json file = json::parse(R"({"situations": [
        {"id": "hired", "when": [{"flag": "took_file"}]}, {"id": "solved", "after": "hired", "when": [{"flag": "named"}]}]})");
    story.ReadIds(file);
    RegisterStoryRules(rules, story);
    std::vector<std::string> errors;
    story.Define(file, rules, errors);
    ASSERT_TRUE(Define(R"({ "triggers": [
        { "id": "a", "on": "SituationReached", "situation": "hired", "then": [{ "say": "A new case." }] },
        { "id": "b", "on": "SituationReached", "situation": "solved", "then": [{ "say": "Case closed." }] },
        { "id": "c", "on": "SituationReached", "situation": "fired", "then": [] }
    ]})").empty());
    // The trigger "c" names a situation there isn't: --check says so.
    EXPECT_EQ(ContentTools::CheckTriggerNames(triggers.All(), rules),
              std::vector<std::string>{"triggers.json: trigger \"c\": situation \"fired\" doesn't exist; did you mean \"hired\"?"});

    game.SetFlag("took_file");
    game.SetFlag("named");
    game.TakeEvents();
    story.Update(game, rules);
    std::vector<std::string> said;
    for (const auto& event : game.TakeEvents())
        for (const auto& line : Fire(event)) said.push_back(event.fields.at("situation") + ": " + line);
    EXPECT_EQ(said, (std::vector<std::string>{"hired: A new case.", "solved: Case closed."}));
}

// ---- Casebook ----

TEST_F(RulesTest, CasebookKeepsCluesInOrderWithoutDuplicates) {
    EXPECT_TRUE(casebook.Add("letter"));
    EXPECT_TRUE(casebook.Add("knife"));
    EXPECT_FALSE(casebook.Add("letter"));
    EXPECT_EQ(casebook.Clues(), (std::vector<std::string>{"letter", "knife"}));
}

TEST_F(RulesTest, ClueRules) {
    EXPECT_FALSE(Holds({{"has_clue", "letter"}}));
    Run({{"add_clue", "letter"}});
    Run({{"add_clue", "letter"}});   // already there: no second event
    EXPECT_TRUE(Holds({{"has_clue", "letter"}}));
    const std::vector<GameEvent> expected = {{"ClueAdded", {{"clue", "letter"}}}};
    EXPECT_EQ(game.TakeEvents(), expected);
}

TEST_F(RulesTest, CasebookSaveAndLoad) {
    casebook.Add("a");
    casebook.Add("b");
    Casebook loaded;
    loaded.Load(casebook.Save());
    EXPECT_EQ(loaded.Clues(), (std::vector<std::string>{"a", "b"}));
    loaded.Load(json::parse(R"({"clues": ["x", "x", "y"]})"));   // duplicates in a file are dropped
    EXPECT_EQ(loaded.Clues(), (std::vector<std::string>{"x", "y"}));
    EXPECT_THROW(loaded.Load(json::parse(R"({"clue": []})")), json::exception);
    loaded.Reset();
    EXPECT_TRUE(loaded.Clues().empty());
}

TEST_F(RulesTest, ModulesGoThroughTheSaveFile) {
    auto& book = game.AddModule(std::make_unique<Casebook>());
    book.Add("letter");
    const auto sections = game.SaveModules();
    book.Reset();
    ASSERT_TRUE(game.LoadModules(sections));
    EXPECT_EQ(book.Clues(), std::vector<std::string>{"letter"});
}

// Forms offer names from these sources; each is asked when needed, so it sees data read later.
TEST_F(RulesTest, NameSourcesListKnownNames) {
    const auto items = rules.Names("item");
    EXPECT_NE(std::find(items.begin(), items.end(), "StudentCard"), items.end());
    EXPECT_TRUE(std::is_sorted(items.begin(), items.end()));
    EXPECT_TRUE(rules.Names("clue").empty());   // none defined yet
    std::vector<std::string> errors;
    casebook.Define(json::parse(R"({"clues": [{"id": "b", "name": "B", "description": "."}, {"id": "a", "name": "A", "description": "."}]})"),
                    errors);
    EXPECT_EQ(rules.Names("clue"), (std::vector<std::string>{"a", "b"}));
    rules.AddNames("flag", [] { return std::vector<std::string>{"z", "y", "z"}; });
    EXPECT_EQ(rules.Names("flag"), (std::vector<std::string>{"y", "z"}));
    EXPECT_TRUE(rules.Names("nothing").empty());
    // The kind says where its names come from.
    EXPECT_EQ(rules.Info("add_clue")->spec.names, "clue");
    EXPECT_EQ(rules.Info("set_flag")->spec.type, ArgSpec::Type::NAMES);
}

// A moment of the story for tools: its flags only, and the game's own flags as they were.
TEST(StoryStateTest, HoldsWithItsFlagsAndLeavesTheGameAlone) {
    Rules rules;
    RecordingScreen screen;
    RegisterEngineRules(rules, screen);
    GameFlags::Flags.clear();
    GameFlags::Set("playing", true);
    const StoryState start(rules, {});
    const StoryState later(rules, {"met_ta1"});
    const auto met = nlohmann::json::parse(R"([{"flag": "met_ta1"}])");
    EXPECT_FALSE(start.Holds(met));
    EXPECT_TRUE(later.Holds(met));
    EXPECT_FALSE(later.Holds(nlohmann::json::parse(R"([{"flag": "playing"}])")));   // not the game's
    EXPECT_FALSE(later.Holds(nlohmann::json::parse(R"([{"dance": 1}])")));          // doesn't parse
    EXPECT_TRUE(later.Holds(nullptr));                                              // no conditions
    EXPECT_TRUE(GameFlags::Get("playing"));
    EXPECT_FALSE(GameFlags::Get("met_ta1"));
    EXPECT_EQ(start.Label(), "at the start");
    EXPECT_EQ(later.Label(), "met_ta1");
    GameFlags::Flags.clear();
}

// Nothing written is no condition; null written is a mistake, or what it stands for would always hold.
TEST_F(RulesTest, NullIsNoListOfConditionsOrEffects) {
    std::vector<std::string> errors;
    rules.ParseConditions(nullptr, "f.json: if", errors);
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].rfind("f.json: if: expected a condition", 0), 0u) << errors[0];
    errors = EffectErrors(nullptr);
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].rfind("f.json: then: expected a effect", 0), 0u) << errors[0];
    for (const char* key : {"if", "then", "else"}) {
        json effect = json::parse(R"({"if": [{"flag": "a"}], "then": [{"say": "x"}], "else": [{"say": "y"}]})");
        effect[key] = nullptr;
        errors = EffectErrors(json::array({effect}));
        ASSERT_EQ(errors.size(), 1u) << key;
        EXPECT_EQ(errors[0].rfind(std::string("f.json: then[0].") + key + ": ", 0), 0u) << errors[0];
    }
}
