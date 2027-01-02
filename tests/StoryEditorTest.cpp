// Editing the story through its files (StoryEditor): situations, a trigger made
// from a block, flags, and a flag renamed in every file as one undo step.
#include "ContentTools.hpp"
#include "EditJournal.hpp"
#include "JsonEdit.hpp"
#include "ResourcePaths.hpp"
#include "Story.hpp"
#include "StoryEditor.hpp"
#include "TestHelpers.hpp"
#include "Triggers.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>

namespace fs = std::filesystem;
using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

namespace {

std::string Bytes(const std::string& path) {
    std::ifstream in(fs::u8path(path), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// A copy of the game's data, maps and schemas, to change.
class StoryEditorTest : public ::testing::Test {
protected:
    void SetUp() override {
        InitDatabasesOnce();
        m_Dir = fs::temp_directory_path() /
                ("rpgengine_story_edit_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(m_Dir);
        for (const char* folder : {"data", "maps", "schemas"})
            fs::copy(fs::u8path(ResourcePaths::Root()) / folder, m_Dir / folder, fs::copy_options::recursive);
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }
    std::string Root() const { return m_Dir.generic_u8string(); }
    std::string Data(const std::string& file) const { return Root() + "/data/" + file; }
    std::map<std::string, std::string> AllData() const {
        std::map<std::string, std::string> out;
        for (const auto& e : fs::directory_iterator(m_Dir / "data")) out[e.path().filename().u8string()] = Bytes(e.path().u8string());
        return out;
    }
    StoryIndex Index() const {
        StoryIndex index(game.Get(), game.PresentTopic());
        index.Read(Root(), &game.Definition());
        return index;
    }
    // Writes an edit as one step.
    SafeFile::Result Write(const StoryEditor::Edit& edit) {
        std::vector<EditJournal::Write> writes;
        for (const auto& f : edit.files) writes.push_back({f.path, f.after, f.before});
        return journal.Do(writes, edit.what, status);
    }
    // story.json as the game reads it: its errors.
    std::vector<std::string> StoryErrors(Story& story) const {
        const json file = json::parse(Bytes(Data("story.json")));
        std::vector<std::string> errors;
        story.ReadIds(file);
        story.Define(file, game.Get(), errors);
        return errors;
    }

    ContentTools::GameRuleSet game;
    EditJournal journal{(fs::temp_directory_path() / "rpgengine_story_edit_backup").generic_u8string()};
    std::string status;

private:
    fs::path m_Dir;
};

size_t Count(const std::string& text, const std::string& word) {
    size_t n = 0;
    for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) ++n;
    return n;
}

}  // namespace

TEST_F(StoryEditorTest, RenameFlagChangesEveryFileInOneStep) {
    const auto before = AllData();
    const auto edit = StoryEditor::RenameFlag(Root(), Index(), "questioned_professor", "heard_the_alibi");
    ASSERT_TRUE(edit.Ok()) << edit.error;
    std::set<std::string> files;
    for (const auto& f : edit.files) files.insert(fs::u8path(f.path).filename().u8string());
    EXPECT_EQ(files, (std::set<std::string>{"case.json", "dialogues.json", "story.json"}));
    EXPECT_NE(edit.what.find("4 places in 3 files"), std::string::npos) << edit.what;
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;

    const auto after = AllData();
    for (const auto& [file, text] : after) {
        if (!files.count(file)) {
            EXPECT_EQ(text, before.at(file)) << file;   // the others untouched
        }
        EXPECT_EQ(Count(text, "\"questioned_professor\""), file == "story.json" ? 1u : 0u) << file;   // only in "was"
    }
    // Only the name changed in the others: the same bytes with it replaced.
    for (const char* file : {"case.json", "dialogues.json"}) {
        std::string expected = before.at(file);
        for (size_t at; (at = expected.find("\"questioned_professor\"")) != std::string::npos;)
            expected.replace(at, 22, "\"heard_the_alibi\"");
        EXPECT_EQ(after.at(file), expected) << file;
    }
    Story story;
    EXPECT_TRUE(StoryErrors(story).empty());
    EXPECT_EQ(story.Renamed().at("questioned_professor"), "heard_the_alibi");
    EXPECT_EQ(story.Flags().at("heard_the_alibi").situation, "professor_questioned");   // the entry kept its fields
    EXPECT_EQ(Index().Of("flag", "questioned_professor").size(), 0u);
    EXPECT_EQ(Index().Of("flag", "heard_the_alibi").size(), 4u);

    ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE) << status;   // one undo: all three, byte for byte
    EXPECT_EQ(AllData(), before);

    EXPECT_FALSE(StoryEditor::RenameFlag(Root(), Index(), "questioned_professor", "met_ta1").Ok());   // taken
    EXPECT_FALSE(StoryEditor::RenameFlag(Root(), Index(), "questioned_professor", "two words").Ok());
}

// A page that asks about the flag is a place like any other.
TEST_F(StoryEditorTest, RenameFlagChangesTheEndingsPages) {
    std::string text = Bytes(Data("story.json"));
    const size_t close = text.rfind('}');
    const std::string page = R"({ "if": [{ "flag": "questioned_professor" }], "lines": ["questioned_professor"] })";
    text = text.substr(0, text.find_last_not_of(" \r\n", close - 1) + 1) + ",\n  \"endings\": [{ \"id\": \"gone\", \"title\": \"Gone\", \"pages\": [" + page + "] }]\n}\n";
    std::ofstream(fs::u8path(Data("story.json")), std::ios::binary) << text;
    bool found = false;
    for (const auto& use : Index().Of("flag", "questioned_professor"))
        if (use.where.Text() == "ending:gone#/pages/0/if/0/flag") {
            found = true;
            EXPECT_EQ(use.label, "ending \"gone\" page 1");
            const auto place = use.where.Resolve(Root());
            ASSERT_TRUE(place);
            EXPECT_EQ(place->file + place->pointer, "data/story.json/endings/0/pages/0/if/0/flag");
        }
    EXPECT_TRUE(found);

    const auto edit = StoryEditor::RenameFlag(Root(), Index(), "questioned_professor", "heard_the_alibi");
    ASSERT_TRUE(edit.Ok()) << edit.error;
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    EXPECT_EQ(Count(Bytes(Data("story.json")), R"({ "if": [{ "flag": "heard_the_alibi" }], "lines": ["questioned_professor"] })"), 1u);   // the words stay
    EXPECT_EQ(Index().BrokenEntries(), std::vector<std::string>{});
}

TEST_F(StoryEditorTest, RefusesWhenAFileChangedOutside) {
    const auto edit = StoryEditor::RenameFlag(Root(), Index(), "questioned_professor", "heard_the_alibi");
    ASSERT_TRUE(edit.Ok()) << edit.error;
    std::ofstream(fs::u8path(Data("case.json")), std::ios::app) << "\n";   // someone saves case.json meanwhile
    const auto before = AllData();
    EXPECT_EQ(Write(edit), SafeFile::Result::CHANGED);
    EXPECT_EQ(status, "case.json was changed outside; nothing was written");
    EXPECT_EQ(AllData(), before);   // none of the three
    EXPECT_FALSE(journal.CanUndo());
}

TEST_F(StoryEditorTest, NewTriggerIsValidJson) {
    std::string id;
    auto edit = StoryEditor::NewReachedTrigger(Root(), "seal_explained", &id);
    ASSERT_TRUE(edit.Ok()) << edit.error;
    EXPECT_EQ(id, "seal_explained_reached");
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    edit = StoryEditor::SetTrigger(Root(), id, "then", ordered_json::parse(R"([{"set_flag": "seal_noted"}])"));
    ASSERT_TRUE(edit.Ok()) << edit.error;
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;

    const json file = json::parse(Bytes(Data("triggers.json")));
    Triggers triggers;
    std::vector<std::string> errors;
    triggers.Define(file, game.Get(), errors);
    EXPECT_TRUE(errors.empty()) << errors.front();
    const json& made = file["triggers"].back();
    EXPECT_EQ(made, json::parse(R"({"id": "seal_explained_reached", "on": "SituationReached",
                                    "situation": "seal_explained", "then": [{"set_flag": "seal_noted"}]})"));
    EXPECT_EQ(StoryEditor::NewReachedTrigger(Root(), "seal_explained", &id).files.size(), 1u);
    EXPECT_EQ(id, "seal_explained_reached_2");   // a second one gets its own id
}

TEST_F(StoryEditorTest, SituationsAreEditedWithoutClosingACircle) {
    std::string id;
    auto edit = StoryEditor::NewSituation(Root(), "The guard's story holds", "the_finals", "guard_questioned", &id);
    ASSERT_TRUE(edit.Ok()) << edit.error;
    EXPECT_EQ(id, "the_guard_s_story_holds");
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    edit = StoryEditor::SetSituation(Root(), id, "when", ordered_json::parse(R"([{"flag": "questioned_gym_guard"}])"));
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    edit = StoryEditor::SetSituation(Root(), id, "about", "Checked with the gym's book.");
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;

    Story story;
    EXPECT_TRUE(StoryErrors(story).empty()) << StoryErrors(story).front();
    const StorySituation* made = story.Find(id);
    ASSERT_NE(made, nullptr);
    EXPECT_EQ(made->after, (std::vector<std::string>{"guard_questioned"}));
    EXPECT_EQ(made->about, "Checked with the gym's book.");
    const auto& all = story.Situations();   // put after the one it comes after
    const auto at = std::find_if(all.begin(), all.end(), [&](const StorySituation& s) { return s.id == id; });
    EXPECT_EQ(std::prev(at)->id, "guard_questioned");

    // ready_to_accuse comes after seal_explained: it can't come before it too.
    edit = StoryEditor::SetSituation(Root(), "seal_explained", "after", ordered_json::array({"ready_to_accuse"}));
    EXPECT_EQ(edit.error, "\"ready_to_accuse\" comes after \"seal_explained\" already: it can't also come before it");
    EXPECT_FALSE(StoryEditor::SetSituation(Root(), id, "after", ordered_json::array({id})).Ok());
    EXPECT_FALSE(StoryEditor::SetSituation(Root(), id, "quest", "nope").Ok());

    edit = StoryEditor::SetSituation(Root(), id, "when", nullptr);   // empty: taken away
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    EXPECT_FALSE(json::parse(Bytes(Data("story.json")))["situations"][static_cast<size_t>(std::distance(all.begin(), at))]
                     .contains("when"));
    edit = StoryEditor::RemoveSituation(Root(), Index(), id);
    ASSERT_TRUE(edit.Ok()) << edit.error;
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    EXPECT_EQ(Count(Bytes(Data("story.json")), id), 0u);
    while (journal.CanUndo()) journal.Undo(status);
    EXPECT_EQ(Count(Bytes(Data("story.json")), id), 0u);
}

TEST_F(StoryEditorTest, ASituationNamedElsewhereIsNotTakenAway) {
    // case.json's proof and the accusation read "solved"'s flags, not the situation; a
    // trigger waiting for it names it.
    auto edit = StoryEditor::NewReachedTrigger(Root(), "on_campus");
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    edit = StoryEditor::RemoveSituation(Root(), Index(), "on_campus");
    EXPECT_EQ(edit.error.rfind("\"on_campus\" is still named by trigger \"on_campus_reached\"", 0), 0u) << edit.error;
    // Another situation's "when" that asks whether it was reached keeps it.
    edit = StoryEditor::SetSituation(Root(), "gang_tip", "when", ordered_json::parse(R"([{"situation": "seal_explained"}])"));
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    edit = StoryEditor::RemoveSituation(Root(), Index(), "seal_explained");
    EXPECT_EQ(edit.error.rfind("\"seal_explained\" is still named by situation \"gang_tip\" when", 0), 0u) << edit.error;
    ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE) << status;
    // seal_explained is only in the `after` of ready_to_accuse and the registry: it goes from both.
    edit = StoryEditor::RemoveSituation(Root(), Index(), "seal_explained");
    ASSERT_TRUE(edit.Ok()) << edit.error;
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    Story story;
    EXPECT_TRUE(StoryErrors(story).empty()) << StoryErrors(story).front();
    EXPECT_EQ(story.Find("ready_to_accuse")->after, (std::vector<std::string>{"ink_on_the_desk", "professor_questioned"}));
}

TEST_F(StoryEditorTest, FlagsAreAddedToTheRegistry) {
    auto edit = StoryEditor::SetFlag(Root(), "seal_noted", "Noted who sealed the folder", "seal_explained");
    ASSERT_TRUE(edit.Ok()) << edit.error;
    EXPECT_EQ(edit.what, "new flag \"seal_noted\"");
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    Story story;
    EXPECT_TRUE(StoryErrors(story).empty());
    EXPECT_EQ(story.Flags().at("seal_noted").about, "Noted who sealed the folder");
    EXPECT_FALSE(StoryEditor::SetFlag(Root(), "seal noted", "", "").Ok());
    EXPECT_FALSE(StoryEditor::SetFlag(Root(), "seal_noted", "", "nowhere").Ok());
}

// The form changes what a flag means and its moment; whatever else its entry says stays, in its place.
TEST_F(StoryEditorTest, ChangingAFlagKeepsTheRestOfItsEntry) {
    std::string text = Bytes(Data("story.json")), error;
    const auto put = [&](const char* entry) {
        ASSERT_TRUE(JsonEdit::SetMember(text, "/flags", "seal_noted", ordered_json::parse(entry), text, error)) << error;
        std::ofstream(fs::u8path(Data("story.json")), std::ios::binary) << text;
        journal.Sync();
    };
    const auto entry = [&] { return ordered_json::parse(Bytes(Data("story.json")))["flags"]["seal_noted"].dump(); };
    put(R"({"choice": true, "about": "Noted", "was": ["seal_seen"], "situation": "seal_explained"})");
    ASSERT_EQ(Write(StoryEditor::SetFlag(Root(), "seal_noted", "Noted who sealed it", "seal_explained")), SafeFile::Result::DONE) << status;
    EXPECT_EQ(entry(), R"({"choice":true,"about":"Noted who sealed it","was":["seal_seen"],"situation":"seal_explained"})");
    ASSERT_EQ(Write(StoryEditor::SetFlag(Root(), "seal_noted", "", "")), SafeFile::Result::DONE) << status;
    EXPECT_EQ(entry(), R"({"choice":true,"was":["seal_seen"]})");
    EXPECT_TRUE(JsonEdit::RemoveMember(Bytes(Data("story.json")), "/flags", "seal_noted", text, error));
    put(R"("Noted")");   // no entry at all: it becomes one
    ASSERT_EQ(Write(StoryEditor::SetFlag(Root(), "seal_noted", "Noted", "")), SafeFile::Result::DONE) << status;
    EXPECT_EQ(entry(), R"({"about":"Noted"})");
}

TEST_F(StoryEditorTest, AGameWithoutStoryJsonGetsOneAndUndoTakesItAway) {
    fs::remove(fs::u8path(Data("story.json")));
    std::string id;
    const auto edit = StoryEditor::NewSituation(Root(), "First steps", "", "", &id);
    ASSERT_TRUE(edit.Ok()) << edit.error;
    EXPECT_EQ(edit.files[0].before, "");
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    Story story;
    EXPECT_TRUE(StoryErrors(story).empty());
    EXPECT_NE(story.Find("first_steps"), nullptr);
    EXPECT_EQ(json::parse(Bytes(Data("story.json")))["$schema"], "../schemas/story.schema.json");
    ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE) << status;
    EXPECT_FALSE(fs::exists(fs::u8path(Data("story.json"))));
}

TEST(StoryEditorIds, IdsComeFromTitles) {
    EXPECT_EQ(StoryEditor::IdFrom("Three keys", {}), "three_keys");
    EXPECT_EQ(StoryEditor::IdFrom("  The clerk's   story!  ", {}), "the_clerk_s_story");
    EXPECT_EQ(StoryEditor::IdFrom("Three keys", {"three_keys", "three_keys_2"}), "three_keys_3");
    EXPECT_EQ(StoryEditor::IdFrom("12 o'clock", {}), "s_12_o_clock");
    EXPECT_EQ(StoryEditor::IdFrom("???", {}), "situation");
    EXPECT_TRUE(StoryEditor::IsName("met_ta1"));
    EXPECT_FALSE(StoryEditor::IsName("met ta"));
    EXPECT_FALSE(StoryEditor::IsName(""));
}

TEST_F(StoryEditorTest, WhatCanComeBeforeASituation) {
    const auto before = StoryEditor::PossibleBefore(Root(), "seal_explained");
    auto has = [&](const std::string& id) { return std::find(before.begin(), before.end(), id) != before.end(); };
    EXPECT_TRUE(has("on_campus"));
    EXPECT_TRUE(has("gang_tip"));
    EXPECT_FALSE(has("seal_explained"));    // itself
    EXPECT_FALSE(has("folder_examined"));   // there already
    EXPECT_FALSE(has("ready_to_accuse"));   // comes after it
    EXPECT_FALSE(has("solved"));            // after that
    EXPECT_EQ(before.front(), "case_assigned");   // in file order
    EXPECT_TRUE(StoryEditor::PossibleBefore(Root(), "nowhere").empty());
}

TEST_F(StoryEditorTest, ANewFlagComesWithItsFirstUseInOneStep) {
    const auto before = AllData();
    auto edit = StoryEditor::NewFlag(Root(), Index(), "seal_noted", "Noted who sealed it", "seal_explained",
                                     StoryEditor::FirstUse::SET_WHEN_REACHED);
    ASSERT_TRUE(edit.Ok()) << edit.error;
    EXPECT_EQ(edit.what, "new flag \"seal_noted\", set when \"seal_explained\" is reached");
    ASSERT_EQ(edit.files.size(), 2u);   // story.json's registry and a trigger
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    auto triggers = StoryEditor::ReachedTriggers(Root(), "seal_explained");
    ASSERT_EQ(triggers.size(), 1u);
    EXPECT_EQ(triggers[0]["then"], ordered_json::parse(R"([{"set_flag": "seal_noted"}])"));
    // A second flag joins the same trigger.
    edit = StoryEditor::NewFlag(Root(), Index(), "seal_copied", "", "seal_explained", StoryEditor::FirstUse::SET_WHEN_REACHED);
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    triggers = StoryEditor::ReachedTriggers(Root(), "seal_explained");
    ASSERT_EQ(triggers.size(), 1u);
    EXPECT_EQ(triggers[0]["then"], ordered_json::parse(R"([{"set_flag": "seal_noted"}, {"set_flag": "seal_copied"}])"));
    EXPECT_FALSE(StoryEditor::NewFlag(Root(), Index(), "seal_noted", "", "", StoryEditor::FirstUse::NONE).Ok());   // there now
    EXPECT_FALSE(StoryEditor::NewFlag(Root(), Index(), "met_ta1", "", "", StoryEditor::FirstUse::NONE).Ok());      // used already

    // One a situation waits for: in its "when", in the same step as the entry.
    edit = StoryEditor::NewFlag(Root(), Index(), "saw_the_ledger", "", "gang_tip", StoryEditor::FirstUse::WAITED_FOR);
    ASSERT_TRUE(edit.Ok()) << edit.error;
    ASSERT_EQ(edit.files.size(), 1u);
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    Story story;
    EXPECT_TRUE(StoryErrors(story).empty()) << StoryErrors(story).front();
    EXPECT_EQ(story.Find("gang_tip")->whenWritten.back(), json::parse(R"({"flag": "saw_the_ledger"})"));
    const json file = json::parse(Bytes(Data("triggers.json")));
    Triggers check;
    std::vector<std::string> errors;
    check.Define(file, game.Get(), errors);
    EXPECT_TRUE(errors.empty()) << errors.front();

    for (int i = 0; i < 3; ++i) ASSERT_EQ(journal.Undo(status), SafeFile::Result::DONE) << status;
    EXPECT_EQ(AllData(), before);
}

// Entries the game leaves out (an id or a type that isn't text) don't stop the others from being edited.
TEST_F(StoryEditorTest, EntriesWithValuesOfTheWrongTypeAreLeftAlone) {
    std::ofstream(fs::u8path(Data("story.json")), std::ios::binary)
        << R"({"quests": [{"id": 5}, {"id": "q", "title": "Q"}],
               "situations": [{"id": 6, "quest": "q"}, {"id": "a", "quest": 7, "title": "A"}, {"id": "b", "title": "B"}],
               "flags": {"seen": {"situation": 8}}})";
    std::ofstream(fs::u8path(Data("triggers.json")), std::ios::binary)
        << R"({"triggers": [{"id": "x", "on": 7}, {"id": "y", "on": "SituationReached", "situation": 8},
                            {"id": "z", "on": "SituationReached", "situation": "a"}]})";
    EXPECT_EQ(StoryEditor::SetSituation(Root(), "a", "quest", "q").error, "");
    EXPECT_EQ(StoryEditor::RemoveSituation(Root(), Index(), "b").error, "");
    const auto triggers = StoryEditor::ReachedTriggers(Root(), "a");
    ASSERT_EQ(triggers.size(), 1u);
    EXPECT_EQ(triggers[0]["id"], "z");
    EXPECT_EQ(StoryEditor::NewFlag(Root(), Index(), "met", "", "a", StoryEditor::FirstUse::WAITED_FOR).error, "");
}

// An entry the game leaves out isn't in the index: a change of a name it holds would miss it, so
// the change waits until it is mended. One that doesn't hold the name stops nobody.
TEST_F(StoryEditorTest, ABrokenEntryThatNamesItStopsTheChange) {
    EXPECT_EQ(Index().BrokenEntries(), std::vector<std::string>{});   // the game as it is
    // Puts `entry` last in the file's list, with NAME in it replaced by `name`.
    const auto with = [&](const std::string& file, const std::string& list, std::string entry, const std::string& name) {
        for (size_t at; (at = entry.find("NAME")) != std::string::npos;) entry.replace(at, 4, name);
        const std::string whole = Bytes(Data(file));
        json content = json::parse(whole);
        content[list].push_back(json::parse(entry));
        std::ofstream(fs::u8path(Data(file)), std::ios::binary) << content.dump(1);
        return whole;
    };
    struct Case { std::string file, list, entry, who; };
    const std::vector<Case> cases = {
        {"triggers.json", "triggers", R"({"id": "t", "on": "MapEntered", "map": "NTUT", "then": [{"set_flagg": "NAME"}]})", "trigger \"t\""},
        {"triggers.json", "triggers", R"({"id": "t", "on": "MapEntered", "colour": 1, "then": [{"set_flag": "NAME"}]})", "trigger \"t\""},
        {"triggers.json", "triggers", R"({"id": "t", "on": "FlagChanged", "flag": "NAME"})", "trigger \"t\""},
        {"triggers.json", "triggers", R"({"id": "first_clue", "on": "MapEntered", "then": [{"set_flag": "NAME"}]})", "trigger \"first_clue\""},
        {"triggers.json", "triggers", R"({"on": "MapEntered", "then": [{"set_flag": "NAME"}]})", "triggers["},
        {"npcs.json", "npcs", R"({"id": "x", "texture": "Chief", "then": [{"set_flag": "NAME"}]})", "npcs["},
        {"npcs.json", "npcs", R"({"id": 101, "texture": "Chief", "then": [{"set_flag": "NAME"}]})", "NPC 101"},
        {"npcs.json", "npcs", R"({"id": 1999, "texture": "Chief", "then": [{"set_flagg": "NAME"}]})", "NPC 1999"},
        {"dialogues.json", "dialogues", R"({"start": "a", "nodes": {"a": {"lines": ["x"], "then": [{"set_flag": "NAME"}]}}})", "dialogues["},
        {"dialogues.json", "dialogues", R"({"id": "d", "start": "a", "nodes": {"a": {"lines": ["x"], "then": [{"set_flagg": "NAME"}]}}})", "dialogue \"d\""},
        {"story.json", "situations", R"({"title": "x", "when": [{"flag": "NAME"}]})", "situations["},
        {"story.json", "situations", R"({"id": "s", "title": "x", "when": [{"flagg": "NAME"}]})", "situation \"s\""},
        {"case.json", "suspects", R"({"name": "x", "if": [{"flag": "NAME"}]})", "suspects["},
        {"case.json", "suspects", R"({"id": "s", "name": "x", "if": [{"flagg": "NAME"}]})", "suspect \"s\""},
    };
    for (const auto& c : cases) {
        const std::string why = c.file + ": " + c.who, what = c.file + " " + c.entry;
        const auto refused = [&](const StoryEditor::Edit& e) {
            EXPECT_TRUE(e.files.empty()) << what;
            EXPECT_EQ(e.error.rfind(why, 0), 0u) << what << ": " << e.error;
            EXPECT_NE(e.error.find(" is broken and still names \""), std::string::npos) << what << ": " << e.error;
            EXPECT_NE(e.error.find("; mend it first"), std::string::npos) << what << ": " << e.error;
        };
        std::string whole = with(c.file, c.list, c.entry, "questioned_professor");
        refused(StoryEditor::RenameFlag(Root(), Index(), "questioned_professor", "heard_the_alibi"));
        EXPECT_EQ(StoryEditor::RemoveSituation(Root(), Index(), "seal_explained").error, "") << what;   // it doesn't name that
        std::ofstream(fs::u8path(Data(c.file)), std::ios::binary) << whole;

        whole = with(c.file, c.list, c.entry, "seal_explained");
        refused(StoryEditor::RemoveSituation(Root(), Index(), "seal_explained"));
        EXPECT_EQ(StoryEditor::RenameFlag(Root(), Index(), "questioned_professor", "heard_the_alibi").error, "") << what;
        std::ofstream(fs::u8path(Data(c.file)), std::ios::binary) << whole;

        // A flag only it names: neither gone nor free.
        whole = with(c.file, c.list, c.entry, "only_there");
        refused(StoryEditor::RenameFlag(Root(), Index(), "only_there", "elsewhere"));
        EXPECT_NE(StoryEditor::RenameFlag(Root(), Index(), "questioned_professor", "only_there").error, "") << what;
        EXPECT_NE(StoryEditor::NewFlag(Root(), Index(), "only_there", "", "", StoryEditor::FirstUse::NONE).error, "") << what;
        std::ofstream(fs::u8path(Data(c.file)), std::ios::binary) << whole;
    }
}

// Broken in one place, but the index knows where it names the flag: that is changed with the rest.
TEST_F(StoryEditorTest, ABrokenPlaceElsewhereInAnEntryStopsNobody) {
    json npcs = json::parse(Bytes(Data("npcs.json")));
    npcs["npcs"].push_back(json::parse(R"({"id": 1999, "texture": "Chief", "then": [{"set_flag": "only_there"}, {"sayy": "x"}]})"));
    std::ofstream(fs::u8path(Data("npcs.json")), std::ios::binary) << npcs.dump(1);
    EXPECT_EQ(Index().BrokenEntries(), std::vector<std::string>{"npcs.json: NPC 1999"});
    const auto edit = StoryEditor::RenameFlag(Root(), Index(), "only_there", "elsewhere");
    ASSERT_TRUE(edit.Ok()) << edit.error;
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    EXPECT_EQ(Count(Bytes(Data("npcs.json")), "only_there"), 0u);
}

// The first use of a new flag goes to a trigger the game keeps.
TEST_F(StoryEditorTest, ANewFlagIsNotSetByABrokenTrigger) {
    json file = json::parse(Bytes(Data("triggers.json")));
    file["triggers"].push_back(json::parse(R"({"id": "t", "on": "SituationReached", "situation": "gang_tip", "once": 1, "then": []})"));
    std::ofstream(fs::u8path(Data("triggers.json")), std::ios::binary) << file.dump(1);
    const auto edit = StoryEditor::NewFlag(Root(), Index(), "tip_noted", "", "gang_tip", StoryEditor::FirstUse::SET_WHEN_REACHED);
    ASSERT_TRUE(edit.Ok()) << edit.error;
    ASSERT_EQ(Write(edit), SafeFile::Result::DONE) << status;
    EXPECT_EQ(Index().Of("flag", "tip_noted").size(), 1u);
}
