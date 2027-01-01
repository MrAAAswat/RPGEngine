// Endings (story.json's "endings"): read with errors that name the file and the field, asked for by
// the effect `ending`, and turned into the pages a player sees.
#include "Endings.hpp"
#include "GameContext.hpp"
#include "GameFlags.hpp"
#include "Story.hpp"
#include "TestHelpers.hpp"
#include "Triggers.hpp"

#include <nlohmann/json.hpp>

using json = nlohmann::json;
using Lines = std::vector<std::string>;

namespace {

// Breaks nothing: a line is a row.
std::string AsWritten(const std::string& text) { return text; }

const char* STORY = R"({
  "situations": [],
  "endings": [
    { "id": "home", "title": "Home", "pages": [
        { "lines": ["You walk home.", "", "It is late."] },
        { "if": [{ "flag": "picked_burn" }], "lines": ["The letter is ash."], "else": ["The letter is in your coat."] } ] },
    { "id": "part_one", "title": "The end of part one", "goOn": true, "pages": [{ "lines": "Morning comes." }] },
    { "id": "dream", "title": "A dream", "goOn": true, "once": true, "pages": [{ "lines": ["Water."] }] },
    { "id": "caught", "title": "Caught", "pages": [{ "if": { "flag": "ran" }, "lines": ["You ran."] }] }
  ]
})";

}  // namespace

class EndingTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        GameFlags::Flags.clear();
        RegisterEngineRules(rules, screen);
        RegisterStoryRules(rules, *story);
        RegisterEndingRules(rules, *story, screen);
    }
    void TearDown() override { GameFlags::Flags.clear(); }

    Lines Define(const std::string& text) {
        const json file = json::parse(text);
        Lines errors;
        story->ReadIds(file);
        story->Define(file, rules, errors);
        return errors;
    }
    // One ending with these fields besides its id and title.
    Lines DefineOne(const std::string& fields) {
        return Define(R"({"situations": [], "endings": [{"id": "x", "title": "X", )" + fields + "}]}");
    }
    std::vector<EndingSheet> Sheets(const Lines& asked, size_t rows = 10) {
        return Endings::Sheets(Endings::ToShow(*story, asked), rules, game, rows, AsWritten);
    }
    static Lines Ids(const std::vector<const StoryEnding*>& endings) {
        Lines ids;
        for (const auto* e : endings) ids.push_back(e->id);
        return ids;
    }

    TestCharacter player;
    GameContext game{player};
    RecordingScreen screen;
    Rules rules;
    Story* story = &game.AddModule(std::make_unique<Story>());
};

TEST_F(EndingTest, TheEffectAsksTheScreenForTheEnding) {
    ASSERT_EQ(Define(STORY), Lines{});
    Lines errors;
    const Effects effects = rules.ParseEffects(json::parse(R"([{"ending": "home"}])"), "here", errors);
    ASSERT_EQ(errors, Lines{});
    EffectResult result;
    rules.Run(effects, game, result);
    EXPECT_EQ(screen.calls, Lines{"ShowEnding home"});
}

TEST_F(EndingTest, AnEndingThatIsNotThereIsNamed) {
    Define(STORY);
    Lines errors;
    rules.ParseEffects(json::parse(R"([{"ending": "hom"}, {"ending": 3}])"), "here", errors);
    ASSERT_EQ(errors.size(), 2u);
    EXPECT_EQ(errors[0], "here[0]: ending: no ending \"hom\" in story.json");
    EXPECT_EQ(errors[1].rfind("here[1]: ending: ", 0), 0u) << errors[1];
    EXPECT_EQ(rules.Names("ending"), (Lines{"caught", "dream", "home", "part_one"}));   // by name, as every source
}

// An endings-only story.json: the ids are known before its situations are looked at.
TEST_F(EndingTest, IdsAreReadWithoutSituations) {
    story->ReadIds(json::parse(R"({"endings": [{"id": "home"}]})"));
    EXPECT_TRUE(story->KnowsEnding("home"));
    EXPECT_FALSE(story->KnowsEnding("part_one"));
}

TEST_F(EndingTest, PagesAreChosenByTheirConditions) {
    Define(STORY);
    auto sheets = Sheets({"home"});
    ASSERT_EQ(sheets.size(), 2u);
    EXPECT_EQ(sheets[0].title, "Home");
    EXPECT_EQ(sheets[0].rows, (Lines{"You walk home.", "", "It is late."}));
    EXPECT_TRUE(sheets[0].over);   // on every page of a game over
    EXPECT_EQ(sheets[1].rows, Lines{"The letter is in your coat."});

    game.SetFlag("picked_burn", true);
    sheets = Sheets({"home"});
    ASSERT_EQ(sheets.size(), 2u);
    EXPECT_EQ(sheets[1].rows, Lines{"The letter is ash."});
}

TEST_F(EndingTest, AnEndingWithNothingToSayShowsItsTitle) {
    Define(STORY);
    auto sheets = Sheets({"caught"});   // its only page waits for a flag
    ASSERT_EQ(sheets.size(), 1u);
    EXPECT_EQ(sheets[0].title, "Caught");
    EXPECT_EQ(sheets[0].rows, Lines{});
    EXPECT_TRUE(sheets[0].over);

    game.SetFlag("ran", true);
    sheets = Sheets({"caught"});
    ASSERT_EQ(sheets.size(), 1u);
    EXPECT_EQ(sheets[0].rows, Lines{"You ran."});
}

// Every page after which the player goes on, then the first game over, whatever the order asked.
TEST_F(EndingTest, SeveralAtOnceEndWithTheFirstGameOver) {
    Define(STORY);
    EXPECT_EQ(Ids(Endings::ToShow(*story, {"home", "part_one"})), (Lines{"part_one", "home"}));
    EXPECT_EQ(Ids(Endings::ToShow(*story, {"part_one", "home"})), (Lines{"part_one", "home"}));
    EXPECT_EQ(Ids(Endings::ToShow(*story, {"caught", "dream", "home", "part_one", "dream"})), (Lines{"dream", "part_one", "caught"}));
    const auto sheets = Sheets({"home", "part_one"});
    ASSERT_EQ(sheets.size(), 3u);
    EXPECT_FALSE(sheets[0].over);
    EXPECT_TRUE(sheets[1].over);
}

TEST_F(EndingTest, OnceIsShownTheFirstTimeOnly) {
    Define(STORY);
    EXPECT_EQ(Ids(Endings::ToShow(*story, {"dream", "part_one"})), (Lines{"dream", "part_one"}));
    story->MarkShown("dream");
    story->MarkShown("part_one");   // not a `once`: nothing to keep
    EXPECT_EQ(Ids(Endings::ToShow(*story, {"dream", "part_one"})), Lines{"part_one"});
    EXPECT_EQ(story->Save()["shown"], json(Lines{"dream"}));
}

TEST_F(EndingTest, WhatWasShownIsSavedAndOldSavesLoad) {
    Define(STORY);
    EXPECT_FALSE(story->Save().contains("shown"));   // a save without one is as it was before
    story->MarkShown("dream");
    const json saved = story->Save();
    story->Reset();
    EXPECT_FALSE(story->Shown("dream"));
    story->Load(saved);
    EXPECT_TRUE(story->Shown("dream"));
    story->Load(json::parse(R"({"reached": []})"));   // made before there were endings
    EXPECT_FALSE(story->Shown("dream"));
    story->Load(json::parse(R"({"reached": [], "shown": ["gone", "dream"]})"));   // one the story no longer has
    EXPECT_EQ(story->Save()["shown"], json(Lines{"dream"}));
}

// A page that doesn't fit goes on on the next, between rows; each keeps the title.
TEST_F(EndingTest, ALongPageIsSplitBetweenRows) {
    ASSERT_EQ(DefineOne(R"("pages": [{"lines": ["a b", "c", "d e"]}, {"lines": ["f"]}])"), Lines{});
    const auto oneWordARow = [](const std::string& text) {
        std::string rows = text;
        for (char& c : rows)
            if (c == ' ') c = '\n';
        return rows;
    };
    const auto sheets = Endings::Sheets(Endings::ToShow(*story, {"x"}), rules, game, 2, oneWordARow);
    ASSERT_EQ(sheets.size(), 4u);
    EXPECT_EQ(sheets[0].rows, (Lines{"a", "b"}));
    EXPECT_EQ(sheets[1].rows, (Lines{"c", "d"}));
    EXPECT_EQ(sheets[2].rows, Lines{"e"});
    EXPECT_EQ(sheets[3].rows, Lines{"f"});
    EXPECT_EQ(sheets[2].title, "X");
}

TEST_F(EndingTest, EveryWrongValueIsNamed) {
    const std::string x = "story.json: ending \"x\": ";
    EXPECT_EQ(Define(R"({"situations": [], "endings": 3})"), Lines{"story.json: endings: expected a list"});
    EXPECT_EQ(Define(R"({"situations": [], "endings": [3, {"title": "No id"}]})"),
              (Lines{"story.json: endings[0]: expected an object", "story.json: endings[1]: needs an \"id\""}));
    EXPECT_EQ(Define(R"({"situations": [], "endings": [{"id": "x", "title": "X"}, {"id": "x", "title": "Y"}]})"),
              Lines{x + "the id is used twice"});
    EXPECT_EQ(Define(R"({"situations": [], "endings": [{"id": "x"}]})"), Lines{x + "needs a \"title\""});
    EXPECT_EQ(Define(R"({"situations": [], "endings": [{"id": "x", "title": 3}]})"), Lines{x + "title: expected text"});
    EXPECT_EQ(DefineOne(R"("goOn": "yes")"), Lines{x + "goOn: expected true or false"});
    EXPECT_EQ(DefineOne(R"("goOn": true, "once": 1)"), Lines{x + "once: expected true or false"});
    EXPECT_EQ(DefineOne(R"("once": true)"), Lines{x + "once: only with \"goOn\": after a game over the next game starts from nothing"});
    EXPECT_EQ(DefineOne(R"("page": [])"), Lines{x + "unexpected \"page\" (id, title, goOn, once, pages)"});
    EXPECT_EQ(DefineOne(R"("pages": {})"), Lines{x + "pages: expected a list"});
    EXPECT_EQ(DefineOne(R"("pages": ["Hello"])"), Lines{x + "pages[0]: expected an object with \"lines\""});
    EXPECT_EQ(DefineOne(R"("pages": [{}])"), Lines{x + "pages[0]: needs \"lines\""});
    EXPECT_EQ(DefineOne(R"("pages": [{"lines": 3}])"), Lines{x + "pages[0]: lines: expected text or a list of texts"});
    EXPECT_EQ(DefineOne(R"("pages": [{"lines": ["a", 3]}])"), Lines{x + "pages[0]: lines[1]: expected text"});
    EXPECT_EQ(DefineOne(R"("pages": [{"if": [{"flag": "a"}], "lines": ["a"], "else": [null]}])"), Lines{x + "pages[0]: else[0]: expected text"});
    EXPECT_EQ(DefineOne(R"("pages": [{"lines": ["a"], "else": ["b"]}])"), Lines{x + "pages[0]: else: only with an \"if\""});
    EXPECT_EQ(DefineOne(R"("pages": [{"lines": ["a"], "say": "b"}])"), Lines{x + "pages[0]: unexpected \"say\" (if, lines, else)"});
    const Lines errors = DefineOne(R"("pages": [{"if": [{"flagg": "a"}], "lines": ["a"]}])");
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].rfind(x + "pages[0]: if[0]: ", 0), 0u) << errors[0];
}

// A page whose condition can't be read must not be shown as if it had none.
TEST_F(EndingTest, APageWithABrokenConditionIsLeftOut) {
    DefineOne(R"("pages": [{"if": [{"flagg": "a"}], "lines": ["secret"]}, {"lines": ["a"]}])");
    const auto sheets = Sheets({"x"});
    ASSERT_EQ(sheets.size(), 1u);
    EXPECT_EQ(sheets[0].rows, Lines{"a"});
}

// Loading a save sends MapEntered again. A trigger that asks for an ending isn't fired by it, and
// isn't used up: it works the next time the player comes there.
TEST_F(EndingTest, ALoadDoesntFireATriggerThatAsksForAnEnding) {
    Define(STORY);
    Triggers triggers;
    Lines errors;
    triggers.Define(json::parse(R"({ "triggers": [
        { "id": "home", "on": "MapEntered", "once": true, "then": [{ "set_flag": "came" }, { "ending": "home" }] },
        { "id": "inside", "on": "MapEntered", "then": [{ "if": [{ "flag": "x" }], "then": [], "else": [{ "if": [], "then": [{ "ending": "caught" }] }] }] },
        { "id": "other", "on": "MapEntered", "once": true, "then": [{ "set_flag": "noticed" }] }
    ]})"), rules, errors);
    ASSERT_EQ(errors, Lines{});
    EffectResult out;
    const auto never = [] { return false; };

    game.Emit({"MapEntered", {{"map", "Kitchen"}}});
    game.MarkEventsLoaded();
    triggers.HandleNext(game, rules, out, never);
    EXPECT_EQ(screen.calls, Lines{});
    EXPECT_FALSE(game.Flag("came"));
    EXPECT_FALSE(triggers.HasFired("home"));
    EXPECT_TRUE(game.Flag("noticed"));   // every other trigger works as before
    game.TakeEvents();

    game.Emit({"MapEntered", {{"map", "Kitchen"}}});
    triggers.HandleNext(game, rules, out, never);
    EXPECT_EQ(screen.calls, (Lines{"ShowEnding home", "ShowEnding caught"}));
    EXPECT_TRUE(triggers.HasFired("home"));
}

TEST_F(EndingTest, TheKindIsDescribed) {
    const KindInfo* info = rules.Info("ending");
    ASSERT_NE(info, nullptr);
    EXPECT_EQ(info->topic, "ending");
    EXPECT_EQ(info->use, KindInfo::Use::SETS);
    EXPECT_EQ(info->spec.NamesIn(json("home"), "ending"), Lines{"home"});
}
