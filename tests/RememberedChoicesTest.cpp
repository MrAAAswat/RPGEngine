// Answers that are remembered (RememberedChoices): the tick set and taken off through the files,
// what a question's answers remember, and that the last answer counts.
#include "GameFilesTest.hpp"
#include "RememberedChoices.hpp"

#include <map>

namespace {

const char* STORY = R"({
  "situations": [],
  "flags": {
    "met": { "about": "Has met the old man" },
    "picked_sit_down": { "was": ["picked_stand_up"] }
  }
}
)";
const char* NPCS = R"({ "npcs": [
  { "id": 101, "name": "Old man", "texture": "TA0", "dialogue": "letter" },
  { "id": 102, "name": "Woman", "texture": "TA0", "dialogue": [{"lines": ["Hello."]}] }
] }
)";
const char* DIALOGUES = R"({ "dialogues": [
  { "id": "letter", "start": "q", "nodes": {
    "q": { "lines": ["A candle.", "What about the letter?"], "choices": [
      { "text": "Burn it.", "goto": "burnt" },
      { "text": "Keep it.", "then": [{ "say": ["It is still yours."] }] },
      { "text": "Not yet." }
    ] },
    "burnt": { "lines": ["It burns."] }
  } }
] }
)";

class RememberedChoicesTest : public GameFilesTest {
protected:
    void SetUp() override {
        GameFilesTest::SetUp();
        Write("story.json", STORY);
        Write("npcs.json", NPCS);
        Write("dialogues.json", DIALOGUES);
        Write("triggers.json", "{ \"triggers\": [] }\n");
        Write("zones.json", "{ \"zones\": [] }\n");
    }
    // The tick set; the flag it made.
    std::string Tick(size_t choice) {
        std::string flag;
        Do(RememberedChoices::Remember(Root(), Index(), "letter", "q", choice, &flag));
        return flag;
    }
    StoryEditor::Edit Untick(size_t choice, const std::string& flag) {
        return RememberedChoices::Forget(Root(), Index(), "letter", "q", choice, flag);
    }
    ordered_json Then(size_t choice) const {
        return DialogueGraph::Of(Data("dialogues.json"), "letter").written["nodes"]["q"]["choices"][choice].value("then", ordered_json());
    }
    std::vector<std::string> Typos() const {
        const ContentTools::GameRuleSet game;
        return ContentTools::CheckStoryOutline(game.Outline(), game.Reach(), game.Story(), Root()).problems;
    }
};

// "flag own", "flag node told", "flag if": what remembers an answer.
std::vector<std::string> Said(const std::vector<RememberedChoices::Memory>& all) {
    std::vector<std::string> out;
    for (const auto& m : all) out.push_back(m.flag + (m.own ? " own" : m.node.empty() ? " if" : " node " + m.node));
    return out;
}

}  // namespace

TEST_F(RememberedChoicesTest, ATickSetAndTakenOffGivesTheFilesBack) {
    EXPECT_EQ(Tick(0), "picked_burn_it");
    EXPECT_EQ(status.rfind("the answer \"Burn it.\" is remembered (picked_burn_it)", 0), 0u) << status;
    EXPECT_EQ(Then(0), ordered_json::parse(R"([{"set_flag": "picked_burn_it"}])"));
    EXPECT_EQ(json::parse(Data("story.json"))["flags"]["picked_burn_it"],
              json::parse(R"({"about": "Answered \"Burn it.\" to \"What about the letter?\"", "choice": true})"));
    EXPECT_EQ(Then(1), ordered_json::parse(R"([{"say": ["It is still yours."]}])"));   // not remembered: as it was
    EXPECT_EQ(Then(2), ordered_json());
    const std::string talk = Data("dialogues.json"), story = Data("story.json");

    EXPECT_EQ(Tick(1), "picked_keep_it");   // from now on each clears the other
    EXPECT_EQ(Then(0), ordered_json::parse(R"([{"set_flag": "picked_burn_it"}, {"clear_flag": "picked_keep_it"}])"));
    EXPECT_EQ(Then(1), ordered_json::parse(R"([{"say": ["It is still yours."]}, {"set_flag": "picked_keep_it"}, {"clear_flag": "picked_burn_it"}])"));
    EXPECT_EQ(Then(2), ordered_json());
    EXPECT_EQ(Typos(), std::vector<std::string>{});

    Do(Untick(1, "picked_keep_it"));
    EXPECT_EQ(Data("dialogues.json"), talk);
    EXPECT_EQ(Data("story.json"), story);
    Do(Untick(0, "picked_burn_it"));
    EXPECT_EQ(Data("dialogues.json"), DIALOGUES);
    EXPECT_EQ(Data("story.json"), STORY);
}

TEST_F(RememberedChoicesTest, TheLastAnswerCounts) {
    Tick(0);
    Tick(1);
    ContentTools::GameRuleSet game;
    GameContext& now = game.Context();
    now.ClearFlags();
    const auto answer = [&](size_t choice) {
        DialogueRunner talk(game.Get(), now, game.Dialogues());
        ASSERT_TRUE(talk.Start(*game.Dialogues().Find("letter")));
        while (talk.Options().empty()) talk.Advance();
        talk.Choose(choice);
        while (talk.Active()) talk.Advance();
    };
    const auto remembered = [&] { return std::pair(now.Flag("picked_burn_it"), now.Flag("picked_keep_it")); };
    answer(2);
    EXPECT_EQ(remembered(), std::pair(false, false));
    answer(0);
    EXPECT_EQ(remembered(), std::pair(true, false));
    answer(1);
    EXPECT_EQ(remembered(), std::pair(false, true));
    answer(2);   // "Not yet." isn't remembered, so it changes nothing
    EXPECT_EQ(remembered(), std::pair(false, true));
    answer(0);
    EXPECT_EQ(remembered(), std::pair(true, false));
    now.ClearFlags();
}

TEST_F(RememberedChoicesTest, ATickStaysWhileSomethingAsks) {
    Tick(0);
    Write("npcs.json", R"({ "npcs": [
  { "id": 101, "name": "Old man", "texture": "TA0", "dialogue": "letter" },
  { "id": 102, "name": "Woman", "texture": "TA0", "dialogue": [{"if": [{"flag": "picked_burn_it"}], "lines": ["Smoke?"]}, {"lines": ["Hello."]}] }
] }
)");
    const auto asking = RememberedChoices::Asking(Index(), "picked_burn_it");
    ASSERT_EQ(asking.size(), 1u);
    EXPECT_EQ(asking[0].where.Text(), "npc:102#/dialogue/0/if/0/flag");
    const auto edit = Untick(0, "picked_burn_it");
    EXPECT_FALSE(edit.Ok());
    EXPECT_EQ(edit.error, "this asks about it: " + asking[0].label + ". Take that away first");
}

// An answer also sets what somebody else sets, clears or wrote down: only what the tick made goes.
TEST_F(RememberedChoicesTest, TakingATickOffLeavesWhatOthersUse) {
    Write("dialogues.json", R"({ "dialogues": [
  { "id": "letter", "start": "q", "nodes": {
    "q": { "lines": ["Well?"], "choices": [
      { "text": "You fool.", "then": [{ "set_flag": ["angry", "met"] }] },
      { "text": "Sorry.", "then": { "clear_flag": "angry" } }
    ] }
  } }
] }
)");
    Write("npcs.json", R"({ "npcs": [
  { "id": 101, "name": "Old man", "texture": "TA0", "dialogue": "letter" },
  { "id": 102, "name": "Woman", "texture": "TA0", "dialogue": [{"lines": ["Hello."]}], "then": [{"set_flag": "angry"}] }
] }
)");
    const DialogueGraph graph = DialogueGraph::Of(Data("dialogues.json"), "letter");
    EXPECT_EQ(Said(RememberedChoices::Of(graph, "q", 0)), (std::vector<std::string>{"angry own", "met own"}));
    EXPECT_EQ(Said(RememberedChoices::Of(graph, "q", 1)), std::vector<std::string>{});
    Do(Untick(0, "angry"));
    EXPECT_EQ(Then(0), ordered_json::parse(R"([{"set_flag": "met"}])"));
    EXPECT_EQ(Then(1), ordered_json::parse(R"({"clear_flag": "angry"})"));   // she still makes them angry
    Do(Untick(0, "met"));
    EXPECT_EQ(Then(0), ordered_json());
    EXPECT_EQ(Data("story.json"), STORY);   // "met" was listed by hand: it stays
    EXPECT_FALSE(Untick(0, "met").Ok());    // it isn't there any more
    EXPECT_FALSE(RememberedChoices::Remember(Root(), Index(), "letter", "q", 2).Ok());   // no such answer
    EXPECT_FALSE(RememberedChoices::Remember(Root(), Index(), "nobody", "q", 0).Ok());
}

// The check takes an unlisted flag that is nearly a listed one for a typo of it.
TEST_F(RememberedChoicesTest, ItsNameIsNeverTakenForAnother) {
    Write("npcs.json", R"({ "npcs": [
  { "id": 101, "name": "Old man", "texture": "TA0", "dialogue": "letter", "then": [{"set_flag": "picked_burn_i"}] },
  { "id": 102, "name": "Woman", "texture": "TA0", "dialogue": [{"lines": ["Hello."]}] }
] }
)");
    EXPECT_EQ(Tick(0), "picked_burn_it_letter");
    EXPECT_EQ(Typos(), std::vector<std::string>{});
    const auto named = [&](const char* words) {
        ordered_json file = ordered_json::parse(DIALOGUES);
        file["dialogues"][0]["nodes"]["q"]["choices"][1]["text"] = words;
        Write("dialogues.json", file.dump(2) + "\n");
        std::string flag;
        const auto edit = RememberedChoices::Remember(Root(), Index(), "letter", "q", 1, &flag);
        EXPECT_TRUE(edit.Ok()) << edit.error;
        return flag;
    };
    EXPECT_EQ(named("Sit down."), "picked_sit_down_letter");     // listed already
    EXPECT_EQ(named("Stand up!"), "picked_stand_up_letter");     // what a save from before may hold
    EXPECT_EQ(named("\xE7\x95\x99\xE8\x91\x97"), "picked_answer");   // no letters a name can have
}

// What an answer leads to can remember it, as Exit Zero's do; only up to the next question.
TEST(RememberedAnswersTest, ExitZerosChoicesAreRead) {
    std::ifstream in(fs::u8path(DEV_RESOURCE_DIR).parent_path() / "games" / "exit_zero" / "Resources" / "data" / "dialogues.json", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto said = [&](const char* tree, const char* node) {
        const DialogueGraph graph = DialogueGraph::Of(text, tree);
        std::map<std::string, std::vector<std::string>> out;
        const DialogueGraph::Node* n = graph.Find(node);
        for (size_t i = 0; n && i < n->choices.size(); ++i) out[n->choices[i].text] = Said(RememberedChoices::Of(graph, node, i));
        return out;
    };
    using Answers = std::map<std::string, std::vector<std::string>>;
    EXPECT_EQ(said("gu", "all"), (Answers{{"They should go back up.", {"arrows_hung node hung"}}, {"They're yours. Keep them.", {}}}));
    EXPECT_EQ(said("shen", "reunion"), (Answers{{"The whole time.", {"kept_taos_secret node kept"}},
                                                {"He went to see the green trains first.", {"told_shen node told"}}}));
    // Both give back the case ("erhu_found"), so that isn't about the answer.
    EXPECT_EQ(said("ide", "wake"), (Answers{{"Come and hear it now.", {"ide_invited node invite"}}, {"I'll take it back to her.", {}}}));
    EXPECT_EQ(said("shen", "ask"), (Answers{{"Is this the only clock?", {}}, {"Would he come with a stranger?", {"knows_the_word node word"}},
                                            {"I'll keep my eyes open.", {}}}));
}

TEST(RememberedAnswersTest, AFlagUnderAnIfIsSaidToBe) {
    const DialogueGraph graph = DialogueGraph::Of(R"({ "dialogues": [{ "id": "a", "start": "q", "nodes": { "q": { "lines": ["?"], "choices": [
        { "text": "A", "then": [{"if": [{"flag": "x"}], "then": [{"set_flag": "y"}]}], "goto": "r" }, { "text": "B" }] },
        "r": { "lines": ["."], "goto": "q" } } }] })", "a");
    EXPECT_EQ(Said(RememberedChoices::Of(graph, "q", 0)), std::vector<std::string>{"y if"});
    EXPECT_EQ(Said(RememberedChoices::Of(graph, "q", 7)), std::vector<std::string>{});
}
