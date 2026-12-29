// The studio's shared context: where a place of the content is on the maps,
// so that a panel (the story view) can show it on the map.
#include "EditorContext.hpp"
#include "EditorShell.hpp"
#include "MapFixture.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

#include <map>

using Cells = std::vector<glm::ivec2>;

namespace {

std::optional<MapPlace> Place(const Fixture& f, const std::string& ref, const std::string& prefer, std::string& why) {
    return EditorContext::PlaceOf(f.Root(), *StoryRef::Parse(ref), prefer, why);
}

}  // namespace

TEST(EditorShellTest, RevealAnNpcGivesItsCells) {
    Fixture f;   // NPC 103 stands on T (0, 2)
    f.Map("X", "0,0,0\n0,0,0\n", "-1,990,-1\n103,-1,103\n");
    std::string why;
    auto place = Place(f, "npc:103", "", why);
    ASSERT_TRUE(place) << why;
    EXPECT_EQ(place->map, "T");   // the first map, by name
    EXPECT_EQ(place->cells, (Cells{{0, 2}}));
    place = Place(f, "npc:103#/then/0", "X", why);   // where the map shown has it
    ASSERT_TRUE(place) << why;
    EXPECT_EQ(place->map, "X");
    EXPECT_EQ(place->cells, (Cells{{0, 1}, {2, 1}}));
}

TEST(EditorShellTest, RevealAZoneGivesItsRectangle) {
    Fixture f;
    f.Data("zones.json", R"({"zones": [{"id": "corner", "map": "T", "x": 1, "y": 1, "w": 2, "h": 2}]})");
    f.Data("triggers.json", R"({"triggers": [
        {"id": "enter", "on": "ZoneEntered", "zone": "corner", "then": []},
        {"id": "look", "on": "PropExamined", "map": "T", "x": 1, "y": 0, "then": []},
        {"id": "arrive", "on": "MapEntered", "map": "X", "then": []},
        {"id": "later", "on": "FlagChanged", "flag": "x", "then": []}]})");
    std::string why;
    auto place = Place(f, "zone:corner", "", why);
    ASSERT_TRUE(place) << why;
    EXPECT_EQ(place->map, "T");
    EXPECT_EQ(place->cells, (Cells{{1, 1}, {2, 1}, {1, 2}, {2, 2}}));
    place = Place(f, "trigger:enter#/then", "", why);   // the zone its event names
    ASSERT_TRUE(place) << why;
    EXPECT_EQ(place->cells.size(), 4u);
    place = Place(f, "trigger:look", "", why);   // a cell
    ASSERT_TRUE(place) << why;
    EXPECT_EQ(place->cells, (Cells{{1, 0}}));
    place = Place(f, "trigger:arrive", "", why);   // a whole map
    ASSERT_TRUE(place) << why;
    EXPECT_EQ(place->map, "X");
    EXPECT_TRUE(place->cells.empty());
    EXPECT_FALSE(Place(f, "trigger:later", "", why));
    EXPECT_EQ(why, "trigger \"later\" doesn't wait for something in a place");
}

TEST(EditorShellTest, RevealAMapCellOrAConversation) {
    Fixture f;
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "dialogue": "chief_talk"},
                                      {"id": 104, "texture": "Chief", "dialogue": "nobody"}]})");
    std::string why;
    auto place = Place(f, "map:T#/2/3", "", why);
    ASSERT_TRUE(place) << why;
    EXPECT_EQ(place->map, "T");
    EXPECT_EQ(place->cells, (Cells{{3, 2}}));   // row 2, column 3
    place = Place(f, "map:X", "", why);
    ASSERT_TRUE(place) << why;
    EXPECT_TRUE(place->cells.empty());
    place = Place(f, "dialogue:chief_talk#/nodes/start", "", why);   // where the one who starts it stands
    ASSERT_TRUE(place) << why;
    EXPECT_EQ(place->map, "T");
    EXPECT_EQ(place->cells, (Cells{{0, 2}}));
    EXPECT_FALSE(Place(f, "dialogue:nobody", "", why));   // NPC 104 stands on no map
    EXPECT_EQ(why, "no one on a map starts the conversation \"nobody\"");
}

TEST(EditorShellTest, UnknownRefsAreRefused) {
    Fixture f;
    std::string why;
    EXPECT_FALSE(Place(f, "npc:104", "", why));
    EXPECT_EQ(why, "NPC 104 stands on no map");
    EXPECT_FALSE(Place(f, "zone:nope", "", why));
    EXPECT_EQ(why, "no zone \"nope\" in zones.json");
    EXPECT_FALSE(Place(f, "map:Nope#/0/0", "", why));
    EXPECT_EQ(why, "no map \"Nope\"");
    EXPECT_FALSE(Place(f, "situation:solved", "", why));
    EXPECT_EQ(why, "a situation has no place on a map");
    EXPECT_FALSE(EditorContext::MayHavePlace(*StoryRef::Parse("data:case.json#/proof/0")));
    EXPECT_TRUE(EditorContext::MayHavePlace(*StoryRef::Parse("npc:103")));
    EditorContext alone;   // the story view by itself: no map
    alone.root = f.Root();
    EXPECT_FALSE(alone.Reveal(*StoryRef::Parse("npc:103"), why));
    EXPECT_EQ(why, "there is no map in this window (the studio, --map-view, has one)");
}

// The shell drawn with ImGui and no window: what each place shows, and where the layout goes.
TEST(EditorShellTest, DrawsTheFrontTabOfEachPlaceAndKeepsTheLayout) {
    Fixture f;
    ImGuiContext* imgui = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.DisplaySize = ImVec2(1280, 720);
    io.IniFilename = nullptr;
    unsigned char* pixels = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    const std::string ini = f.Root() + "/mapview/studio.ini";
    std::map<std::string, int> drawn;
    {
        EditorShell shell;
        shell.KeepLayoutIn(ini);
        using Dock = EditorPanel::Dock;
        for (const auto& [title, home] : std::vector<std::pair<std::string, Dock>>{
                 {"Map", Dock::CENTRE}, {"Story", Dock::CENTRE}, {"Palette", Dock::LEFT},
                 {"Problems", Dock::BOTTOM}, {"History", Dock::BOTTOM}})
            shell.Add(std::make_unique<FunctionPanel>(title, home, [&drawn, t = title](EditorContext&) { ++drawn[t]; }));
        EditorContext context;
        auto frame = [&] {
            io.DeltaTime = 1.0f / 60;
            ImGui::NewFrame();
            shell.Draw(context, "status");
            ImGui::Render();
        };
        for (int i = 0; i < 3; ++i) frame();   // the layout settles
        drawn.clear();
        frame();
        EXPECT_EQ(drawn, (std::map<std::string, int>{{"Map", 1}, {"Palette", 1}, {"Problems", 1}}));
        EXPECT_EQ(shell.FocusedPanel(), "Map");

        shell.Focus("Story");   // as Reveal does with the map
        frame();
        frame();
        drawn.clear();
        frame();
        EXPECT_EQ(drawn, (std::map<std::string, int>{{"Story", 1}, {"Palette", 1}, {"Problems", 1}}));
        EXPECT_EQ(shell.FocusedPanel(), "Story");
        shell.Find("Palette")->open = false;   // closed from its tab or the View menu
        drawn.clear();
        frame();
        EXPECT_EQ(drawn.count("Palette"), 0u);
    }
    std::ifstream in(std::filesystem::u8path(ini));
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("[Docking]"), std::string::npos) << text;
    EXPECT_NE(text.find("[Window][Story]"), std::string::npos);
    EXPECT_EQ(io.IniFilename, nullptr);   // let go of: the shell's string is gone
    ImGui::DestroyContext(imgui);
}

TEST(EditorShellTest, RemembersSmallThingsInTheLayoutFile) {
    Fixture f;
    const std::string ini = f.Root() + "/mapview/studio.ini";
    for (int run = 0; run < 2; ++run) {   // the studio opened twice
        ImGuiContext* imgui = ImGui::CreateContext();
        {
            EditorShell shell;
            shell.KeepLayoutIn(ini);
            ImGui::LoadIniSettingsFromDisk(ini.c_str());   // as the first frame does
            if (run == 0) {
                EXPECT_EQ(shell.Remembered("guide"), "");
                shell.Remember("guide", "seen");   // the first-run guide was dismissed
            } else {
                EXPECT_EQ(shell.Remembered("guide"), "seen");
            }
        }   // the shell writes the file as it closes
        ImGui::DestroyContext(imgui);
    }
    std::ifstream in(std::filesystem::u8path(ini));
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("[Studio][Settings]\nguide=seen\n"), std::string::npos) << text;

    ImGuiContext* imgui = ImGui::CreateContext();
    {
        EditorShell shell;   // a screenshot: no file, so it remembers only while it is open
        shell.KeepLayoutIn("");
        EXPECT_EQ(shell.Remembered("guide"), "");
        shell.Remember("guide", "seen");
        EXPECT_EQ(shell.Remembered("guide"), "seen");
    }
    ImGui::DestroyContext(imgui);
}

TEST(EditorShellTest, RevealGoesOnWithoutValuesOfTheWrongType) {
    Fixture f;   // NPC 103 stands on T (0, 2)
    f.Data("zones.json", R"({"zones": [{"id": "corner", "map": 5, "x": "x", "y": 1}]})");
    f.Data("npcs.json", R"({"npcs": [{"id": "x", "dialogue": "talk"}, {"id": 103, "texture": "Chief", "dialogue": "talk"}]})");
    std::string why;
    EXPECT_FALSE(Place(f, "zone:corner", "", why));
    EXPECT_EQ(why, "the zone \"corner\" has no map");
    const auto place = Place(f, "dialogue:talk", "", why);
    ASSERT_TRUE(place) << why;
    EXPECT_EQ(place->cells, (Cells{{0, 2}}));
}

// A menu item with a reason not to is grey: a click does nothing. Without one it acts.
TEST(EditorShellTest, AMenuItemWithAReasonNotToIsGrey) {
    ImGuiContext* imgui = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1280, 720);
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    unsigned char* pixels = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    {
        EditorShell shell;
        EditorContext context;
        std::string why = "not now";
        int chosen = 0, asked = 0;   // it is asked while its menu is open
        shell.AddItem("Game", "Title and menu...", [&] { ++chosen; }, [&] {
            ++asked;
            return why;
        });
        auto frame = [&] {
            io.DeltaTime = 1.0f / 60;
            ImGui::NewFrame();
            shell.Draw(context, "");
            ImGui::EndFrame();
        };
        auto click = [&](ImVec2 at) {
            io.AddMousePosEvent(at.x, at.y);
            frame();
            io.AddMouseButtonEvent(0, true);
            frame();
            io.AddMouseButtonEvent(0, false);
            for (int i = 0; i < 3; ++i) frame();
        };
        auto openMenu = [&] {
            const ImVec2 inBar(ImGui::CalcTextSize("View").x + 3 * ImGui::GetStyle().ItemSpacing.x + 6, 8);   // Game, after View
            asked = 0;
            click(inBar);
            return asked > 0;
        };
        const ImVec2 item(70, ImGui::GetStyle().WindowPadding.y + 30);
        for (int i = 0; i < 3; ++i) frame();
        ASSERT_TRUE(openMenu());
        click(item);
        EXPECT_EQ(chosen, 0);
        why.clear();
        click(item);   // still open: a click on a grey item closes nothing
        EXPECT_EQ(chosen, 1);
    }
    ImGui::DestroyContext(imgui);
}
