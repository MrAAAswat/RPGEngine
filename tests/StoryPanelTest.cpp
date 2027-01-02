// The Story panel driven as a person would: its forms typed into and Enter
// pressed, Ctrl+Z, headless (ImGui without a window), on a copy of the game's
// files (ResourcePaths::Detail::UseRoot), so a change reaches the files and
// the panel reads them again.
#include "ContentTools.hpp"
#include "EditorContext.hpp"
#include "ImGuiClick.hpp"
#include "MapViewerModel.hpp"
#include "ResourcePaths.hpp"
#include "RuleFormWidget.hpp"
#include "StoryPanel.hpp"
#include "TestHelpers.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <thread>

namespace fs = std::filesystem;

namespace {

std::map<std::string, std::string> DataOf(const fs::path& dir) {
    std::map<std::string, std::string> out;
    for (const auto& e : fs::directory_iterator(dir / "data")) {
        std::ifstream in(e.path(), std::ios::binary);
        out[e.path().filename().u8string()] = std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    return out;
}

class StoryPanelTest : public ::testing::Test {
protected:
    void SetUp() override {
        InitDatabasesOnce();
        const std::string real = ResourcePaths::Root();
        m_Dir = fs::temp_directory_path() /
                ("rpgengine_story_panel_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(m_Dir);
        for (const char* folder : {"data", "maps", "schemas"})
            fs::copy(fs::u8path(real) / folder, m_Dir / folder, fs::copy_options::recursive);
        std::ofstream(m_Dir / "assets-from.txt") << real << "\n";   // fonts and pictures from the real folder
        Prepare();
        m_Real = ResourcePaths::Detail::UseRoot(m_Dir.generic_u8string());
        m_ImGui = ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(1280, 720);
        io.IniFilename = nullptr;
        panel = std::make_unique<StoryPanel>(Root(), (m_Dir / "backup").generic_u8string());
        unsigned char* pixels = nullptr;
        int w = 0, h = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
        context.root = Root();
        before = DataOf(m_Dir);
    }
    void TearDown() override {
        panel.reset();
        ImGui::DestroyContext(m_ImGui);
        ResourcePaths::Detail::UseRoot(m_Real);
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }
    virtual void Prepare() {}   // the copy, before the panel reads it
    std::string Root() const { return m_Dir.generic_u8string(); }
    std::map<std::string, std::string> Data() const { return DataOf(m_Dir); }

    // One frame of the panel in a window as big as the screen.
    void Frame() {
        ImGuiIO& io = ImGui::GetIO();
        io.DeltaTime = 1.0f / 60;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("story view", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
        panel->Draw(context);
        ImGui::End();
        ImGui::Render();
    }
    void Frames(int n) {
        for (int i = 0; i < n; ++i) Frame();
    }
    // A key pressed (with Ctrl) for a frame, then let go of.
    void Press(ImGuiKey key, bool ctrl = false, bool shift = false) {
        ImGuiIO& io = ImGui::GetIO();
        if (ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, true);
        if (shift) io.AddKeyEvent(ImGuiMod_Shift, true);
        io.AddKeyEvent(key, true);
        Frame();
        io.AddKeyEvent(key, false);
        if (ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, false);
        if (shift) io.AddKeyEvent(ImGuiMod_Shift, false);
        Frame();
    }
    bool Click(const char* window, ImGuiClick::Path path) { return ImGuiClick::Click([this] { Frame(); }, window, path); }
    bool Pick(const char* window, ImGuiClick::Path list, ImGuiClick::Path option) {
        return ImGuiClick::Pick([this] { Frame(); }, window, list, option);
    }
    nlohmann::json Read(const std::string& file) const { return nlohmann::json::parse(Data().at(file)); }
    void Type(const char* text) {
        Press(ImGuiKey_A, true);   // over what the box holds
        ImGui::GetIO().AddInputCharactersUTF8(text);
        Frame();
    }

    std::unique_ptr<StoryPanel> panel;
    EditorContext context;
    std::map<std::string, std::string> before;

private:
    fs::path m_Dir;
    std::string m_Real;
    ImGuiContext* m_ImGui = nullptr;
};

}  // namespace

constexpr int SAYS_ONE_THING = 105;   // a person of The Finals on NTUT with one thing always said

TEST_F(StoryPanelTest, RenamingAFlagInItsFormAndCtrlZ) {
    ASSERT_TRUE(panel->Select("flag:questioned_professor"));
    Frames(2);
    ASSERT_TRUE(panel->OpenForm("rename"));
    EXPECT_TRUE(panel->Editing());
    Frames(3);   // the form appears, its box takes the keys
    Type("heard_the_alibi");
    Press(ImGuiKey_Enter);
    EXPECT_EQ(panel->Status(),
              "Saved: renamed the flag \"questioned_professor\" to \"heard_the_alibi\" (4 places in 3 files; saves made before carry over).");
    EXPECT_EQ(panel->Selected(), "flag:heard_the_alibi");
    const auto after = Data();
    for (const auto& [file, text] : after) {
        const bool changed = file == "case.json" || file == "dialogues.json" || file == "story.json";
        EXPECT_EQ(text != before.at(file), changed) << file;
    }
    EXPECT_EQ(ContentTools::Texts(ContentTools::CheckAll()), std::vector<std::string>{});   // --check on the renamed copy
    Frames(2);
    Press(ImGuiKey_Z, true);   // undo: all three files back
    EXPECT_EQ(Data(), before);
    EXPECT_EQ(panel->Selected(), "");   // the renamed flag is gone again
    Press(ImGuiKey_Y, true);   // redo
    EXPECT_EQ(Data(), after);
}

TEST_F(StoryPanelTest, ANewSituationFromItsFormIsSelected) {
    ASSERT_TRUE(panel->Select("situation:seal_explained"));
    Frames(2);
    ASSERT_TRUE(panel->OpenForm("situation"));
    Frames(3);
    Type("The clerk's second look");
    Press(ImGuiKey_Enter);
    EXPECT_EQ(panel->Selected(), "situation:the_clerk_s_second_look") << panel->Status();
    const std::string story = Data().at("story.json");
    const size_t at = story.find("\"id\": \"the_clerk_s_second_look\"");
    ASSERT_NE(at, std::string::npos);
    EXPECT_LT(story.find("\"id\": \"seal_explained\""), at);   // after the situation it comes after
    EXPECT_NE(story.find("\"after\": [\"seal_explained\"]", at), std::string::npos) << story.substr(at, 300);
    Frames(2);
    Press(ImGuiKey_Z, true);
    EXPECT_EQ(Data(), before);
}

TEST_F(StoryPanelTest, ARefusedFormSaysWhyAndWritesNothing) {
    ASSERT_TRUE(panel->Select("flag:questioned_professor"));
    Frames(2);
    ASSERT_TRUE(panel->OpenForm("rename"));
    Frames(3);
    Type("met_ta1");   // another flag's name
    Press(ImGuiKey_Enter);
    EXPECT_EQ(Data(), before);
    EXPECT_EQ(panel->Selected(), "flag:questioned_professor");
    Press(ImGuiKey_Escape);   // the form closes; nothing was written
    EXPECT_EQ(Data(), before);
    EXPECT_FALSE(panel->OpenForm("remove"));   // a flag is selected, not a situation
}

// The dialogue canvas: a conversation opened at a node, a node made from the
// form (linked after that node's lines in the same step), undone with Ctrl+Z.
TEST_F(StoryPanelTest, ANewNodeOnTheDialogueCanvasIsLinkedAndUndone) {
    ASSERT_TRUE(panel->Select("dialogue:exam_clerk#/nodes/key"));
    EXPECT_EQ(panel->OpenTree(), "exam_clerk");
    EXPECT_EQ(panel->OpenNode(), "key");
    panel->SetEditing(true);
    Frames(2);
    ASSERT_TRUE(panel->OpenForm("node"));
    Frames(3);
    Type("janitor");
    Press(ImGuiKey_Enter);
    EXPECT_EQ(panel->Status(), "Saved: new node \"janitor\" in \"exam_clerk\", after \"key\".");
    EXPECT_EQ(panel->OpenNode(), "janitor");
    const auto after = Data();
    for (const auto& [file, text] : after) EXPECT_EQ(text != before.at(file), file == "dialogues.json") << file;
    EXPECT_NE(after.at("dialogues.json").find("\"goto\": \"janitor\""), std::string::npos);
    EXPECT_EQ(ContentTools::Texts(ContentTools::CheckAll()), std::vector<std::string>{});
    Frames(2);
    Press(ImGuiKey_Z, true);
    EXPECT_EQ(Data(), before);
    EXPECT_EQ(panel->OpenNode(), "");   // it is gone again
    EXPECT_FALSE(panel->Select("dialogue:no_such_talk"));
    Press(ImGuiKey_Escape);   // the conversation closes
    EXPECT_EQ(panel->OpenTree(), "");
}

// The side panel is narrow: a step's boxes and buttons go on the next line there, never out of sight.
TEST_F(StoryPanelTest, AStepFoldsToTheWidthThereIs) {
    const ContentTools::GameRuleSet game;
    KindCatalog catalog(game.Get());
    const auto drawn = [&](const char* kind, float width) {   // the room the row took, and the room there is
        const auto mode = game.Get().HasCondition(kind) ? RuleForm::Mode::CONDITIONS : RuleForm::Mode::EFFECTS;
        RuleForm form(game.Get(), mode, nlohmann::ordered_json::array(), "a test");
        EXPECT_TRUE(form.Add("", kind));
        ImVec2 took;
        for (int i = 0; i < 3; ++i) {
            ImGui::GetIO().DeltaTime = 1.0f / 60;
            ImGui::NewFrame();
            ImGui::SetNextWindowSize(ImVec2(width, 600));
            ImGui::Begin("fold", nullptr, ImGuiWindowFlags_NoSavedSettings);
            RuleFormWidget::Draw(form, catalog);
            took = ImVec2(ImGui::GetCurrentWindow()->DC.CursorMaxPos.x - ImGui::GetWindowContentRegionMax().x - ImGui::GetWindowPos().x,
                          ImGui::GetCursorPosY());
            ImGui::End();
            ImGui::Render();
        }
        return took;
    };
    for (const bool simple : {false, true})
        for (const char* kind : {"flag", "not_flag", "has_item", "set_flag", "give_item", "take_item", "say", "ending"}) {
            catalog.simple = simple;
            const ImVec2 narrow = drawn(kind, 340), wide = drawn(kind, 900);
            EXPECT_LE(narrow.x, 0) << kind << (simple ? ", simple" : "");
            EXPECT_LE(wide.x, 0) << kind;
            EXPECT_LT(wide.y, narrow.y) << kind;   // one line, where there is room
        }
}

// "remember this choice" on an answer of a conversation, and off again.
TEST_F(StoryPanelTest, AnAnswerIsRememberedWithATick) {
    ASSERT_TRUE(panel->Select("dialogue:exam_clerk#/nodes/ask"));
    panel->SetEditing(true);
    Frames(2);
    ASSERT_TRUE(Click("/tree details_", {0, "remember this choice"}));
    EXPECT_EQ(panel->Status(), "Saved: the answer \"Who has a key to this room?\" is remembered (picked_who_has_a_key_to_this_room).");
    EXPECT_EQ(panel->OpenNode(), "ask");
    EXPECT_EQ(Read("story.json")["flags"]["picked_who_has_a_key_to_this_room"]["choice"], true);
    EXPECT_EQ(ContentTools::Texts(ContentTools::CheckAll()), std::vector<std::string>{});
    const auto ticked = Data();
    Frames(2);
    ASSERT_TRUE(Click("/tree details_", {0, "picked_who_has_a_key_to_this_room", "###remember"}));
    EXPECT_EQ(Data(), before);
    Frames(2);
    Press(ImGuiKey_Z, true);
    EXPECT_EQ(Data(), ticked);
}

namespace {
// The endings view, as somebody uses it: an ending made, its page written, what comes after it,
// three places that lead to it, one shown and one taken away; and every step undone.
TEST_F(StoryPanelTest, AnEndingIsMadeInTheEndingsView) {
    ASSERT_TRUE(panel->OpenEndings());
    EXPECT_TRUE(panel->Editing());
    EXPECT_TRUE(panel->EndingsOpen());
    Frames(2);
    ASSERT_TRUE(Click("/endings_", {"+ new ending..."}));
    Frames(2);
    Type("The last bus");
    Press(ImGuiKey_Enter);
    EXPECT_EQ(panel->Status(), "Saved: new ending \"The last bus\" (the_last_bus).");
    EXPECT_EQ(panel->OpenEnding(), "the_last_bus");
    Frames(2);
    const auto ending = [&] { return Read("story.json")["endings"][0]; };

    ASSERT_TRUE(Click("/ending_", {"pages", 0, "##lines"}));
    Type("You missed it.");
    Press(ImGuiKey_Enter);
    ImGui::GetIO().AddInputCharactersUTF8("It rains.");
    Frame();
    Press(ImGuiKey_Enter, true);
    EXPECT_EQ(ending()["pages"][0]["lines"], nlohmann::json({"You missed it.", "It rains."})) << panel->Status();
    ASSERT_TRUE(Click("/ending_", {"the player goes on"}));
    EXPECT_EQ(ending()["goOn"], true);
    EXPECT_EQ(ending()["once"], true);
    ASSERT_TRUE(Click("/ending_", {"only the first time"}));
    EXPECT_FALSE(ending().contains("once"));

    // Talking to somebody, if they have something.
    ASSERT_TRUE(Pick("/ending_", {"##when"}, {"talks to somebody"}));
    ASSERT_TRUE(Pick("/ending_", {"##which"}, {"105", "###person"}));
    ASSERT_TRUE(Pick("/ending_", {"##only"}, {"has an item"}));
    ASSERT_TRUE(Pick("/ending_", {"##only which"}, {"StudentCard"}));
    ASSERT_TRUE(Click("/ending_", {"Add"}));
    EXPECT_EQ(panel->Status(), "Saved: the ending \"the_last_bus\" comes when the player talks to NPC 105.");
    const nlohmann::json npcs = Read("npcs.json")["npcs"];
    nlohmann::json guard;
    for (const auto& npc : npcs)
        if (npc["id"] == 105) guard = npc;
    EXPECT_EQ(guard["then"][0], nlohmann::json::parse(R"({"if": [{"has_item": "StudentCard"}], "then": [{"ending": "the_last_bus"}]})"));
    // An answer, and a moment.
    ASSERT_TRUE(Pick("/ending_", {"##when"}, {"picks an answer in a conversation"}));
    ASSERT_TRUE(Pick("/ending_", {"##which"}, {"exam_clerk/ask/0", "###answer"}));
    ASSERT_TRUE(Click("/ending_", {"Add"}));
    ASSERT_TRUE(Pick("/ending_", {"##when"}, {"reaches a moment of the story"}));
    ASSERT_TRUE(Pick("/ending_", {"##which"}, {"professor_questioned", "###moment"}));
    ASSERT_TRUE(Click("/ending_", {"Add"}));
    EXPECT_EQ(Read("triggers.json")["triggers"].back()["situation"], "professor_questioned");
    ASSERT_EQ(panel->EndingPlaces().size(), 3u);
    EXPECT_EQ(panel->EndingPlaces()[0], "talks to NPC 105 (Security1), only if they have StudentCard");
    EXPECT_EQ(panel->EndingPlaces()[1].rfind("answers \"", 0), 0u) << panel->EndingPlaces()[1];
    EXPECT_EQ(panel->EndingPlaces()[2].rfind("reaches \"", 0), 0u) << panel->EndingPlaces()[2];

    ASSERT_TRUE(Click("/ending_", {"places", 0, "x"}));
    EXPECT_EQ(Data().at("npcs.json"), before.at("npcs.json"));
    ASSERT_TRUE(Click("/ending_", {"places", 0, "show"}));   // the answer, in its conversation
    EXPECT_FALSE(panel->EndingsOpen());
    EXPECT_EQ(panel->OpenTree(), "exam_clerk");
    EXPECT_EQ(panel->OpenNode(), "ask");
    ASSERT_TRUE(panel->Select("ending:the_last_bus"));
    EXPECT_TRUE(panel->EndingsOpen());
    Frames(2);
    ASSERT_TRUE(Click("/ending_", {"places", 1, "show"}));   // the moment, among the story's blocks
    EXPECT_FALSE(panel->EndingsOpen());
    EXPECT_EQ(panel->Selected(), "situation:professor_questioned");

    panel->OpenEndings();
    Frames(2);
    ASSERT_TRUE(Click("/ending_", {"Take this ending away"}));
    EXPECT_EQ(panel->Status().rfind("Not changed: this leads to \"the_last_bus\" still: ", 0), 0u) << panel->Status();
    for (int i = 0; i < 12; ++i) Press(ImGuiKey_Z, true);
    EXPECT_EQ(Data(), before);   // all of it was this panel's undo
    EXPECT_EQ(panel->OpenEnding(), "");
    EXPECT_FALSE(panel->Select("ending:the_last_bus"));
}

// An ending whose page asks about a flag and an item: what is ticked goes into the script that shows it.
class StoryPanelLookTest : public StoryPanelTest {
protected:
    void Prepare() override {
        std::ofstream(fs::u8path(Root()) / "data" / "story.json", std::ios::binary)
            << R"({ "situations": [], "endings": [{ "id": "gone", "title": "Gone", "pages": [{ "if": [{"flag": "met_ta1"}, {"has_item": "StudentCard"}], "lines": ["Gone."] }] }] })";
    }
};

TEST_F(StoryPanelLookTest, TicksGoIntoTheScript) {
    ASSERT_TRUE(panel->OpenEndings("gone"));
    Frames(2);
    EXPECT_NE(panel->LookScript().find(R"(do [{"clear_flag":"met_ta1"},{"if":[{"has_item":)"), std::string::npos) << panel->LookScript();
    ASSERT_TRUE(Click("/ending_", {"look", "###met_ta1"}));
    ASSERT_TRUE(Click("/ending_", {"look", "###StudentCard"}));
    EXPECT_NE(panel->LookScript().find(R"(do [{"set_flag":"met_ta1"},{"give_item":{"count":1,"item":"StudentCard"}},{"ending":"gone"}])"), std::string::npos)
        << panel->LookScript();
    ASSERT_TRUE(Click("/ending_", {"look", "###met_ta1"}));
    EXPECT_NE(panel->LookScript().find(R"(do [{"clear_flag":"met_ta1"},{"give_item")"), std::string::npos) << panel->LookScript();
    EXPECT_EQ(Data(), before);
}

// The person window sends to a conversation made this moment; Poll would look only now and then.
TEST_F(StoryPanelTest, AConversationJustMadeIsOpenedForEditing) {
    MapViewerModel map(Root(), Root() + "/mapview");
    ASSERT_TRUE(map.Open("NTUT")) << map.statusLine;
    std::string tree;
    ASSERT_TRUE(map.LetThemChoose(SAYS_ONE_THING, &tree)) << map.statusLine;
    EXPECT_FALSE(panel->OpenConversation("nobody"));
    ASSERT_TRUE(panel->OpenConversation(tree)) << panel->Status();
    EXPECT_TRUE(panel->Editing());
    EXPECT_EQ(panel->OpenTree(), tree);
    EXPECT_EQ(panel->OpenNode(), "ask");
    EXPECT_EQ(ContentTools::Texts(ContentTools::CheckAll()), std::vector<std::string>{});
}

// The map window and the Story panel each keep their own undo. A change to a file in one ends the
// other's steps over it, and that one says so.
TEST_F(StoryPanelTest, AChangeInTheMapWindowEndsThePanelsStepsOverTheSameFile) {
    MapViewerModel map(Root(), Root() + "/mapview");
    ASSERT_TRUE(map.Open("NTUT")) << map.statusLine;
    const auto rename = [&](const char* from, const char* to) {   // in the panel: dialogues.json among others
        ASSERT_TRUE(panel->Select(std::string("flag:") + from));
        ASSERT_TRUE(panel->OpenForm("rename"));
        Frames(3);
        Type(to);
        Press(ImGuiKey_Enter);
        ASSERT_EQ(panel->Status().rfind("Saved: ", 0), 0u) << panel->Status();
        Frames(2);
    };
    rename("questioned_professor", "heard_the_alibi");
    ASSERT_TRUE(map.LetThemChoose(SAYS_ONE_THING)) << map.statusLine;
    const auto both = Data();
    ASSERT_TRUE(panel->Poll(true));
    EXPECT_NE(panel->Status().find("the undo steps from before that are gone"), std::string::npos) << panel->Status();
    Frames(2);
    Press(ImGuiKey_Z, true);
    EXPECT_EQ(Data(), both);   // nothing is taken back over the other's change

    map.Poll();   // (its own write, and the panel's before it)
    ASSERT_TRUE(map.CanUndo());
    rename("heard_the_alibi", "knows_the_alibi");
    const fs::path talks = fs::u8path(Root()) / "data" / "dialogues.json";
    fs::last_write_time(talks, fs::last_write_time(talks) + std::chrono::seconds(2));   // as if nobody clicked twice in a second
    EXPECT_TRUE(map.Poll());
    EXPECT_FALSE(map.CanUndo());
    EXPECT_NE(map.statusLine.find("the undo steps from before that are gone"), std::string::npos) << map.statusLine;

    std::ofstream(fs::u8path(Root()) / "data" / "zones.json", std::ios::app) << "\n";   // a file no step is over
    ASSERT_TRUE(panel->Poll(true));
    EXPECT_EQ(panel->Status().find("undo steps"), std::string::npos) << panel->Status();
    Frames(2);
    Press(ImGuiKey_Z, true);
    EXPECT_NE(Data().at("dialogues.json").find("heard_the_alibi"), std::string::npos);   // still there to take back
}

// A file saved half typed changes nothing on the panel until it is whole again: the
// conversation stays open, and so does a story that has only endings.
class StoryPanelHalfTypedTest : public StoryPanelTest {
protected:
    void Prepare() override {
        dir = fs::u8path(Root());
        std::ofstream(dir / "data" / "story.json", std::ios::binary)
            << R"({ "situations": [], "endings": [{ "id": "gone", "title": "Gone", "pages": [{ "lines": ["Gone."] }, { "lines": ["Far."] }, { "lines": ["Away."] }] }] })";
    }
    void Write(const std::string& file, const std::string& text) {
        std::ofstream(dir / "data" / file, std::ios::binary) << text;
        std::this_thread::sleep_for(std::chrono::milliseconds(550));   // it looks every half second
        EXPECT_TRUE(panel->Poll());
        Frames(2);
    }
    fs::path dir;
};

TEST_F(StoryPanelHalfTypedTest, KeepsWhatItShowed) {
    EXPECT_EQ(panel->About(), "no situations in story.json: its flags, items and conversations, joined where one leads to another");
    ASSERT_TRUE(panel->Select("dialogue:exam_clerk#/nodes/ask"));
    Frames(2);
    for (const char* file : {"dialogues.json", "story.json", "items.json", "npcs.json"}) {
        SCOPED_TRACE(file);
        const std::string whole = before.at(file);
        Write(file, whole.substr(0, whole.size() - 20));
        EXPECT_EQ(panel->Status().rfind(std::string(file) + " isn't valid JSON (line ", 0), 0u) << panel->Status();
        EXPECT_NE(panel->Status().find("showing the story as it was"), std::string::npos);
        EXPECT_EQ(panel->OpenTree(), "exam_clerk");
        EXPECT_EQ(panel->OpenNode(), "ask");
        EXPECT_NE(panel->About().find("no situations in story.json"), std::string::npos) << panel->About();
        Write(file, whole);
        EXPECT_EQ(panel->Status(), "Read the story's files again.");
        EXPECT_EQ(panel->OpenNode(), "ask");
    }
}

// What is shown meanwhile is from before: a page's or an answer's place in it may be another's now.
TEST_F(StoryPanelHalfTypedTest, NothingIsChangedMeanwhile) {
    const auto pages = [&] { return Read("story.json")["endings"][0]["pages"].size(); };
    ASSERT_TRUE(panel->OpenEndings("gone"));
    Frames(2);
    ASSERT_TRUE(Click("/ending_", {"pages", 0, "take this page away"}));
    ASSERT_EQ(pages(), 2u) << panel->Status();
    const std::string whole = before.at("npcs.json");
    Write("npcs.json", whole.substr(0, whole.size() - 20));
    for (int i = 0; i < 2; ++i) {
        ASSERT_TRUE(Click("/ending_", {"pages", 0, "take this page away"}));
        EXPECT_EQ(pages(), 2u);
        EXPECT_EQ(panel->Status().rfind("Not changed: npcs.json isn't valid JSON (line ", 0), 0u) << panel->Status();
    }
    EXPECT_FALSE(panel->OpenForm("ending"));   // what is typed there would be lost
    Press(ImGuiKey_Z, true);   // what was done before can be taken back
    EXPECT_EQ(pages(), 3u) << panel->Status();
    Write("npcs.json", whole);
    ASSERT_TRUE(Click("/ending_", {"pages", 0, "take this page away"}));
    EXPECT_EQ(pages(), 2u) << panel->Status();
}

// A conversation with two remembered answers, and somebody who asks about the first.
class StoryPanelAnswersTest : public StoryPanelTest {
protected:
    void Prepare() override {
        const fs::path data = fs::u8path(Root()) / "data";
        const auto write = [&](const char* file, const char* text) { std::ofstream(data / file, std::ios::binary) << text; };
        write("story.json", R"({ "situations": [], "flags": {
  "picked_burn_it": { "about": "Answered \"Burn it.\" to \"What about it?\"", "choice": true },
  "picked_keep_it": { "about": "They still have it", "choice": true }
} }
)");
        write("dialogues.json", R"({ "dialogues": [
  { "id": "letter", "start": "q", "nodes": {
    "q": { "lines": ["A letter.", "What about it?"], "choices": [
      { "text": "Burn it.", "if": [{ "not_flag": "picked_burn_it" }], "then": [{ "set_flag": "picked_burn_it" }, { "clear_flag": "picked_keep_it" }] },
      { "text": "Keep it.", "then": [{ "set_flag": "picked_keep_it" }, { "clear_flag": "picked_burn_it" }] },
      { "text": "Not yet." }
    ] }
  } }
] }
)");
        write("npcs.json", R"({ "npcs": [
  { "id": 101, "name": "Old man", "texture": "TA0", "dialogue": "letter" },
  { "id": 102, "name": "Woman", "texture": "TA0", "dialogue": [{"if": [{"flag": "picked_keep_it"}], "lines": ["Careful."]}, {"lines": ["Hello."]}] }
] }
)");
        write("triggers.json", "{ \"triggers\": [] }\n");
        write("zones.json", "{ \"zones\": [] }\n");
    }
    void Open() {
        ASSERT_TRUE(panel->Select("dialogue:letter#/nodes/q"));
        panel->SetEditing(true);
        Frames(2);
    }
    nlohmann::json Answers() const { return Read("dialogues.json")["dialogues"][0]["nodes"]["q"]["choices"]; }
    nlohmann::json Flags() const { return Read("story.json")["flags"]; }
};

// An answer taken away goes with what only it remembered, unless somebody asks about that: they
// would wait for good.
TEST_F(StoryPanelAnswersTest, AnAnswerTakenAwayIsntRememberedEither) {
    Open();
    ASSERT_TRUE(Click("/tree details_", {1, "x"}));
    EXPECT_EQ(panel->Status().rfind("Not changed: the answer \"Keep it.\" is remembered, and this asks about it: NPC 102 Woman (TA0)", 0), 0u) << panel->Status();
    EXPECT_EQ(Data(), before);
    ASSERT_TRUE(Click("/tree details_", {0, "x"}));   // only it asks whether it was picked
    EXPECT_EQ(panel->Status().rfind("Saved: took the choice \"Burn it.\" away", 0), 0u) << panel->Status();
    EXPECT_EQ(Flags(), nlohmann::json::parse(R"({"picked_keep_it": {"about": "They still have it", "choice": true}})"));
    EXPECT_EQ(Answers(), nlohmann::json::parse(R"([{"text": "Keep it.", "then": [{"set_flag": "picked_keep_it"}]}, {"text": "Not yet."}])"));
    Frames(2);
    ASSERT_TRUE(Click("/tree details_", {1, "x"}));   // one that isn't remembered
    EXPECT_EQ(Answers().size(), 1u) << panel->Status();
    Press(ImGuiKey_Z, true);
    Press(ImGuiKey_Z, true);
    EXPECT_EQ(Data(), before);
}

// What a flag means is written with the answer's words and its question's: it follows them, as
// long as nobody wrote something else there.
TEST_F(StoryPanelAnswersTest, WhatIsRememberedFollowsTheWords) {
    Open();
    const auto about = [&](const char* flag) { return Flags()[flag]["about"].get<std::string>(); };
    const auto words = [&](int answer, const char* text) {
        ASSERT_TRUE(Click("/tree details_", {answer, "##text"}));
        Type(text);
        Press(ImGuiKey_Enter);
        Frames(2);
    };
    words(0, "Into the stove.");
    EXPECT_EQ(about("picked_burn_it"), "Answered \"Into the stove.\" to \"What about it?\"") << panel->Status();
    words(1, "It is mine.");
    EXPECT_EQ(about("picked_keep_it"), "They still have it");
    ASSERT_TRUE(Click("/tree details_", {"##lines", "##shown"}));
    Frames(2);
    Type("What now?");
    Press(ImGuiKey_Enter, true);
    EXPECT_EQ(Read("dialogues.json")["dialogues"][0]["nodes"]["q"]["lines"], nlohmann::json({"What now?"})) << panel->Status();
    EXPECT_EQ(about("picked_burn_it"), "Answered \"Into the stove.\" to \"What now?\"");
    for (int i = 0; i < 3; ++i) Press(ImGuiKey_Z, true);
    EXPECT_EQ(Data(), before);
}

// The places of an ending in words: what they ask, and those it can never come from.
class StoryPanelPlacesTest : public StoryPanelAnswersTest {
protected:
    void Prepare() override {
        StoryPanelAnswersTest::Prepare();
        const fs::path data = fs::u8path(Root()) / "data";
        std::ofstream(data / "story.json", std::ios::binary) << R"({ "situations": [], "endings": [
  { "id": "ashes", "title": "Ashes", "pages": [{ "lines": ["Ashes."] }] },
  { "id": "sent", "title": "Delivered", "pages": [{ "lines": ["It is there."] }] },
  { "id": "dawn", "title": "Dawn", "goOn": true, "pages": [{ "lines": ["Dawn."] }] }
], "flags": { "picked_burn_it": { "about": "Answered \"Burn it.\"", "choice": true }, "picked_keep_it": { "choice": true } } }
)";
        std::ofstream(data / "npcs.json", std::ios::binary) << R"({ "npcs": [
  { "id": 101, "name": "Old man", "texture": "TA0", "dialogue": "letter", "then": [
    { "if": [{ "flag": "picked_burn_it" }], "then": [{ "ending": "sent" }] }, { "if": [{ "not_flag": "picked_burn_it" }], "then": [{ "ending": "sent" }] },
    { "ending": "ashes" }, { "ending": "dawn" }, { "ending": "sent" }] },
  { "id": 102, "name": "Driver", "texture": "TA0", "dialogue": "bus", "then": [{ "ending": "ashes" }] }
] }
)";
        std::ofstream(data / "dialogues.json", std::ios::binary) << R"({ "dialogues": [
  { "id": "letter", "start": "q", "nodes": { "q": { "lines": ["Well?"], "choices": [
    { "text": "Burn it.", "then": [{ "set_flag": "picked_burn_it" }] }, { "text": "Not yet.", "then": [{ "warp": "NTUT 5 5" }] }] } } },
  { "id": "bus", "start": "q", "nodes": { "q": { "lines": ["Where to?"], "choices": [
    { "text": "The campus.", "then": [{ "warp": "NTUT 5 5" }] }, { "text": "The wood.", "goto": "wood" }] },
    "wood": { "lines": ["As you like."], "then": [{ "warp": "wood 5 5" }] } } }
] }
)";
    }
};

TEST_F(StoryPanelPlacesTest, APlaceItNeverComesFromSaysWhy) {
    ASSERT_TRUE(panel->OpenEndings("sent"));
    const std::string nowhere = " (stands on no map)";   // (this game's maps are The Finals')
    auto places = panel->EndingPlaces();
    for (auto& p : places) p = p.substr(0, p.find(nowhere));
    EXPECT_EQ(places, (std::vector<std::string>{
                          "talks to Old man, only if it is so: Answered \"Burn it.\"  (picked_burn_it)",
                          "talks to Old man, only if it isn't so: Answered \"Burn it.\"  (picked_burn_it)",
                          "talks to Old man, but it never comes: \"Ashes\" always ends the game first there",
                      }));
    ASSERT_TRUE(panel->OpenEndings("ashes"));
    places = panel->EndingPlaces();
    for (auto& p : places) p = p.substr(0, p.find(nowhere));
    EXPECT_EQ(places, (std::vector<std::string>{
                          "talks to Old man",
                          "talks to Driver, but it never comes: their conversation always takes the player to another map",
                      }));
    ASSERT_TRUE(panel->OpenEndings("dawn"));   // one the player goes on after is shown before the game is over
    EXPECT_EQ(panel->EndingPlaces()[0].substr(0, 17), "talks to Old man");
    EXPECT_EQ(panel->EndingPlaces()[0].find("never"), std::string::npos);
}

// A new game that is over as it starts: its page is looked at by starting it, no other can be.
class StoryPanelOverAtStartTest : public StoryPanelTest {
protected:
    void Prepare() override {
        const fs::path data = fs::u8path(Root()) / "data";
        std::ofstream(data / "story.json", std::ios::binary) << R"({ "situations": [], "endings": [
  { "id": "gone", "title": "Gone", "pages": [{ "lines": ["Gone."] }] }, { "id": "home", "title": "Home", "pages": [{ "lines": ["Home."] }] }] })";
        const std::string map = ContentTools::GameRuleSet().Definition().Start().map;
        std::ofstream(data / "triggers.json", std::ios::binary)
            << R"({"triggers": [{"id": "t", "on": "MapEntered", "map": ")" << map << R"(", "then": [{"say": "Oh no."}, {"ending": "gone"}]}]})";
    }
};

TEST_F(StoryPanelOverAtStartTest, OnlyThatPageIsLookedAt) {
    ASSERT_TRUE(panel->OpenEndings("gone"));
    const std::string script = panel->LookScript();
    EXPECT_EQ(script.find("\ndo "), std::string::npos) << script;   // nothing can be done after it
    EXPECT_NE(script.find("\nsettle"), std::string::npos) << script;
    EXPECT_EQ(script.substr(script.size() - 6), "\nplay\n") << script;
    ASSERT_TRUE(panel->OpenEndings("home"));
    EXPECT_EQ(panel->LookScript(), "");
}

class StoryPanelOnABuildCopyTest : public StoryPanelTest {
protected:
    void Prepare() override { std::ofstream(fs::u8path(Root()) / ".copied-by-build") << "copied\n"; }
};
}  // namespace

// The next build overwrites a build folder's copy: the story isn't changed there, as the map isn't.
TEST_F(StoryPanelOnABuildCopyTest, IsNotEditedUnlessAllowed) {
    ASSERT_TRUE(panel->Select("flag:questioned_professor"));
    panel->SetEditing(true);
    EXPECT_FALSE(panel->Editing());
    EXPECT_NE(panel->Status().find("build folder's copy"), std::string::npos) << panel->Status();
    EXPECT_FALSE(panel->OpenForm("rename"));
    EXPECT_FALSE(panel->OpenEndings());
    EXPECT_FALSE(panel->EndingsOpen());
    Frames(2);
    EXPECT_EQ(Data(), before);
    panel->AllowBuildCopy(true);   // --edit-copy
    EXPECT_TRUE(panel->OpenForm("rename"));
    EXPECT_TRUE(panel->Editing());
}

namespace {
class StoryPanelWithWrongTypesTest : public StoryPanelTest {
protected:
    void Prepare() override {
        const std::string file = Root() + "/data/dialogues.json";
        std::ifstream in(fs::u8path(file), std::ios::binary);
        auto content = nlohmann::ordered_json::parse(in);
        in.close();
        auto& tree = content["dialogues"][0];
        id = tree["id"].get<std::string>();
        tree["start"] = nlohmann::ordered_json::parse(R"([{"node": 7}, 5])");
        node = tree["nodes"].begin().key();
        content["dialogues"][1]["start"] = 7;
        other = content["dialogues"][1]["id"].get<std::string>();
        tree["nodes"][node]["choices"] = nlohmann::ordered_json::parse(R"([7, {"text": 5, "goto": 6, "if": 7, "then": "x"}])");
        std::ofstream(fs::u8path(file), std::ios::binary) << content.dump(2);
    }
    std::string id, other, node;
};
}  // namespace

// A conversation the game leaves out can still be opened, to put it right.
TEST_F(StoryPanelWithWrongTypesTest, TheConversationIsDrawn) {
    for (const bool editing : {false, true}) {
        panel->SetEditing(editing);
        ASSERT_TRUE(panel->Select("dialogue:" + id));
        ASSERT_NO_THROW(Frames(2)) << editing;
        ASSERT_TRUE(panel->Select("dialogue:" + id + "#/nodes/" + node));
        ASSERT_NO_THROW(Frames(2)) << editing;
        ASSERT_TRUE(panel->Select("dialogue:" + other));
        ASSERT_NO_THROW(Frames(2)) << editing;
    }
    EXPECT_EQ(Data(), before);
}
