// Lost Property's rule and its story, run through the real data: anybody can
// be given anything, and what is left over decides the ending.
#include "ContentTools.hpp"
#include "Dialogue.hpp"
#include "GameDefinition.hpp"
#include "LostProperty.hpp"
#include "RuleForm.hpp"
#include "TestHelpers.hpp"

#include <algorithm>
#include <set>
#include <sstream>

using json = nlohmann::json;

class LostPropertyTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        SetUpGame(*definition, game, rules, dialogues, screen, errors);
        lost = game.GetModule<LostProperty>();
        ASSERT_TRUE(errors.empty()) << errors.front();
        ASSERT_NE(lost, nullptr);
        for (const auto& t : lost->Things()) game.GiveItem(t.item, ItemCategory::KEY_ITEMS);
    }

    // Talks to someone, picking the options with these texts; returns what was said.
    std::vector<std::string> Talk(const std::string& id, const std::vector<std::string>& picks) {
        DialogueRunner runner(rules, game, dialogues);
        std::vector<std::string> said;
        size_t next = 0;
        EXPECT_TRUE(runner.Start(*dialogues.Find(id)));
        for (int steps = 0; runner.Active() && steps < 100; ++steps) {
            if (said.empty() || said.back() != runner.Line()) said.push_back(runner.Line());
            const auto options = runner.Options();
            if (options.empty()) {
                runner.Advance();
                continue;
            }
            const std::string pick = next < picks.size() ? picks[next++] : options.back();
            const auto it = std::find(options.begin(), options.end(), pick);
            if (it == options.end()) {
                ADD_FAILURE() << id << " doesn't offer \"" << pick << "\"";
                break;
            }
            runner.Choose(static_cast<size_t>(it - options.begin()));
        }
        EXPECT_FALSE(runner.Active());
        return said;
    }
    void Give(const std::string& person, const std::string& item) { Talk(person, {"Hand something over.", item}); }

    std::unique_ptr<GameDefinition> definition = MakeGame();
    TestCharacter player;
    GameContext game{player};
    Rules rules;
    DialogueLibrary dialogues;
    RecordingScreen screen;
    std::vector<std::string> errors;
    LostProperty* lost = nullptr;
};

TEST_F(LostPropertyTest, AnybodyCanBeGivenAnythingAndHasTheirOwnWordsForIt) {
    std::set<std::vector<std::string>> reactions;
    for (const auto& person : lost->People())
        for (const auto& thing : lost->Things()) {
            auto said = Talk(person.id, {"Hand something over.", thing.item});
            EXPECT_EQ(lost->HeldBy(person.id), thing.item);
            EXPECT_EQ(game.ItemCount(thing.item), 0);
            reactions.insert(std::vector<std::string>(said.end() - 1, said.end()));
            Talk(person.id, {"I'm sorry. I need it back."});
            EXPECT_EQ(lost->HeldBy(person.id), "");
            EXPECT_EQ(game.ItemCount(thing.item), 1);
        }
    EXPECT_EQ(reactions.size(), 20u);
}

TEST_F(LostPropertyTest, EveryWayToShareThemOutLeavesOneThing) {
    std::vector<std::string> items;
    for (const auto& t : lost->Things()) items.push_back(t.item);
    std::sort(items.begin(), items.end());
    std::map<std::string, int> left;
    int ways = 0;
    do {
        for (size_t i = 0; i < lost->People().size(); ++i) {
            EXPECT_EQ(lost->Left(), nullptr);
            ASSERT_TRUE(lost->HandOver(game, items[i], lost->People()[i].id));
        }
        ASSERT_NE(lost->Left(), nullptr);
        EXPECT_EQ(lost->Left()->item, items.back());
        EXPECT_EQ(game.ItemCount(items.back()), 1);
        ++left[lost->Left()->item];
        ++ways;
        for (const auto& p : lost->People()) lost->TakeBack(game, p.id);
    } while (std::next_permutation(items.begin(), items.end()));
    EXPECT_EQ(ways, 120);
    EXPECT_EQ(left.size(), 5u);   // five endings
}

TEST_F(LostPropertyTest, AThingIsInOnePlaceOnly) {
    EXPECT_TRUE(lost->HandOver(game, "A laugh", "boy"));
    EXPECT_FALSE(lost->HandOver(game, "A laugh", "cellist"));   // it isn't yours to give any more
    EXPECT_EQ(lost->HeldBy("cellist"), "");
    EXPECT_TRUE(lost->HandOver(game, "A name", "boy"));          // a swap
    EXPECT_EQ(lost->HeldBy("boy"), "A name");
    EXPECT_EQ(game.ItemCount("A laugh"), 1);
}

TEST_F(LostPropertyTest, WhoeverHasAThingWearsItsColour) {
    std::vector<std::string> problems;
    const json npcs = LoadDataFile("npcs.json", problems);
    for (const auto& npc : npcs["npcs"]) {
        const WaitingPerson* person = npc["dialogue"].is_string() ? lost->Person(npc["dialogue"].get<std::string>()) : nullptr;
        if (!person) continue;
        const NpcRules r = ParseNpcRules(npc, rules, "npc", problems);
        EXPECT_EQ(LookNow(r, rules, game), "");
        for (const auto& thing : lost->Things()) {
            Give(person->id, thing.item);
            EXPECT_EQ(LookNow(r, rules, game), person->texture + "_" + thing.look);
            lost->TakeBack(game, person->id);
        }
    }
    EXPECT_TRUE(problems.empty());
}

TEST_F(LostPropertyTest, SavesWhoHasWhat) {
    Give("boy", "An afternoon");
    const json saved = lost->Save();
    lost->Reset();
    EXPECT_EQ(lost->Served(), 0);
    lost->Load(saved);
    EXPECT_EQ(lost->HeldBy("boy"), "An afternoon");
    EXPECT_EQ(definition->AboutSave({{"modules", {{"lost_property", saved}}}}), "One person has what they came for.");
    EXPECT_EQ(definition->AboutSave(json::object()), "Nobody has what they came for.");
}

TEST_F(LostPropertyTest, TheTrainAsksBeforeItGoes) {
    Talk("last_train", {"Not yet."});
    EXPECT_TRUE(screen.calls.empty());
    Talk("last_train", {"Yes. Let it go."});
    EXPECT_EQ(screen.calls, std::vector<std::string>{"OpenScreen last_train"});
}

TEST_F(LostPropertyTest, MistakesInTheDataNameThePlace) {
    std::vector<std::string> found;
    LostProperty l;
    l.Define(json::parse(R"({"things": [{"item": "A shadow", "look": "Shadow", "about": "x", "kept": ["y", 7]}, {"item": "A shoe", "look": "S", "about": "x"}],
                             "people": [{"id": "boy", "name": "the boy", "texture": "Boy", "leaves": {"A shadow": "z", "A hat": "w"}, "away": "A hat"}]})"), found);
    EXPECT_EQ(found, (std::vector<std::string>{"lost.json: thing \"A shadow\": \"kept\": every line must be text",
                                               "lost.json: thing \"A shoe\": not in items.json",
                                               "lost.json: thing \"A shoe\": \"kept\" needs at least one line",
                                               "lost.json: person \"boy\": leaves: needs \"A shoe\"",
                                               "lost.json: person \"boy\": leaves: \"A hat\" isn't one of the things",
                                               "lost.json: person \"boy\": away: \"A hat\" isn't one of the things"}));
    found.clear();
    rules.ParseEffects(json::parse(R"([{"hand_over": {"item": "A shadow", "person": "by"}}, {"take_back": 3}])"), "t", found);
    rules.ParseConditions(json::parse(R"([{"served": 5}])"), "t", found);
    EXPECT_EQ(found, (std::vector<std::string>{"t[0]: hand_over: no person \"by\" in lost.json",
                                               "t[1]: take_back: expected the id of a person in lost.json, got 3",
                                               "t[0]: served: expected a number from 1 to 4"}));
}

// Whoever holds a thing looks it: the story report reads each NPC's "looks".
TEST_F(LostPropertyTest, StoryReportReadsLooks) {
    ContentTools::GameRuleSet set;
    const StoryIndex story = set.Story();
    const auto uses = story.Of("item", "A shadow");
    const bool readByLooks = std::any_of(uses.begin(), uses.end(), [](const StoryIndex::Entry& e) {
        return e.use == StoryIndex::Use::READS && e.label.find("looks") != std::string::npos && e.where.pointer.rfind("/looks/", 0) == 0;
    });
    EXPECT_TRUE(readByLooks);
}

// A form that asks for a person offers the people of lost.json, and their things.
TEST_F(LostPropertyTest, PersonNamesComeFromLostJson) {
    std::vector<std::string> people, things;
    for (const auto& p : lost->People()) people.push_back(p.id);
    for (const auto& t : lost->Things()) things.push_back(t.item);
    std::sort(people.begin(), people.end());
    std::sort(things.begin(), things.end());
    EXPECT_EQ(rules.Names("person"), people);
    EXPECT_EQ(rules.Names("thing"), things);
    EXPECT_EQ(people.size(), 4u);
    EXPECT_EQ(rules.Info("take_back")->spec.names, "person");
    const auto& holds = rules.Info("holds")->spec;
    ASSERT_EQ(holds.type, ArgSpec::Type::OBJECT);
    EXPECT_EQ(holds.fields[0].key, "item");
    EXPECT_EQ(holds.fields[0].names, "thing");
}

// The form's pickers offer Lost Property's own names: who holds what.
TEST_F(LostPropertyTest, HoldsOffersPersonsInLostProperty) {
    KindCatalog catalog(rules);
    const ArgSpec& holds = catalog.Info("holds")->spec;
    ASSERT_EQ(holds.fields.size(), 2u);
    EXPECT_EQ(catalog.Choices(holds.fields[1]), rules.Names("person"));
    EXPECT_EQ(catalog.Choices(holds.fields[0]), rules.Names("thing"));
    EXPECT_EQ(catalog.Names("person").size(), 4u);
    RuleForm form(rules, RuleForm::Mode::CONDITIONS, nullptr, "test");
    ASSERT_TRUE(form.Add("", "holds"));
    EXPECT_EQ(form.Value()[0]["holds"], nlohmann::ordered_json::parse(R"({"item": "", "person": ""})"));
    ASSERT_TRUE(form.Add("", "served"));
    EXPECT_EQ(form.Value()[1]["served"], 1);
}

// Handing a thing over takes it away and take_back says nothing of what it
// gives: the search tries every order, up to its smaller cap, says why, and
// claims no lockout it isn't sure of.
TEST_F(LostPropertyTest, SearchHandlesHandOver) {
    const ContentTools::StoryCheck check = ContentTools::SearchStory(300);
    EXPECT_FALSE(check.result.reduced);
    EXPECT_NE(check.result.whyEveryOrder.find("take_back"), std::string::npos) << check.result.whyEveryOrder;
    EXPECT_TRUE(check.result.capped);
    EXPECT_EQ(check.result.cut, 0u);
    EXPECT_TRUE(check.result.lockouts.empty());
    for (const char* thing : {"A shadow", "An afternoon", "An apology", "A laugh", "A name"})
        EXPECT_NE(std::find(check.result.watched.begin(), check.result.watched.end(), StorySearch::Key("item", thing)), check.result.watched.end())
            << thing;
    EXPECT_TRUE(check.warnings.empty());   // it found nothing wrong: it didn't look at everything
    ASSERT_EQ(check.unchecked.size(), 1u);
    EXPECT_NE(check.unchecked[0].find("every order was tried, since the effect \"take_back\" doesn't say what it changes"), std::string::npos)
        << check.unchecked[0];
}

// So --check doesn't say OK here, with or without --full: exit code 3 (the
// test LostProperty.ContentIsValid expects it), and the last line says why.
TEST_F(LostPropertyTest, CheckSaysThatNotEveryOrderWasTried) {
    std::ostringstream out;
    EXPECT_EQ(ContentTools::CheckCommand(ParsedArgs{"--check", {}, {}, ""}, out, 300), 3);
    std::string text = out.str();
    ASSERT_FALSE(text.empty());
    text.pop_back();
    const std::string last = text.substr(text.rfind('\n') + 1);
    EXPECT_NE(last.find("not everything was checked"), std::string::npos) << last;
    EXPECT_NE(last.find("take_back"), std::string::npos) << last;
}

TEST_F(LostPropertyTest, AWrongLineIsOneMistake) {
    std::vector<std::string> found;
    LostProperty l;
    l.Define(json::parse(R"({"things": [{"item": "A shadow", "look": "Shadow", "about": "x", "kept": [7]}], "people": []})"), found);
    EXPECT_EQ(found, std::vector<std::string>{"lost.json: thing \"A shadow\": \"kept\": every line must be text"});
}
