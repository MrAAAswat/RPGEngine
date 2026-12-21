// case.json, judging an accusation, and the steps of the accusation screen.
#include "AccusationScreen.hpp"
#include "CaseFile.hpp"
#include "GameFlags.hpp"
#include "TestHelpers.hpp"

using json = nlohmann::json;
using Lines = std::vector<std::string>;
using Step = Accusation::Step;

class CaseTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        GameFlags::Flags.clear();
        RegisterEngineRules(rules, screen);
        RegisterCaseRules(rules, caseFile);
        Lines errors;
        casebook.Define(json::parse(R"({"clues": [
            {"id": "letter", "name": "A torn letter", "description": "Half of it."},
            {"id": "coat", "name": "A wet coat", "description": "Still dripping."},
            {"id": "clock", "name": "A stopped clock", "description": "Ten past ten."},
            {"id": "ash", "name": "Cigar ash", "description": "Cheap."}]})"), errors);
        good = json::parse(R"({"title": "The Letter",
            "suspects": [{"id": "porter", "name": "The porter", "description": "Always here."},
                         {"id": "maid", "name": "The maid", "description": "Never here.", "if": [{"flag": "met_maid"}]}],
            "culprit": "porter", "proof": ["letter", "coat"],
            "endings": {"solved": {"title": "Case closed", "lines": ["He sits down."]},
                        "weak": {"title": "Not enough", "lines": ["Come back with more."], "goOn": true},
                        "wrong": {"title": "The wrong one", "lines": ["She goes to prison."]}}})");
    }
    void TearDown() override { GameFlags::Flags.clear(); }
    CaseDefinition Parse(const json& file, Lines& errors) { return ParseCase(file, rules, casebook, errors); }
    Lines Errors(const json& file) {
        Lines errors;
        Parse(file, errors);
        return errors;
    }
    void Define() {
        Lines errors;
        caseFile.Define(Parse(good, errors));
        EXPECT_EQ(errors, Lines{});
    }

    TestCharacter player;
    GameContext game{player};
    RecordingScreen screen;
    Rules rules;
    Casebook casebook;
    CaseFile caseFile;
    json good;
};

TEST_F(CaseTest, EveryOutcome) {
    Lines errors;
    const CaseDefinition c = Parse(good, errors);
    EXPECT_EQ(CaseEvaluator::Evaluate(c, "porter", {"coat", "letter"}), "solved");
    EXPECT_EQ(CaseEvaluator::Evaluate(c, "porter", {"clock", "coat", "letter"}), "solved");   // one too many doesn't hurt
    EXPECT_EQ(CaseEvaluator::Evaluate(c, "porter", {"coat", "clock"}), "weak");
    EXPECT_EQ(CaseEvaluator::Evaluate(c, "porter", {}), "weak");
    EXPECT_EQ(CaseEvaluator::Evaluate(c, "maid", {"coat", "letter"}), "wrong");
    EXPECT_EQ(c.maxClues, 3);
}

TEST_F(CaseTest, ErrorsNameTheField) {
    EXPECT_EQ(Errors(good), Lines{});
    auto with = [&](const char* key, const json& value) { json j = good; j[key] = value; return Errors(j); };
    EXPECT_EQ(with("culprit", "butler"), Lines{"case.json: culprit: expected the id of a suspect"});
    EXPECT_EQ(with("proof", {"letter", "knife"}), Lines{"case.json: proof: no clue \"knife\" in clues.json"});
    EXPECT_EQ(with("maxClues", 1), Lines{"case.json: proof: 2 clues are needed, but only 1 can be shown"});
    json j = good;
    j["endings"].erase("wrong");
    EXPECT_EQ(Errors(j), Lines{"case.json: endings: wrong: needs \"title\" and \"lines\""});
    j = good;
    j["suspects"][1]["id"] = "porter";
    EXPECT_EQ(Errors(j), Lines{"case.json: suspects[1]: the id \"porter\" is used twice"});
    j = good;
    j["suspects"][1]["if"] = {{{"flagg", "x"}}};
    EXPECT_EQ(Errors(j), Lines{"case.json: suspects[1].if[0]: unknown condition \"flagg\""});
    EXPECT_EQ(Errors(3), Lines{"case.json: expected an object"});
}

TEST_F(CaseTest, AnAccusationIsRememberedAndTold) {
    Define();
    EXPECT_EQ(caseFile.Accuse(game, "porter", {"coat"}).title, "Not enough");
    EXPECT_EQ(caseFile.Outcome(), "weak");
    const std::vector<GameEvent> expected = {{"Accused", {{"suspect", "porter"}, {"outcome", "weak"}}}};
    EXPECT_EQ(game.TakeEvents(), expected);
    Lines errors;
    EXPECT_TRUE(rules.Holds(rules.ParseConditions({{"case_outcome", "weak"}}, "t", errors), game));
    EXPECT_FALSE(rules.Holds(rules.ParseConditions({{"case_outcome", "solved"}}, "t", errors), game));
    EXPECT_EQ(errors, Lines{});
    rules.ParseConditions({{"case_outcome", "won"}}, "t", errors);
    EXPECT_EQ(errors, Lines{"t: case_outcome: expected \"solved\", \"weak\" or \"wrong\", got \"won\""});

    CaseFile loaded;
    loaded.Load(caseFile.Save());
    EXPECT_EQ(loaded.Outcome(), "weak");
    loaded.Reset();
    EXPECT_EQ(loaded.Outcome(), "");
}

TEST_F(CaseTest, StepByStep) {
    Define();
    Accusation a(caseFile, casebook, rules, game);
    a.Begin();
    EXPECT_EQ(a.Rows(), Lines{"The porter"});   // the maid hasn't been met
    game.SetFlag("met_maid");
    for (const char* clue : {"letter", "coat", "clock", "ash"}) casebook.Add(clue);
    a.Begin();
    EXPECT_EQ(a.Rows(), (Lines{"The porter", "The maid"}));
    EXPECT_EQ(a.About(1), "Never here.");
    a.Choose(1);
    EXPECT_EQ(a.Where(), Step::CLUES);
    a.Back();                                    // someone else
    EXPECT_EQ(a.Where(), Step::SUSPECT);
    a.Choose(0);
    ASSERT_EQ(a.Rows().size(), 5u);
    EXPECT_EQ(a.Rows()[1], "[  ] A wet coat");
    EXPECT_EQ(a.About(1), "Still dripping.");
    for (size_t row : {0u, 1u, 2u, 3u}) a.Choose(row);
    EXPECT_EQ(a.Chosen(), 3u);                   // no more than three
    EXPECT_EQ(a.Rows()[3], "[  ] Cigar ash");
    a.Choose(2);                                 // put the clock back
    EXPECT_EQ(a.Chosen(), 2u);
    a.Choose(4);
    EXPECT_EQ(a.Where(), Step::VERDICT);
    ASSERT_NE(a.Verdict(), nullptr);
    EXPECT_EQ(a.Verdict()->title, "Case closed");
    a.Back();                                    // too late
    EXPECT_EQ(a.Where(), Step::VERDICT);
    a.Choose(0);
    EXPECT_EQ(a.Where(), Step::DONE);
}

TEST_F(CaseTest, NobodyToAccuse) {
    good["suspects"][0]["if"] = {{{"flag", "met_porter"}}};
    Define();
    Accusation a(caseFile, casebook, rules, game);
    a.Begin();
    EXPECT_TRUE(a.Rows().empty());
    a.Choose(0);
    EXPECT_EQ(a.Where(), Step::SUSPECT);
    a.Back();
    EXPECT_EQ(a.Where(), Step::DONE);
    EXPECT_EQ(a.Verdict(), nullptr);
}
