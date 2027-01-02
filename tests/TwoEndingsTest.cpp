// What somebody does in the Studio to give a new game two endings, without opening a file: a person
// put on a map and given a first conversation, an answer remembered, and an ending for each way.
// The forms are clicked and typed into without a window, with the Studio's own game (DataGame: this
// is a program of its own, StudioGameTests). tests/play/endings/ is the game that comes out of it;
// its two play scripts go to each page.
#include "GameFolder.hpp"
#include "ImGuiClick.hpp"
#include "LiveRules.hpp"
#include "MapEditor.hpp"
#include "MapViewerModel.hpp"
#include "PersonWindow.hpp"
#include "ResourcePaths.hpp"
#include "StoryPanel.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>

namespace fs = std::filesystem;

namespace {

constexpr int OLD_MAN = 101, WOMAN = 102;
const fs::path SOURCE = fs::u8path(RPGENGINE_SOURCE_DIR), KEPT = SOURCE / "tests/play/endings/Resources";

// The data and the maps of a game, by name, with any line ends.
std::map<std::string, std::string> FilesOf(const fs::path& resources) {
    std::map<std::string, std::string> out;
    for (const char* folder : {"data", "maps"}) {
        if (!fs::is_directory(resources / folder)) continue;
        for (const auto& e : fs::directory_iterator(resources / folder)) {
            std::ifstream in(e.path(), std::ios::binary);
            std::string text(std::istreambuf_iterator<char>(in), {});
            text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
            out[folder + ("/" + e.path().filename().u8string())] = text;
        }
    }
    return out;
}

class TwoEndingsTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_Dir = fs::u8path(::testing::TempDir()) / "rpgengine_two_endings";
        fs::remove_all(m_Dir);
        ASSERT_EQ(GameFolder::New((SOURCE / "games/starter").u8string(), m_Dir.u8string(), "The Letter", 7), "");
        m_Real = ResourcePaths::Detail::UseRoot((m_Dir / "Resources").generic_u8string());
        m_ImGui = ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(1280, 1400);
        io.IniFilename = nullptr;
        m_Panel = std::make_unique<StoryPanel>(Root(), (m_Dir / "mapview/backup").generic_u8string());   // before the letters are drawn: it adds some
        unsigned char* pixels = nullptr;
        int w = 0, h = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    }
    void TearDown() override {
        m_Panel.reset();
        ImGui::DestroyContext(m_ImGui);
        ResourcePaths::Detail::UseRoot(m_Real);
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }
    std::string Root() const { return (m_Dir / "Resources").generic_u8string(); }
    fs::path Dir() const { return m_Dir; }
    StoryPanel& Panel() { return *m_Panel; }

    void Begin() {
        ImGuiIO& io = ImGui::GetIO();
        io.DeltaTime = 1.0f / 60;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
    }
    // Over what the box holds: lines with Enter between them, then Ctrl+Enter (one line: Enter).
    void Write(const std::function<void()>& frame, const char* window, ImGuiClick::Path box, std::initializer_list<const char*> lines,
               bool manyLines = true) {
        ASSERT_TRUE(ImGuiClick::Click(frame, window, box));
        const auto press = [&](ImGuiKey key, bool ctrl) {
            ImGuiIO& io = ImGui::GetIO();
            if (ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, true);
            io.AddKeyEvent(key, true);
            frame();
            io.AddKeyEvent(key, false);
            if (ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, false);
            frame();
        };
        press(ImGuiKey_A, true);
        bool first = true;
        for (const char* line : lines) {
            if (!first) press(ImGuiKey_Enter, false);
            first = false;
            ImGui::GetIO().AddInputCharactersUTF8(line);
            frame();
        }
        press(ImGuiKey_Enter, manyLines);
        frame();
    }

private:
    fs::path m_Dir;
    std::string m_Real;
    ImGuiContext* m_ImGui = nullptr;
    std::unique_ptr<StoryPanel> m_Panel;
};

TEST_F(TwoEndingsTest, AreMadeInTheFormsWithoutOpeningAFile) {
    // The map editor: the woman comes into the second room, and what she says becomes a question.
    std::string conversation;
    {
        MapViewerModel map(Root(), (Dir() / "mapview").generic_u8string());
        ASSERT_TRUE(map.Open("Room2"));
        ASSERT_TRUE(map.Do(MapEditor::Place(map.CurrentScene(), map.Catalog(), WOMAN, 3, 5))) << map.statusLine;
        LiveRules rules(Root());
        PersonWindow person;
        const auto frame = [&] {
            Begin();
            person.Draw(map, rules.Get().Get(), {});
            ImGui::EndFrame();
        };
        person.Open(WOMAN);
        frame();
        frame();
        Write(frame, "###person", {2000, "##lines"}, {"Somebody left a letter here. It isn't mine.", "What will you do with it?"});
        ASSERT_TRUE(ImGuiClick::Click(frame, "###person", {"Let the player choose..."}));
        conversation = person.TakeConversation();
        ASSERT_EQ(conversation, "woman") << map.statusLine;
    }

    // The Story panel: her answers and what comes of them.
    StoryPanel& panel = Panel();
    EditorContext context;
    context.root = Root();
    const std::function<void()> frame = [&] {
        Begin();
        ImGui::Begin("story view", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
        panel.Draw(context);
        ImGui::End();
        ImGui::Render();
    };
    const auto click = [&](const char* window, ImGuiClick::Path path) {
        const bool there = ImGuiClick::Click(frame, window, path);
        frame();
        return there;
    };
    const auto pick = [&](const char* window, ImGuiClick::Path list, ImGuiClick::Path option) {
        const bool there = ImGuiClick::Pick(frame, window, list, option);
        frame();
        return there;
    };
    ASSERT_TRUE(panel.OpenConversation(conversation)) << panel.Status();
    frame();
    frame();
    constexpr const char* TREE = "/tree details_";
    constexpr const char* IF = "dialogues.json: dialogue \"woman\": node \"ask\": choices[0].if";
    constexpr const char* THEN = "dialogues.json: dialogue \"woman\": node \"ask\": choices[0].then";
    Write(frame, TREE, {0, "##text"}, {"Burn it."}, false);
    Write(frame, TREE, {1, "##text"}, {"Not yet."}, false);
    ASSERT_TRUE(click(TREE, {0, IF, "+ condition"}));   // offered only if they have the letter
    ASSERT_TRUE(click("##Popup_", {"###has_item"})) << panel.Status();
    ASSERT_TRUE(pick(TREE, {0, IF, "/0", "##items"}, {"Letter"}));
    ASSERT_TRUE(click(TREE, {0, THEN, "+ effect"}));   // picking it takes the letter
    ASSERT_TRUE(click("##Popup_", {"###take_item"})) << panel.Status();
    ASSERT_TRUE(pick(TREE, {0, THEN, "/0", "##items"}, {"Letter"}));
    ASSERT_TRUE(click(TREE, {0, "remember this choice"}));
    EXPECT_EQ(panel.Status(), "Saved: the answer \"Burn it.\" is remembered (picked_burn_it).");
    ASSERT_TRUE(panel.Select("dialogue:woman#/nodes/yes"));
    frame();
    ASSERT_TRUE(ImGuiClick::Click(frame, TREE, {"##lines", "##shown"}));   // a click makes it a box
    Write(frame, TREE, {"##lines"}, {"She opens the door of the stove for you. It doesn't take long."});
    ASSERT_TRUE(panel.Select("dialogue:woman#/nodes/no"));
    frame();
    ASSERT_TRUE(ImGuiClick::Click(frame, TREE, {"##lines", "##shown"}));
    Write(frame, TREE, {"##lines"}, {"Take your time."});

    // The endings: the old man asks about the letter, or is given it.
    ASSERT_TRUE(panel.OpenEndings());
    frame();
    frame();
    struct Ending {
        const char *title, *first, *second, *only, *which;
    };
    for (const Ending& e : {Ending{"Delivered", "He reads it twice, and then he reads it to you.", "It was for him. It was only late.", "has an item", "Letter"},
                            Ending{"Ashes", "\"You didn't see a letter, did you?\" says the old man.", "You say no. He goes on waiting for it.",
                                   "picked a remembered choice", "picked_burn_it"}}) {
        SCOPED_TRACE(e.title);
        Write(frame, "/endings_", {"+ new ending..."}, {e.title}, false);
        Write(frame, "/ending_", {"pages", 0, "##lines"}, {e.first, e.second});
        ASSERT_TRUE(pick("/ending_", {"##when"}, {"talks to somebody"}));
        ASSERT_TRUE(pick("/ending_", {"##which"}, {std::to_string(OLD_MAN).c_str(), "###person"}));
        ASSERT_TRUE(pick("/ending_", {"##only"}, {e.only}));
        if (std::string(e.which) == "Letter") ASSERT_TRUE(pick("/ending_", {"##only which"}, {"Letter"}));
        else ASSERT_TRUE(pick("/ending_", {"##only which"}, {e.which, "###flag"}));
        ASSERT_TRUE(click("/ending_", {"Add"}));
        EXPECT_EQ(panel.EndingPlaces().size(), 1u) << panel.Status();
    }

    // What came out is the game in tests/play/endings.
    const auto made = FilesOf(Dir() / "Resources"), kept = FilesOf(KEPT);
    const bool same = made == kept;
    if (!same) {   // to look at, or to keep
        fs::remove_all("two_endings_made");
        for (const char* folder : {"data", "maps"}) {
            fs::create_directories(fs::path("two_endings_made") / folder);
            fs::copy(Dir() / "Resources" / folder, fs::path("two_endings_made") / folder, fs::copy_options::recursive);
        }
    }
    EXPECT_TRUE(same) << "the forms made another game than " << KEPT.generic_u8string() << ": it is in "
                      << fs::absolute("two_endings_made").generic_u8string();
    for (const auto& [name, text] : made) EXPECT_EQ(kept.count(name) ? kept.at(name) : "(no such file)", text) << name;
}

}  // namespace
