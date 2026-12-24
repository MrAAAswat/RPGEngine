// Dialogue trees: parsing dialogues.json and walking a tree, without a window.
#include "Dialogue.hpp"
#include "GameFlags.hpp"
#include "TestHelpers.hpp"

using json = nlohmann::json;
using Lines = std::vector<std::string>;

class DialogueTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        GameFlags::Flags.clear();
        RegisterEngineRules(rules, screen);
        RegisterDialogueRules(rules, library, screen);
        library.SetPresentables({"Show a thing.", "Never mind.",
                                 [this](const GameContext&) { return things; },
                                 [](const std::string& id) { return id == "letter" || id == "key"; }});
    }
    void TearDown() override { GameFlags::Flags.clear(); }

    // Defines one dialogue "d" with these nodes and starts it.
    bool Begin(const json& nodes, const json& start = "a") {
        const Lines errors = Errors(nodes, start);
        EXPECT_EQ(errors, Lines{});
        return run.Start(*library.Find("d"));
    }
    Lines Errors(const json& nodes, const json& start = "a") {
        Lines errors;
        library.Define({{"dialogues", {{{"id", "d"}, {"start", start}, {"nodes", nodes}}}}}, rules, errors);
        return errors;
    }
    // Everything said until there are options or it ends.
    Lines Read() {
        Lines said;
        while (run.Active()) {
            said.push_back(run.Line());
            if (!run.Options().empty()) break;
            run.Advance();
        }
        return said;
    }

    TestCharacter player;
    GameContext game{player};
    RecordingScreen screen;
    Rules rules;
    DialogueLibrary library;
    DialogueRunner run{rules, game, library};
    std::vector<std::pair<std::string, std::string>> things;
};

TEST_F(DialogueTest, PlainLines) {
    EXPECT_FALSE(run.Start(Lines{}));
    EXPECT_FALSE(run.Active());
    ASSERT_TRUE(run.Start(Lines{"One.", "Two."}));
    EXPECT_EQ(run.TreeId(), "");
    EXPECT_EQ(Read(), (Lines{"One.", "Two."}));
    EXPECT_FALSE(run.Active());
}

TEST_F(DialogueTest, WalksATree) {
    ASSERT_TRUE(Begin({{"a", {{"lines", {"Evening.", "What is it?"}},
                              {"choices", {{{"text", "Where were you?"}, {"goto", "alibi"}}, {{"text", "Nothing."}}}}}},
                       {"alibi", {{"lines", "Here."}, {"goto", "a"}}}}));
    EXPECT_EQ(run.TreeId(), "d");
    EXPECT_EQ(run.Line(), "Evening.");
    EXPECT_TRUE(run.Options().empty());   // only beside the last line
    run.Advance();
    EXPECT_EQ(run.Line(), "What is it?");
    EXPECT_EQ(run.Options(), (Lines{"Where were you?", "Nothing."}));
    run.Advance();                        // a choice has to be made
    run.Choose(7);
    EXPECT_EQ(run.Line(), "What is it?");
    run.Choose(0);
    EXPECT_EQ(run.Line(), "Here.");
    run.Advance();                        // goto: back to the questions
    EXPECT_EQ(Read(), (Lines{"Evening.", "What is it?"}));
    run.Choose(1);
    EXPECT_FALSE(run.Active());
}

TEST_F(DialogueTest, StartIsTheFirstThatHolds) {
    const json nodes = {{"a", {{"lines", "Hello."}}}, {"b", {{"lines", "You again."}}}};
    const json start = {{{"if", {{{"flag", "met"}}}}, {"node", "b"}}, {{"if", {{{"not_flag", "gone"}}}}, {"node", "a"}}};
    Begin(nodes, start);
    EXPECT_EQ(Read(), Lines{"Hello."});
    game.SetFlag("met");
    Begin(nodes, start);
    EXPECT_EQ(Read(), Lines{"You again."});
    game.SetFlag("met", false);
    game.SetFlag("gone");
    EXPECT_FALSE(Begin(nodes, start));   // nothing to say
}

TEST_F(DialogueTest, HiddenChoices) {
    const json nodes = {{"a", {{"lines", "Well?"},
                               {"goto", "end"},
                               {"choices", {{{"text", "About the key"}, {"if", {{{"flag", "key"}}}}, {"goto", "end"}}}}}},
                        {"end", {{"lines", "Good night."}}}};
    Begin(nodes);
    EXPECT_TRUE(run.Options().empty());               // none to offer: the node's own goto
    EXPECT_EQ(Read(), (Lines{"Well?", "Good night."}));
    game.SetFlag("key");
    Begin(nodes);
    EXPECT_EQ(run.Options(), Lines{"About the key"});
}

TEST_F(DialogueTest, EffectsRunOnceAfterTheLines) {
    Begin({{"a", {{"lines", {"Here.", "Take it."}}, {"then", {{{"give_item", "StudentCard"}}, {{"say", "You got a card."}}}}}}});
    run.Advance();
    EXPECT_EQ(game.ItemCount("StudentCard"), 0);   // not before the last line is read
    run.Advance();
    EXPECT_EQ(game.ItemCount("StudentCard"), 1);
    EXPECT_EQ(run.Line(), "You got a card.");
    run.Advance();
    EXPECT_FALSE(run.Active());
    EXPECT_EQ(game.ItemCount("StudentCard"), 1);
}

TEST_F(DialogueTest, ANodesEffectsDecideItsChoices) {
    Begin({{"a", {{"lines", "Ask."}, {"then", {{{"set_flag", "asked"}}}},
                  {"choices", {{{"text", "Q"}, {"if", {{{"flag", "asked"}}}}, {"then", {{{"give_item", "StudentCard"}}, {{"say", "Taken."}}}}}}}}}});
    EXPECT_EQ(run.Options(), Lines{"Q"});
    run.Choose(0);
    EXPECT_EQ(run.Line(), "Taken.");   // said, although the choice ends the dialogue
    EXPECT_EQ(game.ItemCount("StudentCard"), 1);
    run.Advance();
    EXPECT_FALSE(run.Active());
}

TEST_F(DialogueTest, SilentNodesAreSteppedOver) {
    Begin({{"a", {{"then", {{{"set_flag", "x"}}}}, {"goto", "b"}}}, {"b", {{"lines", "Hm."}}}});
    EXPECT_TRUE(game.Flag("x"));
    EXPECT_EQ(Read(), Lines{"Hm."});
    EXPECT_FALSE(Begin({{"a", {{"goto", "b"}}}, {"b", {{"goto", "a"}}}}));   // round and round: stopped
}

TEST_F(DialogueTest, ShowingAThing) {
    const json nodes = {{"a", {{"lines", "Well?"},
                               {"choices", {{{"text", "Bye."}}}},
                               {"present", {{"letter", "caught"}, {"default", "shrug"}}}}},
                        {"caught", {{"lines", "Where did you get that?"}}},
                        {"shrug", {{"lines", "So?"}, {"goto", "a"}}}};
    Begin(nodes);
    EXPECT_EQ(run.Options(), Lines{"Bye."});   // nothing to show yet
    things = {{"key", "An old key"}, {"letter", "A torn letter"}};
    Begin(nodes);
    ASSERT_EQ(run.Options(), (Lines{"Show a thing.", "Bye."}));   // the way out stays last
    run.Choose(0);
    EXPECT_TRUE(run.Presenting());
    EXPECT_EQ(run.Line(), "Well?");
    ASSERT_EQ(run.Options(), (Lines{"An old key", "A torn letter", "Never mind."}));
    run.Choose(2);
    EXPECT_FALSE(run.Presenting());
    EXPECT_EQ(run.Options(), (Lines{"Show a thing.", "Bye."}));
    run.Choose(0);
    run.Choose(0);
    EXPECT_FALSE(run.Presenting());
    EXPECT_EQ(Read(), (Lines{"So?", "Well?"}));
    run.Choose(0);
    run.Choose(1);
    EXPECT_EQ(Read(), Lines{"Where did you get that?"});
    EXPECT_FALSE(run.Active());
}

TEST_F(DialogueTest, SaysWhereShowingEachThingLeads) {
    const json nodes = {{"a", {{"lines", "Well?"},
                               {"choices", {{{"text", "Bye."}}}},
                               {"present", {{"letter", "caught"}, {"default", "shrug"}}}}},
                        {"caught", {{"lines", "Where did you get that?"}}},
                        {"shrug", {{"lines", "So?"}, {"goto", "a"}}}};
    Begin(nodes);
    EXPECT_TRUE(run.TakesThings());   // even with nothing to show yet
    EXPECT_EQ(run.ShowLeadsTo(0), "");   // not showing
    things = {{"key", "An old key"}, {"letter", "A torn letter"}};
    Begin(nodes);
    run.Choose(0);
    ASSERT_TRUE(run.Presenting());
    EXPECT_EQ(run.ShowLeadsTo(0), "shrug");    // the key: the default
    EXPECT_EQ(run.ShowLeadsTo(1), "caught");   // the letter
    EXPECT_EQ(run.ShowLeadsTo(2), "");         // never mind
    EXPECT_EQ(run.Where(), "d/a#0+then+showing");
}

TEST_F(DialogueTest, StartDialogueEffect) {
    Errors({{"a", {{"lines", "Hi."}}}});
    Lines errors;
    const auto fine = rules.ParseEffects({{"start_dialogue", "d"}}, "t.json: then", errors);
    EXPECT_EQ(errors, Lines{});
    EffectResult out;
    rules.Run(fine, game, out);
    EXPECT_EQ(screen.calls, Lines{"StartDialogue d"});
    rules.ParseEffects({{"start_dialogue", "porter"}}, "t.json: then", errors);
    EXPECT_EQ(errors, Lines{"t.json: then: start_dialogue: no dialogue \"porter\" in dialogues.json"});
}

TEST_F(DialogueTest, ErrorsNameTheNodeAndField) {
    auto one = [&](const json& nodes, const json& start = "a") {
        const Lines e = Errors(nodes, start);
        return e.size() == 1 ? e[0] : std::to_string(e.size()) + " errors" + (e.empty() ? "" : ": " + e[0]);
    };
    const std::string at = "dialogues.json: dialogue \"d\": ";
    EXPECT_EQ(one({{"a", {{"lines", "x"}, {"goto", "b"}}}}), at + "node \"a\": goto: no node \"b\" in this dialogue");
    EXPECT_EQ(one({{"a", {{"lines", {1}}}}}), at + "node \"a\": lines: expected a line or a list of lines");
    EXPECT_EQ(one({{"a", {{"choices", {{{"goto", "a"}}}}}}}), at + "node \"a\": choices[0]: needs \"text\"");
    EXPECT_EQ(one({{"a", {{"line", "x"}}}}), at + "node \"a\": unexpected \"line\" (lines, then, choices, present, goto)");
    EXPECT_EQ(one({{"a", {{"lines", "x"}, {"then", {{{"nope", 1}}}}}}}), at + "node \"a\": then[0]: unknown effect \"nope\"");
    EXPECT_EQ(one({{"a", {{"lines", "x"}}}, {"b", {{"lines", "y"}}}}), at + "node \"b\": nothing leads to it");
    EXPECT_EQ(one({{"a", {{"lines", "x"}, {"present", {{"letter", "a"}}}}}}), at + "node \"a\": present: needs a \"default\" node");
    EXPECT_EQ(one({{"a", {{"lines", "x"}, {"present", {{"hat", "a"}, {"default", "a"}}}}}}),
              at + "node \"a\": present: there is no \"hat\" to show");
    EXPECT_EQ(Errors({{"a", {{"lines", "x"}}}}, "z").front(), at + "start: no node \"z\" in this dialogue");
    Lines twice;
    const json d = {{"id", "d"}, {"start", "a"}, {"nodes", {{"a", {{"lines", "x"}}}}}};
    library.Define({{"dialogues", {d, d}}}, rules, twice);
    EXPECT_EQ(twice, Lines{at + "the id is used twice"});
}
