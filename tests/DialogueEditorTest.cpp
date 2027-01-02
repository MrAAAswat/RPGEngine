// Dialogue trees on the canvas (DialogueGraph, DialogueEditor): the boxes and
// arrows of a tree, where StoryLayout puts them, and edits that keep every
// other byte of dialogues.json and never leave an arrow pointing at no node.
#include "ContentTools.hpp"
#include "Dialogue.hpp"
#include "DialogueEditor.hpp"
#include "JsonEdit.hpp"
#include "StoryLayout.hpp"
#include "TestHelpers.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;
using Kind = DialogueGraph::Arrow::Kind;

namespace {

std::string Read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

fs::path Repo() { return fs::u8path(DEV_RESOURCE_DIR).parent_path(); }
std::string Finals() { return Read(Repo() / "Resources/data/dialogues.json"); }

// The Finals' dialogues.json as the game reads it: its errors.
std::vector<std::string> Errors(const std::string& text) {
    static ContentTools::GameRuleSet game;
    DialogueLibrary library;
    library.SetPresentables(game.Dialogues().Presentable());
    std::vector<std::string> errors;
    library.Define(json::parse(text), game.Get(), errors);
    return errors;
}

// A node of a tree, as written.
ordered_json NodeOf(const std::string& text, const std::string& tree, const std::string& node) {
    return DialogueGraph::Of(text, tree).written["nodes"][node];
}

size_t Count(const std::vector<DialogueGraph::Arrow>& arrows, Kind kind) {
    return static_cast<size_t>(std::count_if(arrows.begin(), arrows.end(), [&](const auto& a) { return a.kind == kind; }));
}

}  // namespace

TEST(DialogueEditorTest, RenameNodeRewritesGotosAndPresent) {
    InitDatabasesOnce();
    const std::string text = Finals();
    const auto r = DialogueEditor::RenameNode(text, "exam_clerk", "ask", "questions");
    ASSERT_TRUE(r.Ok()) << r.error;
    EXPECT_NE(r.what.find("7 arrows"), std::string::npos) << r.what;
    EXPECT_TRUE(r.warning.empty()) << r.warning;
    EXPECT_TRUE(Errors(r.text).empty());
    const DialogueGraph g = DialogueGraph::Of(r.text, "exam_clerk");
    EXPECT_TRUE(g.Find("questions"));
    EXPECT_FALSE(g.Find("ask"));
    size_t gotos = 0;
    for (const auto& n : g.nodes) gotos += n.to == "questions" ? 1 : 0;
    EXPECT_EQ(gotos, 7u);
    // Another tree's "ask" stays.
    EXPECT_TRUE(DialogueGraph::Of(r.text, "chief_accusation").Find("ask"));
    // A node "present" leads to, and back again: the same bytes.
    const auto seal = DialogueEditor::RenameNode(r.text, "exam_clerk", "seal", "seal_story");
    ASSERT_TRUE(seal.Ok()) << seal.error;
    EXPECT_EQ(NodeOf(seal.text, "exam_clerk", "questions")["present"]["unbroken_seal"], "seal_story");
    const auto back = DialogueEditor::RenameNode(seal.text, "exam_clerk", "seal_story", "seal");
    const auto again = DialogueEditor::RenameNode(back.text, "exam_clerk", "questions", "ask");
    EXPECT_EQ(again.text, text);
}

TEST(DialogueEditorTest, UnreachableNodeIsWarned) {
    InitDatabasesOnce();
    const std::string text = Finals();
    // "What do I look at first?" is the only way to "look".
    const auto r = DialogueEditor::RemoveChoice(text, "exam_clerk", "ask", 1);
    ASSERT_TRUE(r.Ok()) << r.error;
    EXPECT_NE(r.warning.find("nothing leads to \"look\""), std::string::npos) << r.warning;
    EXPECT_EQ(DialogueGraph::Of(r.text, "exam_clerk").Unreached(), std::vector<std::string>{"look"});
    const auto errors = Errors(r.text);
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_NE(errors[0].find("node \"look\": nothing leads to it"), std::string::npos) << errors[0];
    const auto edit = DialogueEditor::AsEdit("x/dialogues.json", text, r);
    EXPECT_TRUE(edit.Ok());
    EXPECT_NE(edit.what.find("look"), std::string::npos);
    // Taken away, the tree is whole again.
    const auto gone = DialogueEditor::RemoveNode(r.text, "exam_clerk", "look");
    ASSERT_TRUE(gone.Ok()) << gone.error;
    EXPECT_TRUE(gone.warning.empty());
    EXPECT_TRUE(Errors(gone.text).empty());
}

TEST(DialogueEditorTest, ExamClerkRoundTrips) {
    const std::string text = Finals();
    const DialogueGraph g = DialogueGraph::Of(text, "exam_clerk");
    ASSERT_TRUE(g.found);
    std::vector<std::string> names;
    for (const auto& n : g.nodes) names.push_back(n.name);
    EXPECT_EQ(names, (std::vector<std::string>{"first", "again", "ask", "key", "look", "seal", "shrug", "paper"}));
    EXPECT_EQ(Count(g.arrows, Kind::START), 2u);
    EXPECT_EQ(Count(g.arrows, Kind::GOTO), 7u);
    EXPECT_EQ(Count(g.arrows, Kind::CHOICE), 2u);    // "That's all." ends it
    EXPECT_EQ(Count(g.arrows, Kind::PRESENT), 3u);
    EXPECT_TRUE(g.startConditions);
    EXPECT_TRUE(g.Unreached().empty());
    ASSERT_TRUE(g.Find("ask"));
    EXPECT_EQ(g.Find("ask")->choices.size(), 3u);
    EXPECT_TRUE(g.Find("ask")->ends);
    EXPECT_TRUE(g.Find("first")->then);

    // Laid out from the start: the hub's loops back don't push it right.
    const StoryGraph blocks = g.Blocks();
    EXPECT_EQ(blocks.nodes.size(), 9u);
    const StoryLayout layout = StoryLayout::Arrange(blocks);
    EXPECT_EQ(layout.cells.at(DialogueGraph::START).column, 0);
    EXPECT_EQ(layout.cells.at("node:first").column, 1);
    EXPECT_EQ(layout.cells.at("node:again").column, 1);
    EXPECT_EQ(layout.cells.at("node:ask").column, 2);
    for (const char* n : {"key", "look", "seal", "shrug", "paper"}) EXPECT_EQ(layout.cells.at(DialogueGraph::BlockId(n)).column, 3) << n;

    // No change, no edit; each node's lines, effects and goto set to what they are.
    for (const auto& n : g.nodes) {
        EXPECT_FALSE(DialogueEditor::SetLines(text, "exam_clerk", n.name, n.lines).Ok()) << n.name;
        EXPECT_FALSE(DialogueEditor::Link(text, "exam_clerk", n.name, n.to).Ok()) << n.name;
        const ordered_json written = NodeOf(text, "exam_clerk", n.name);
        EXPECT_FALSE(DialogueEditor::SetEffects(text, "exam_clerk", n.name, written.value("then", ordered_json())).Ok());
    }
}

// Every tree of the three games: the graph has every node and every arrow the
// game reads, and renaming each node and back gives the file's bytes.
TEST(DialogueEditorTest, EveryTreeOfEveryGameRoundTrips) {
    int trees = 0, nodes = 0;
    for (const char* game : {"Resources", "games/lost_property/Resources", "games/sample/Resources"}) {
        const std::string text = Read(Repo() / game / "data/dialogues.json");
        const json file = json::parse(text);
        for (const auto& id : DialogueGraph::Trees(text)) {
            ++trees;
            const DialogueGraph g = DialogueGraph::Of(text, id);
            const json* written = nullptr;
            for (const auto& d : file["dialogues"])
                if (d["id"] == id) written = &d;
            ASSERT_TRUE(written);
            EXPECT_EQ(g.nodes.size(), (*written)["nodes"].size()) << game << " " << id;
            EXPECT_EQ(g.Blocks().nodes.size(), g.nodes.size() + 1);
            EXPECT_TRUE(g.Unreached().empty()) << game << " " << id;
            for (const auto& n : g.nodes) {
                ++nodes;
                const auto there = DialogueEditor::RenameNode(text, id, n.name, n.name + "_renamed");
                ASSERT_TRUE(there.Ok()) << game << " " << id << " " << n.name << ": " << there.error;
                EXPECT_EQ(DialogueGraph::Of(there.text, id).arrows.size(), g.arrows.size());
                const auto back = DialogueEditor::RenameNode(there.text, id, n.name + "_renamed", n.name);
                ASSERT_TRUE(back.Ok()) << back.error;
                EXPECT_EQ(back.text, text) << game << " " << id << " " << n.name;
            }
        }
    }
    EXPECT_EQ(trees, 10);
    EXPECT_GT(nodes, 40);
}

TEST(DialogueEditorTest, RefusesArrowsToNoNode) {
    const std::string text = Finals();
    using namespace DialogueEditor;
    for (const Result& r : {Link(text, "exam_clerk", "key", "nowhere"), AddChoice(text, "exam_clerk", "ask", "Bye.", "nowhere"),
                            SetChoice(text, "exam_clerk", "ask", 0, "goto", "nowhere"),
                            SetPresent(text, "exam_clerk", "ask", "default", "nowhere"), SetStart(text, "exam_clerk", 0, "nowhere")}) {
        EXPECT_FALSE(r.Ok());
        EXPECT_NE(r.error.find("no node \"nowhere\""), std::string::npos) << r.error;
        EXPECT_TRUE(r.text.empty());
    }
    const auto linked = RemoveNode(text, "exam_clerk", "ask");
    EXPECT_FALSE(linked.Ok());
    EXPECT_NE(linked.error.find("\"first\" after its lines"), std::string::npos) << linked.error;
    EXPECT_FALSE(RenameNode(text, "exam_clerk", "ask", "key").Ok());     // taken
    EXPECT_FALSE(RenameNode(text, "exam_clerk", "ask", "a name").Ok());  // not a name
    EXPECT_FALSE(RenameNode(text, "exam_clerk", "nobody", "x").Ok());
    EXPECT_FALSE(RemoveStart(Read(Repo() / "games/sample/Resources/data/dialogues.json"), "nobody", 0).Ok());
}

TEST(DialogueEditorTest, NewNodesAreLinkedInTheSameStep) {
    InitDatabasesOnce();
    const std::string text = Finals();
    using namespace DialogueEditor;
    // After "key"'s lines, before it goes back to "ask".
    const auto after = AddNode(text, "exam_clerk", "janitor", {"The janitor has one too."}, "key");
    ASSERT_TRUE(after.Ok()) << after.error;
    EXPECT_TRUE(after.warning.empty());
    EXPECT_EQ(NodeOf(after.text, "exam_clerk", "key")["goto"], "janitor");
    EXPECT_EQ(NodeOf(after.text, "exam_clerk", "janitor")["goto"], "ask");
    EXPECT_TRUE(Errors(after.text).empty());
    // As a new choice.
    const auto choice = AddNode(after.text, "exam_clerk", "weather", {"Raining."}, "ask", "Nice weather?");
    ASSERT_TRUE(choice.Ok()) << choice.error;
    const ordered_json ask = NodeOf(choice.text, "exam_clerk", "ask");
    ASSERT_EQ(ask["choices"].size(), 4u);
    EXPECT_EQ(ask["choices"][3]["goto"], "weather");
    EXPECT_TRUE(Errors(choice.text).empty());
    // Linked to nothing: made, and said.
    const auto alone = AddNode(text, "exam_clerk", "alone", {"..."}, "");
    ASSERT_TRUE(alone.Ok());
    EXPECT_NE(alone.warning.find("\"alone\""), std::string::npos);
    EXPECT_EQ(FreeName(text, "exam_clerk", "ask"), "ask2");
    // The rest of the file keeps its bytes: only the lines around the change differ.
    EXPECT_EQ(after.text.substr(0, after.text.find("\"key\": {")), text.substr(0, text.find("\"key\": {")));
}

// "Let the player choose...": what somebody says becomes a question with two answers.
TEST(DialogueEditorTest, AFirstConversationIsMadeOfWhatSomebodySays) {
    InitDatabasesOnce();
    for (const std::string& text : {Finals(), std::string("{ \"dialogues\": [] }\n")}) {
        std::string id, out, error;
        const auto r = DialogueEditor::NewChoice(text, "Old man", {"Good evening.", "", "Tea?"}, &id);
        ASSERT_TRUE(r.Ok()) << r.error;
        EXPECT_EQ(id, "old_man");
        EXPECT_EQ(Errors(r.text), std::vector<std::string>{});
        const DialogueGraph g = DialogueGraph::Of(r.text, id);
        ASSERT_TRUE(g.Find("ask"));
        EXPECT_EQ(g.Find("ask")->lines, (std::vector<std::string>{"Good evening.", "Tea?"}));   // an empty line can't be said
        ASSERT_EQ(g.Find("ask")->choices.size(), 2u);
        EXPECT_EQ(g.Find("ask")->choices[0].text, "Yes.");
        EXPECT_EQ(g.Find("ask")->choices[1].text, "No.");
        for (const auto& c : g.Find("ask")->choices) {
            ASSERT_TRUE(g.Find(c.to)) << c.to;
            EXPECT_EQ(g.Find(c.to)->lines.size(), 1u);
            EXPECT_TRUE(g.Find(c.to)->ends);
        }
        EXPECT_TRUE(g.Unreached().empty());
        EXPECT_EQ(DialogueGraph::Trees(r.text).back(), "old_man");
        ASSERT_TRUE(JsonEdit::RemoveItem(r.text, "/dialogues", DialogueGraph::Trees(text).size(), out, error)) << error;
        EXPECT_EQ(out, text);   // every other byte as it was

        ASSERT_TRUE(DialogueEditor::NewChoice(r.text, "Old man", {"Again?"}, &id).Ok());   // somebody else of that name
        EXPECT_EQ(id, "old_man_2");
        ASSERT_TRUE(DialogueEditor::NewChoice(text, "\xE8\x80\x81\xE4\xBA\xBA", {"Tea?"}, &id).Ok());   // no letters an id can have
        EXPECT_EQ(id, "talk");
        EXPECT_FALSE(DialogueEditor::NewChoice(text, "Old man", {""}).Ok());   // nothing to ask
    }
    EXPECT_FALSE(DialogueEditor::NewChoice("{", "Old man", {"Tea?"}).Ok());
}

TEST(DialogueEditorTest, ChoicesAndPresentChange) {
    InitDatabasesOnce();
    const std::string text = Finals();
    using namespace DialogueEditor;
    auto r = SetChoice(text, "exam_clerk", "ask", 2, "text", "Nothing else.");
    ASSERT_TRUE(r.Ok()) << r.error;
    r = SetChoice(r.text, "exam_clerk", "ask", 2, "goto", "look");
    ASSERT_TRUE(r.Ok()) << r.error;
    r = SetChoice(r.text, "exam_clerk", "ask", 2, "if", ordered_json::parse(R"([{"flag": "questioned_exam_clerk"}])"));
    ASSERT_TRUE(r.Ok()) << r.error;
    r = MoveChoice(r.text, "exam_clerk", "ask", 2, -1);
    ASSERT_TRUE(r.Ok()) << r.error;
    EXPECT_FALSE(MoveChoice(r.text, "exam_clerk", "ask", 0, -1).Ok());
    ordered_json ask = NodeOf(r.text, "exam_clerk", "ask");
    EXPECT_EQ(ask["choices"][1]["text"], "Nothing else.");
    EXPECT_EQ(ask["choices"][1]["goto"], "look");
    EXPECT_TRUE(Errors(r.text).empty());

    // Present: what can be shown comes from the game; "default" first and last.
    const std::vector<std::string> things{"red_ink", "unbroken_seal", "answered_paper"};
    EXPECT_FALSE(SetPresent(text, "exam_clerk", "ask", "torn_letter", "seal", &things).Ok());
    r = SetPresent(text, "exam_clerk", "ask", "red_ink", "paper", &things);
    ASSERT_TRUE(r.Ok()) << r.error;
    EXPECT_EQ(NodeOf(r.text, "exam_clerk", "ask")["present"]["red_ink"], "paper");
    EXPECT_TRUE(Errors(r.text).empty());
    EXPECT_FALSE(SetPresent(text, "exam_clerk", "ask", "default", "").Ok());   // others still listed
    EXPECT_FALSE(SetPresent(text, "exam_clerk", "key", "red_ink", "ask").Ok());  // no default yet
    r = SetPresent(text, "exam_clerk", "key", "default", "shrug");
    ASSERT_TRUE(r.Ok()) << r.error;
    EXPECT_TRUE(Errors(r.text).empty());
    const auto off = SetPresent(r.text, "exam_clerk", "key", "default", "");
    ASSERT_TRUE(off.Ok()) << off.error;
    EXPECT_EQ(off.text, text);
}

TEST(DialogueEditorTest, StartEntries) {
    const std::string text = R"({ "dialogues": [ { "id": "t", "start": "a", "nodes": { "a": { "lines": ["A."] }, "b": { "lines": ["B."] } } } ] })";
    using namespace DialogueEditor;
    auto r = AddStart(text, "t", "b");
    ASSERT_TRUE(r.Ok()) << r.error;
    ordered_json start = DialogueGraph::Of(r.text, "t").written["start"];
    ASSERT_EQ(start.size(), 2u);
    EXPECT_EQ(start[0]["node"], "b");
    EXPECT_EQ(start[1]["node"], "a");   // still where it starts when nothing else holds
    r = SetStartIf(r.text, "t", 0, ordered_json::parse(R"([{"flag": "x"}])"));
    ASSERT_TRUE(r.Ok()) << r.error;
    EXPECT_TRUE(DialogueGraph::Of(r.text, "t").startConditions);
    r = RemoveStart(r.text, "t", 0);
    ASSERT_TRUE(r.Ok()) << r.error;
    EXPECT_NE(r.warning.find("\"b\""), std::string::npos);   // nothing leads there now
    EXPECT_FALSE(RemoveStart(r.text, "t", 0).Ok());           // the last one
    r = SetStart(text, "t", 0, "b");
    ASSERT_TRUE(r.Ok()) << r.error;
    EXPECT_EQ(r.text, R"({ "dialogues": [ { "id": "t", "start": "b", "nodes": { "a": { "lines": ["A."] }, "b": { "lines": ["B."] } } } ] })");
}

// An arrow under a misspelled field isn't one the game or the canvas knows, but it still names the node.
TEST(DialogueEditorTest, AMisspelledArrowStopsRenamingAndTakingAway) {
    const auto tree = [](const std::string& more) {
        return R"({"dialogues": [{"id": "d", "start": "a", "nodes": {"a": {"lines": ["b"], "choices": [{"text": "b"}]}, "b": {"lines": ["x"]}, "c": {)" +
               more + "}}}]}";
    };
    EXPECT_EQ(DialogueEditor::RenameNode(tree(""), "d", "b", "z").error, "");
    EXPECT_EQ(DialogueEditor::RemoveNode(tree(""), "d", "b").error, "");
    for (const std::string more : {R"("gotoo": "b")", R"("presentt": {"default": "b"})", R"("choices": [{"text": "x", "gotoo": "b"}])"}) {
        const std::string why = "node \"c\" of \"d\" is broken and still names \"b\"; mend it first";
        EXPECT_EQ(DialogueEditor::RenameNode(tree(more), "d", "b", "z").error, why) << more;
        EXPECT_EQ(DialogueEditor::RemoveNode(tree(more), "d", "b").error, why) << more;
        EXPECT_EQ(DialogueEditor::RenameNode(tree(more), "d", "a", "z").error, "") << more;
    }
    EXPECT_EQ(DialogueEditor::RemoveNode(tree(R"("gotoo": "c")"), "d", "c").error, "");   // it goes with the node
    const std::string start = R"({"dialogues": [{"id": "d", "start": [{"node": "a"}, {"nod": "b"}], "nodes": {"a": {}, "b": {}}}]})";
    EXPECT_EQ(DialogueEditor::RenameNode(start, "d", "b", "z").error, "the start of \"d\" is broken and still names \"b\"; mend it first");
}
