// clues.json and the rules that check against it; the game's setup (GameDefinition).
#include "Casebook.hpp"
#include "GameDefinition.hpp"
#include "GameFlags.hpp"
#include "TestHelpers.hpp"

using json = nlohmann::json;
using Lines = std::vector<std::string>;

class CasebookTest : public GameDataTest {
protected:
    Lines Define(const json& clues) {
        Lines errors;
        casebook.Define({{"clues", clues}}, errors);
        return errors;
    }
    Casebook casebook;
};

TEST_F(CasebookTest, KnowsItsClues) {
    EXPECT_TRUE(casebook.Known("anything"));   // nothing defined yet
    EXPECT_EQ(Define({{{"id", "letter"}, {"name", "A torn letter"}, {"description", "Half of it."}}}), Lines{});
    EXPECT_TRUE(casebook.Known("letter"));
    EXPECT_FALSE(casebook.Known("knife"));
    EXPECT_EQ(casebook.Info("letter").name, "A torn letter");
    EXPECT_EQ(casebook.Info("knife").name, "knife");   // from an old save
}

TEST_F(CasebookTest, ErrorsNameTheClue) {
    EXPECT_EQ(Define({{{"name", "x"}}}), Lines{"clues.json: clues[0]: needs \"id\""});
    EXPECT_EQ(Define({{{"id", "a"}, {"name", "A"}}}), Lines{"clues.json: clue \"a\": needs \"description\""});
    const json a = {{"id", "a"}, {"name", "A"}, {"description", "x"}};
    EXPECT_EQ(Define({a, a}), Lines{"clues.json: clue \"a\": the id is used twice"});
    Lines errors;
    casebook.Define(json::array(), errors);
    EXPECT_EQ(errors, Lines{"clues.json: missing the top-level \"clues\" array"});
}

TEST_F(CasebookTest, RulesCheckTheClue) {
    Define({{{"id", "letter"}, {"name", "A"}, {"description", "x"}}});
    Rules rules;
    RegisterCasebookRules(rules, casebook);
    Lines errors;
    rules.ParseEffects({{"add_clue", "leter"}}, "t", errors);
    rules.ParseConditions({{"has_clue", "knife"}}, "t", errors);
    rules.ParseEffects({{"add_clue", "letter"}}, "t", errors);
    EXPECT_EQ(errors, (Lines{"t: add_clue: no clue \"leter\" in clues.json", "t: has_clue: no clue \"knife\" in clues.json"}));
}

TEST_F(CasebookTest, TheGameSetsItselfUp) {
    GameFlags::Flags.clear();
    TestCharacter player;
    GameContext game{player};
    RecordingScreen screen;
    Rules rules;
    DialogueLibrary dialogues;
    const auto definition = MakeGame();
    Lines errors;
    SetUpGame(*definition, game, rules, dialogues, screen, errors);
    EXPECT_EQ(errors, Lines{});
    ASSERT_NE(game.GetModule<Casebook>(), nullptr);

    const auto open = rules.ParseEffects({{"open_screen", "notebook"}}, "t", errors);
    rules.ParseEffects({{"open_screen", "atlas"}}, "t", errors);
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].rfind("t: open_screen: no screen \"atlas\" (notebook", 0), 0u) << errors[0];
    EffectResult out;
    rules.Run(open, game, out);
    EXPECT_EQ(screen.calls, Lines{"OpenScreen notebook"});

    // What can be shown in a dialogue: the clues found, by name.
    const Presentables& show = dialogues.Presentable();
    EXPECT_TRUE(show.list(game).empty());
    game.GetModule<Casebook>()->Add("unbroken_seal");
    ASSERT_EQ(show.list(game).size(), 1u);
    EXPECT_EQ(show.list(game)[0].second, "An unbroken seal");
    EXPECT_FALSE(show.exists("hat"));
}
