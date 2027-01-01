// Making an ending through the files (EndingEditor): the ending and its pages, and the
// places that lead to it, each added and taken away again with every other byte kept.
#include "ContentTools.hpp"
#include "EditJournal.hpp"
#include "EndingEditor.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;
using EndingEditor::Place;
using EndingEditor::When;

namespace {

const char* STORY = R"({
  "situations": [
    { "id": "noon", "title": "Noon", "when": [{ "flag": "met" }] }
  ],
  "endings": [
    { "id": "home", "title": "Home", "pages": [{ "lines": ["You are home."] }] },
    { "id": "gone", "title": "Gone", "pages": [{ "lines": ["Gone."] }] }
  ]
}
)";
const char* NPCS = R"({ "npcs": [
  { "id": 101, "name": "Old man", "texture": "TA0", "dialogue": [{"lines": ["Hello."]}], "then": [{"set_flag": "met"}, {"take_item": "Axe_Item"}] },
  { "id": 102, "name": "Woman", "texture": "TA0", "dialogue": "ask" },
  { "id": 103, "texture": "TA0", "dialogue": [{"lines": ["Hi."]}], "then": {"set_flag": "played"} },
  { "id": 104, "name": "Guard", "texture": "TA0", "dialogue": [{"lines": ["Quiet."]}], "then": [] },
  {
    "id": 105,
    "texture": "TA0",
    "dialogue": [{"lines": ["Yes?"]}],
    "then": [
      {
        "set_flag": "asked"
      }
    ]
  }
] }
)";
const char* DIALOGUES = R"({ "dialogues": [
  { "id": "ask", "start": "q", "nodes": {
    "q": { "lines": ["Well?"], "choices": [
      { "text": "Yes.", "if": [{ "flag": "met" }], "goto": "bye" },
      { "text": "No.", "then": [{ "set_flag": "said_no" }] }
    ] },
    "bye": { "lines": ["Bye."] }
  } }
] }
)";

class EndingEditorTest : public ::testing::Test {
protected:
    void SetUp() override {
        InitDatabasesOnce();
        const std::string real = ResourcePaths::Root();
        m_Dir = fs::temp_directory_path() / ("rpgengine_ending_edit_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(m_Dir);
        for (const char* folder : {"data", "maps", "schemas"}) fs::copy(fs::u8path(real) / folder, m_Dir / folder, fs::copy_options::recursive);
        std::ofstream(m_Dir / "assets-from.txt") << real << "\n";
        Write("story.json", STORY);
        Write("npcs.json", NPCS);
        Write("dialogues.json", DIALOGUES);
        Write("triggers.json", "{ \"triggers\": [] }\n");
        Write("zones.json", "{ \"zones\": [{ \"id\": \"garden\", \"map\": \"Class12F\", \"x\": 1, \"y\": 1, \"w\": 2, \"h\": 2 }] }\n");
        m_Real = ResourcePaths::Detail::UseRoot(Root());
    }
    void TearDown() override {
        ResourcePaths::Detail::UseRoot(m_Real);
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }
    std::string Root() const { return m_Dir.generic_u8string(); }
    void Write(const std::string& file, const std::string& text) const { std::ofstream(m_Dir / "data" / file, std::ios::binary) << text; }
    std::string Data(const std::string& file) const {
        std::ifstream in(m_Dir / "data" / file, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    // What the game makes of the files now.
    std::vector<EndingEditor::Found> Places(const std::string& ending) const {
        const ContentTools::GameRuleSet game;
        const StoryIndex index = game.Story();
        EXPECT_EQ(index.BrokenEntries(), std::vector<std::string>{});
        return EndingEditor::Places(Root(), index, ending);
    }
    // Writes an edit as one step.
    void Do(const StoryEditor::Edit& edit) {
        ASSERT_TRUE(edit.Ok()) << edit.error;
        std::vector<EditJournal::Write> writes;
        for (const auto& f : edit.files) writes.push_back({f.path, f.after, f.before});
        ASSERT_EQ(journal.Do(writes, edit.what, status), SafeFile::Result::DONE) << status;
    }
    EditJournal journal{(fs::temp_directory_path() / "rpgengine_ending_edit_backup").generic_u8string()};
    std::string status;

private:
    fs::path m_Dir;
    std::string m_Real;
};

Place Talk(int npc, ordered_json onlyIf = nullptr) {
    Place p;
    p.npc = npc;
    p.onlyIf = std::move(onlyIf);
    return p;
}
Place Answer(size_t choice) {
    Place p;
    p.when = When::ANSWER;
    p.dialogue = "ask";
    p.node = "q";
    p.choice = choice;
    return p;
}
Place Named(When when, const std::string& name, ordered_json onlyIf = nullptr) {
    Place p;
    p.when = when;
    p.name = name;
    p.onlyIf = std::move(onlyIf);
    return p;
}

// The file with every person's "then" as a list, and none where it is empty.
json SameSteps(const std::string& npcs) {
    json file = json::parse(npcs);
    for (auto& npc : file["npcs"]) {
        if (npc.contains("then") && npc["then"].is_object()) npc["then"] = json::array({npc["then"]});
        if (npc.contains("then") && npc["then"].empty()) npc.erase("then");
    }
    return file;
}

}  // namespace

TEST_F(EndingEditorTest, AnEndingIsMadeChangedAndTakenAway) {
    std::string id;
    Do(EndingEditor::New(Root(), "Too late", &id));
    EXPECT_EQ(id, "too_late");
    const std::string made = Data("story.json");
    EXPECT_EQ(json::parse(made)["endings"][2], json::parse(R"({"id": "too_late", "title": "Too late", "pages": [{"lines": []}]})"));
    EXPECT_EQ(made.substr(0, made.find("Gone.")), std::string(STORY).substr(0, std::string(STORY).find("Gone.")));
    Do(EndingEditor::New(Root(), "Too late", &id));
    EXPECT_EQ(id, "too_late_2");
    Do(EndingEditor::New(Root(), "\xE5\xA4\xAA\xE6\x99\x9A", &id));   // no letter an id can have
    EXPECT_EQ(id, "ending");

    const auto now = [&] { return json::parse(Data("story.json"))["endings"][2]; };
    Do(EndingEditor::SetTitle(Root(), "too_late", "Much too late"));
    EXPECT_EQ(now()["title"], "Much too late");
    EXPECT_FALSE(EndingEditor::SetTitle(Root(), "too_late", "").Ok());
    EXPECT_FALSE(EndingEditor::SetOnce(Root(), "too_late", true).Ok());   // the next game starts from nothing
    Do(EndingEditor::SetGoOn(Root(), "too_late", true));
    EXPECT_EQ(now()["goOn"], true);
    EXPECT_EQ(now()["once"], true);
    Do(EndingEditor::SetOnce(Root(), "too_late", false));
    EXPECT_FALSE(now().contains("once"));
    Do(EndingEditor::SetOnce(Root(), "too_late", true));
    Do(EndingEditor::SetGoOn(Root(), "too_late", false));
    EXPECT_FALSE(now().contains("goOn"));
    EXPECT_FALSE(now().contains("once"));
    EXPECT_FALSE(EndingEditor::SetTitle(Root(), "nowhere", "x").Ok());

    const StoryIndex index = ContentTools::GameRuleSet().Story();
    for (const char* ending : {"too_late", "too_late_2", "ending"}) Do(EndingEditor::Remove(Root(), index, ending));
    EXPECT_EQ(Data("story.json"), STORY);
    while (journal.CanUndo()) ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE) << status;
    EXPECT_EQ(Data("story.json"), STORY);
}

// A game without a story gets one the game can read; its first ending gone, the list is empty again.
TEST_F(EndingEditorTest, TheFirstEndingOfAGame) {
    fs::remove(fs::u8path(Root()) / "data" / "story.json");
    Do(EndingEditor::New(Root(), "The end"));
    EXPECT_EQ(json::parse(Data("story.json"))["situations"], json::array());
    EXPECT_TRUE(ContentTools::GameRuleSet().Outline().KnowsEnding("the_end"));
    for (const std::string text : {"{ \"situations\": [], \"endings\": [] }\n", "{\n  \"situations\": [],\n  \"endings\": []\n}\n"}) {
        Write("story.json", text);
        journal.Sync();
        Do(EndingEditor::New(Root(), "The end"));
        Do(EndingEditor::Remove(Root(), ContentTools::GameRuleSet().Story(), "the_end"));
        EXPECT_EQ(Data("story.json"), text);
    }
}

TEST_F(EndingEditorTest, PagesAreAddedChangedMovedAndTakenAway) {
    Do(EndingEditor::AddPage(Root(), "home"));
    const auto pages = [&] { return json::parse(Data("story.json"))["endings"][0]["pages"]; };
    EXPECT_FALSE(EndingEditor::SetPage(Root(), "home", 1, "else", {"No."}).Ok());   // otherwise than what?
    Do(EndingEditor::SetPage(Root(), "home", 1, "lines", {"You read it.", "All of it."}));
    Do(EndingEditor::SetPage(Root(), "home", 1, "if", ordered_json::parse(R"([{"flag": "met"}])")));
    Do(EndingEditor::SetPage(Root(), "home", 1, "else", {"You burnt it."}));
    EXPECT_EQ(pages()[1], json::parse(R"({"lines": ["You read it.", "All of it."], "if": [{"flag": "met"}], "else": ["You burnt it."]})"));
    EXPECT_TRUE(Places("home").empty());   // and the game reads it
    Do(EndingEditor::MovePage(Root(), "home", 1, -1));
    EXPECT_EQ(pages()[1]["lines"][0], "You are home.");
    EXPECT_FALSE(EndingEditor::MovePage(Root(), "home", 0, -1).Ok());
    EXPECT_FALSE(EndingEditor::MovePage(Root(), "home", 1, 1).Ok());
    Do(EndingEditor::SetPage(Root(), "home", 0, "if", ordered_json::array()));   // and with it what was otherwise
    EXPECT_EQ(pages()[0], json::parse(R"({"lines": ["You read it.", "All of it."]})"));
    EXPECT_FALSE(EndingEditor::SetPage(Root(), "home", 2, "lines", {"x"}).Ok());
    Do(EndingEditor::RemovePage(Root(), "home", 0));
    EXPECT_EQ(Data("story.json"), STORY);
}

TEST_F(EndingEditorTest, EveryPlaceAddedAndTakenAwayGivesTheFileBack) {
    const ordered_json has = ordered_json::parse(R"({"has_item": "Axe_Item"})"), met = ordered_json::parse(R"({"not_flag": "met"})");
    const std::vector<Place> places = {
        Talk(101), Talk(101, has), Talk(102), Talk(102, met), Talk(103), Talk(104), Talk(105), Talk(105, has), Answer(0), Answer(1),
        Named(When::ZONE, "garden"), Named(When::ZONE, "garden", has), Named(When::MAP, "Class12F"), Named(When::ITEM, "Axe_Item"), Named(When::MOMENT, "noon", met)};
    const std::vector<std::string> files = {"npcs.json", "dialogues.json", "triggers.json", "story.json", "zones.json"};
    for (size_t i = 0; i < places.size(); ++i) {
        SCOPED_TRACE(i);
        std::vector<std::string> before;
        for (const auto& f : files) before.push_back(Data(f));
        Do(EndingEditor::AddPlace(Root(), "home", places[i]));
        EXPECT_FALSE(EndingEditor::AddPlace(Root(), "home", places[i]).Ok());   // it does already
        const auto found = Places("home");
        ASSERT_EQ(found.size(), 1u);
        EXPECT_TRUE(found[0].known);
        EXPECT_TRUE(found[0].removable);
        EXPECT_FALSE(found[0].movable);
        EXPECT_EQ(found[0].place.when, places[i].when);
        EXPECT_EQ(found[0].place.npc, places[i].npc);
        EXPECT_EQ(found[0].place.dialogue + found[0].place.node + std::to_string(found[0].place.choice),
                  places[i].dialogue + places[i].node + std::to_string(places[i].choice));
        EXPECT_EQ(found[0].place.name, places[i].name);
        EXPECT_EQ(found[0].place.onlyIf, places[i].onlyIf.is_null() ? ordered_json() : ordered_json::array({places[i].onlyIf}));
        Do(EndingEditor::RemovePlace(Root(), "home", found[0].where));
        for (size_t f = 0; f < files.size(); ++f) {
            // One step without a list comes back in one, and an empty list doesn't come back: the same to the game.
            if (f == 0 && (places[i].npc == 103 || places[i].npc == 104)) EXPECT_EQ(SameSteps(Data(files[f])), SameSteps(before[f]));
            else EXPECT_EQ(Data(files[f]), before[f]);
        }
        while (journal.CanUndo()) ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE) << status;
        EXPECT_EQ(Data("npcs.json"), NPCS);
    }
    EXPECT_EQ(Data("dialogues.json"), DIALOGUES);
}

// Endings with a condition come before one without, and all before what else talking does.
TEST_F(EndingEditorTest, EndingsComeBeforeTheOtherSteps) {
    Do(EndingEditor::AddPlace(Root(), "gone", Talk(101)));
    Do(EndingEditor::AddPlace(Root(), "home", Talk(101, ordered_json::parse(R"({"has_item": "Axe_Item"})"))));
    Do(EndingEditor::AddPlace(Root(), "gone", Talk(101, ordered_json::parse(R"({"flag": "met"})"))));
    const std::string both = R"("then": [{"if": [{"has_item": "Axe_Item"}], "then": [{"ending": "home"}]}, {"if": [{"flag": "met"}], "then": [{"ending": "gone"}]}, {"ending": "gone"}, {"set_flag": "met"}, {"take_item": "Axe_Item"}])";
    EXPECT_NE(Data("npcs.json").find(both), std::string::npos) << Data("npcs.json");

    const auto found = Places("home");
    ASSERT_EQ(found.size(), 1u);
    EXPECT_TRUE(found[0].movable);
    EXPECT_FALSE(EndingEditor::MovePlace(Root(), "home", found[0].where, -1).Ok());
    Do(EndingEditor::MovePlace(Root(), "home", found[0].where, 1));
    EXPECT_EQ(Places("home")[0].where.Text(), "npc:101#/then/1/then/0/ending");
    const auto last = Places("gone").back();
    EXPECT_EQ(last.where.Text(), "npc:101#/then/2/ending");
    EXPECT_FALSE(EndingEditor::MovePlace(Root(), "gone", last.where, 1).Ok());   // nothing but other steps after it
}

TEST_F(EndingEditorTest, OnlyWhatStandsAloneIsTakenAway) {
    Write("npcs.json", R"({ "npcs": [
  { "id": 101, "texture": "TA0", "dialogue": [{"lines": ["Hello."]}], "then": [
    {"if": [{"flag": "met"}], "then": [{"ending": "home"}, {"set_flag": "x"}]},
    {"if": [{"flag": "met"}], "then": [{"ending": "home"}], "else": [{"set_flag": "x"}]},
    {"if": [{"flag": "met"}], "then": [{"if": [{"flag": "x"}], "then": [{"ending": "home"}]}]},
    {"if": {"flag": "met"}, "then": {"ending": "home"}}
  ] }
] }
)");
    Write("dialogues.json", R"({ "dialogues": [
  { "id": "ask", "start": "then", "nodes": { "then": { "lines": ["Well?"], "then": { "ending": "home" } } } }
] }
)");
    Write("triggers.json", R"({ "triggers": [
  { "id": "noon", "on": "SituationReached", "situation": "noon", "if": [{"flag": "met"}], "then": [{"set_flag": "x"}, {"if": [{"flag": "x"}], "then": [{"ending": "home"}]}] },
  { "id": "met", "on": "FlagChanged", "flag": "met", "then": [{"ending": "home"}] }
] }
)");
    const auto found = Places("home");
    ASSERT_EQ(found.size(), 7u);
    for (size_t i = 0; i < 3; ++i) {
        SCOPED_TRACE(found[i].where.Text());
        EXPECT_FALSE(found[i].removable);
        EXPECT_FALSE(found[i].known);
        const auto edit = EndingEditor::RemovePlace(Root(), "home", found[i].where);
        EXPECT_NE(edit.error.find(found[i].where.Text()), std::string::npos) << edit.error;
    }
    EXPECT_TRUE(found[3].known);
    EXPECT_FALSE(found[3].movable);   // the others aren't moved as endings are
    EXPECT_TRUE(found[4].removable);   // what a line of the conversation does: none of the six places
    EXPECT_FALSE(found[4].known);
    EXPECT_TRUE(found[5].known);
    EXPECT_EQ(found[5].place.onlyIf, ordered_json::parse(R"([{"flag": "met"}, {"flag": "x"}])"));
    EXPECT_FALSE(found[6].known);   // a flag isn't one of the six
    EXPECT_TRUE(found[6].removable);

    Do(EndingEditor::RemovePlace(Root(), "home", found[5].where));   // the trigger does more: it stays
    EXPECT_NE(Data("triggers.json").find(R"("then": [{"set_flag": "x"}] },)"), std::string::npos) << Data("triggers.json");
    Do(EndingEditor::RemovePlace(Root(), "home", found[6].where));
    EXPECT_EQ(Data("triggers.json").find("FlagChanged"), std::string::npos);
    Do(EndingEditor::RemovePlace(Root(), "home", found[4].where));
    EXPECT_FALSE(json::parse(Data("dialogues.json"))["dialogues"][0]["nodes"]["then"].contains("then"));
    Do(EndingEditor::RemovePlace(Root(), "home", found[3].where));
    EXPECT_EQ(Places("home").size(), 3u);
}

TEST_F(EndingEditorTest, RefusalsSayWhy) {
    const auto why = [&](const std::string& id, const Place& place) { return EndingEditor::AddPlace(Root(), id, place).error; };
    EXPECT_EQ(why("nowhere", Talk(101)), "story.json has no ending \"nowhere\"");
    EXPECT_EQ(why("home", Talk(999)), "there is no npc \"999\"");
    EXPECT_EQ(why("home", Answer(2)), "the conversation \"ask\" has no answer 3 at \"q\"");
    EXPECT_EQ(why("home", Named(When::ZONE, "attic")), "there is no zone \"attic\"");
    EXPECT_EQ(why("home", Named(When::MAP, "")), "there is no map \"\"");
    Place answer = Answer(0);
    answer.onlyIf = ordered_json::parse(R"({"flag": "met"})");
    EXPECT_EQ(why("home", answer), "an answer has its own \"offered only if\", in the conversation");

    Do(EndingEditor::AddPlace(Root(), "home", Talk(101)));
    Do(EndingEditor::AddPlace(Root(), "home", Named(When::ITEM, "Axe_Item")));
    const auto edit = EndingEditor::Remove(Root(), ContentTools::GameRuleSet().Story(), "home");
    EXPECT_FALSE(edit.Ok());
    EXPECT_NE(edit.error.find("NPC 101 Old man"), std::string::npos) << edit.error;
    EXPECT_NE(edit.error.find("trigger \"home_axe_item\""), std::string::npos) << edit.error;
}
