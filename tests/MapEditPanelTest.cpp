// The map editor's panel driven by its keys, without a window: a rectangle
// selected, copied, pasted and undone; moved with the arrows and deleted; the
// tools' keys; a palette entry dropped on a cell.
#include "ImGuiClick.hpp"
#include "MapEditPanel.hpp"
#include "MapFixture.hpp"
#include "PersonWindow.hpp"

#include <gtest/gtest.h>
#include <imgui.h>

#include <iterator>

namespace {

class MapEditPanelTest : public ::testing::Test {
protected:
    void SetUp() override {
        f.Data("tiles.json", R"({"tiles": [{"id": 0, "texture": "Grass1.png"}, {"id": 2, "texture": "Grass1.png"}]})");
        f.Map("R", "0,0,0,0,0,0\n0,0,0,0,0,0\n0,0,0,0,0,0\n", "7,300,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1\n");
        m_ImGui = ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(1280, 720);
        io.IniFilename = nullptr;
        unsigned char* pixels = nullptr;
        int w = 0, h = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
        model.Open("R");
        before = Csv();
    }
    void TearDown() override { ImGui::DestroyContext(m_ImGui); }

    std::string Csv() const {
        std::ifstream in(std::filesystem::u8path(f.Root() + "/maps/R_props.csv"), std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    }
    // One frame in which the panel reads the keys, as the studio's does.
    void Frame() {
        ImGui::GetIO().DeltaTime = 1.0f / 60;
        ImGui::NewFrame();
        ImGui::Begin("map");
        changed |= panel.Keys(model);
        ImGui::End();
        ImGui::Render();
    }
    void Press(ImGuiKey key, bool ctrl = false) {
        ImGuiIO& io = ImGui::GetIO();
        if (ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, true);
        io.AddKeyEvent(key, true);
        Frame();
        io.AddKeyEvent(key, false);
        if (ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, false);
        Frame();
    }
    const MapLayer& Props() const { return model.CurrentScene().props; }

    Fixture f;
    MapViewerModel model{f.Root(), f.Root() + "/mapview"};
    MapEditPanel panel;
    std::string before;
    bool changed = false;

private:
    ImGuiContext* m_ImGui = nullptr;
};

}  // namespace

TEST_F(MapEditPanelTest, SelectCopyPasteAndUndoLeaveTheFileAsItWas) {
    panel.SelectRect(model, {0, 0}, {1, 0});   // the box and the card
    EXPECT_EQ(panel.SelectedCells(), (std::vector<glm::ivec2>{{0, 0}, {1, 0}}));
    Press(ImGuiKey_C, true);
    EXPECT_EQ(panel.Clipboard().cells.size(), 2u);
    Press(ImGuiKey_V, true);
    ASSERT_TRUE(panel.Pasting());
    EXPECT_FALSE(panel.Press(model, {5, 1}));   // it doesn't fit: nothing is written
    EXPECT_EQ(Csv(), before);
    EXPECT_TRUE(panel.Press(model, {3, 1}));    // into an empty part of the room
    EXPECT_EQ(Props()[1], (std::vector<int>{-1, -1, -1, 7, 300, -1}));
    EXPECT_NE(Csv(), before);
    Press(ImGuiKey_Z, true);
    EXPECT_EQ(Csv(), before);
    Press(ImGuiKey_Escape);
    EXPECT_FALSE(panel.Pasting());
}

TEST_F(MapEditPanelTest, ArrowsMoveTheGroupAndDeleteTakesItAway) {
    panel.SelectRect(model, {0, 0}, {5, 2});
    ASSERT_EQ(panel.Group().size(), 2u);
    Press(ImGuiKey_RightArrow);
    EXPECT_EQ(Props()[0], (std::vector<int>{-1, 7, 300, -1, -1, -1}));
    EXPECT_EQ(panel.Group(), (std::vector<glm::ivec2>{{1, 0}, {2, 0}}));   // the selection went with them
    Press(ImGuiKey_DownArrow);
    EXPECT_EQ(Props()[1], (std::vector<int>{-1, 7, 300, -1, -1, -1}));
    Press(ImGuiKey_Delete);
    EXPECT_EQ(Props()[1], (std::vector<int>(6, -1)));
    EXPECT_TRUE(panel.SelectedCells().empty());
    for (int i = 0; i < 3; ++i) Press(ImGuiKey_Z, true);   // three steps, one each
    EXPECT_EQ(Csv(), before);
    EXPECT_FALSE(model.CanUndo());
}

TEST_F(MapEditPanelTest, EveryToolHasItsKey) {
    using Tool = MapEditPanel::Tool;
    const std::pair<ImGuiKey, Tool> keys[] = {{ImGuiKey_G, Tool::GROUND}, {ImGuiKey_W, Tool::WALLS}, {ImGuiKey_D, Tool::WARP},
                                              {ImGuiKey_P, Tool::PLACE}, {ImGuiKey_S, Tool::SELECT}};
    for (const auto& [key, tool] : keys) {
        Press(key);
        EXPECT_EQ(panel.CurrentTool(), tool) << ImGui::GetKeyName(key);
    }
    Press(ImGuiKey_W);
    Press(ImGuiKey_Escape);   // puts everything away
    EXPECT_EQ(panel.CurrentTool(), Tool::SELECT);
}

TEST_F(MapEditPanelTest, APaletteEntryDroppedOnACellIsPlacedAndHeld) {
    EXPECT_TRUE(panel.Drop(model, 7, false, {5, 2}));
    EXPECT_EQ(Props()[2][5], 7);
    EXPECT_EQ(panel.CurrentTool(), MapEditPanel::Tool::PLACE);
    EXPECT_EQ(panel.Prop(), 7);
    EXPECT_FALSE(panel.Drop(model, 7, false, {0, 0}));   // the box is there: refused, and the status says why
    EXPECT_NE(model.statusLine.find("0,0 holds 7"), std::string::npos) << model.statusLine;
    EXPECT_TRUE(panel.Drop(model, 2, true, {4, 2}));     // a ground tile paints its cell
    EXPECT_EQ(model.CurrentScene().ground[2][4], 2);
    EXPECT_EQ(panel.CurrentTool(), MapEditPanel::Tool::GROUND);
}

TEST_F(MapEditPanelTest, TheZonesToolDrawsMovesAndDeletesAZoneAsUndoSteps) {
    const std::string file = f.Root() + "/data/zones.json";
    auto text = [&] {
        std::ifstream in(std::filesystem::u8path(file), std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    ASSERT_FALSE(std::filesystem::exists(std::filesystem::u8path(file)));   // the game's first zone
    panel.SetTool(MapEditPanel::Tool::ZONE);
    panel.at = {1.5f, 0.5f};
    EXPECT_FALSE(panel.Press(model, {1, 0}));
    panel.Drag({3, 1});
    EXPECT_TRUE(panel.Release(model));
    EXPECT_EQ(panel.SelectedZone(), "zone");
    EXPECT_NE(text().find(R"({ "id": "zone", "map": "R", "x": 1, "y": 0, "w": 3, "h": 2 })"), std::string::npos) << text();
    EXPECT_NE(model.statusLine.find("type its name"), std::string::npos) << model.statusLine;
    ASSERT_EQ(model.CurrentScene().zones.size(), 1u);
    // Its right edge (x 4) dragged a cell further.
    panel.at = {4.1f, 1.0f};
    EXPECT_FALSE(panel.Press(model, {4, 1}));
    panel.at = {5.0f, 1.0f};
    panel.Drag({5, 1});
    EXPECT_TRUE(panel.Release(model));
    EXPECT_EQ(model.CurrentScene().zones.at(0).w, 4);
    // The arrow moves it a cell; past the map's edge it is refused.
    Press(ImGuiKey_RightArrow);
    EXPECT_EQ(model.CurrentScene().zones.at(0).x, 2);
    Press(ImGuiKey_RightArrow);
    EXPECT_EQ(model.CurrentScene().zones.at(0).x, 2);
    EXPECT_NE(model.statusLine.find("reach outside R"), std::string::npos) << model.statusLine;
    // Renamed, then deleted.
    EXPECT_TRUE(model.RenameZone("zone", "corner"));
    EXPECT_NE(text().find("\"corner\""), std::string::npos);
    panel.SelectZone("corner");
    Press(ImGuiKey_Delete);
    EXPECT_TRUE(model.CurrentScene().zones.empty());
    EXPECT_EQ(panel.SelectedZone(), "");
    // Each was one step: undone, the file goes back to what it was, and then away.
    for (int i = 0; i < 4; ++i) Press(ImGuiKey_Z, true);
    EXPECT_NE(text().find(R"({ "id": "zone", "map": "R", "x": 1, "y": 0, "w": 3, "h": 2 })"), std::string::npos) << text();
    Press(ImGuiKey_Z, true);
    EXPECT_FALSE(std::filesystem::exists(std::filesystem::u8path(file)));
    EXPECT_EQ(Csv(), before);   // the map's own files were never touched
}

// The person window opens for an entry with values of the wrong type, so they can be put right in it.
TEST_F(MapEditPanelTest, ThePersonWindowShowsAnEntryWithValuesOfTheWrongType) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "name": 1, "texture": 2, "facing": 3, "movement": 4, "sightRange": "x",
                                      "visibleIf": 5, "then": 6, "dialogue": [7], "looks": [8]}]})");
    MapViewerModel broken(f.Root(), f.Root() + "/mapview");
    broken.Open("R");
    const Rules rules;
    PersonWindow window;
    window.Open(103);
    for (int i = 0; i < 2; ++i) {
        ImGui::GetIO().DeltaTime = 1.0f / 60;
        ImGui::NewFrame();
        ASSERT_NO_THROW(window.Draw(broken, rules, {}));
        ImGui::EndFrame();
    }
    EXPECT_EQ(window.Shown(), 103);
}

// "Let the player choose..." makes the conversation and asks for it to be opened; for somebody who has one, "open it" does.
TEST_F(MapEditPanelTest, ThePersonWindowMakesAFirstConversation) {
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "name": "Old man", "texture": "Chief", "dialogue": [{"lines": ["Tea?"]}]}]})");
    MapViewerModel m(f.Root(), f.Root() + "/mapview");
    m.Open("R");
    const Rules rules;
    PersonWindow window;
    auto frame = [&] {
        ImGui::GetIO().DeltaTime = 1.0f / 60;
        ImGui::NewFrame();
        window.Draw(m, rules, {});
        ImGui::EndFrame();
    };
    window.Open(103);
    frame();
    frame();
    ASSERT_TRUE(ImGuiClick::Click(frame, "###person", {"Let the player choose..."}));
    EXPECT_EQ(m.NpcEntry(103)["dialogue"], "old_man") << m.statusLine;
    EXPECT_EQ(window.Shown(), 0);   // out of the conversation's way
    EXPECT_EQ(window.TakeConversation(), "old_man");
    EXPECT_EQ(window.TakeConversation(), "");   // once

    window.Open(103);
    frame();
    frame();
    ASSERT_TRUE(ImGuiClick::Click(frame, "###person", {"open it"}));
    EXPECT_EQ(window.TakeConversation(), "old_man");
}

// Game > Title and menu...: Enter saves what was typed as one step, Esc saves nothing.
TEST_F(MapEditPanelTest, TheTitleFormSavesOnEnterAndClosesOnEsc) {
    const std::string game = R"({ "title": "Two", "saves": "two-1a2b", "start": { "map": "R", "x": 2, "y": 2 } })";
    f.Data("game.json", game);
    MapViewerModel m{f.Root(), f.Root() + "/mapview"};
    m.Open("R");
    ImGuiIO& io = ImGui::GetIO();
    auto frame = [&] {
        io.DeltaTime = 1.0f / 60;
        ImGui::NewFrame();
        ImGui::Begin("map");
        const bool saved = panel.DrawForms(m);
        ImGui::End();
        ImGui::Render();
        return saved;
    };
    auto press = [&](ImGuiKey key) {
        io.AddKeyEvent(key, true);
        bool saved = frame();
        io.AddKeyEvent(key, false);
        saved |= frame();
        return saved;
    };
    auto type = [&](const char* text) {   // over what is there: the box has the keyboard, all of it selected
        panel.OpenGame(m);
        for (int i = 0; i < 3; ++i) frame();
        io.AddInputCharactersUTF8(text);
        frame();
        frame();
    };
    type("Café");
    EXPECT_FALSE(press(ImGuiKey_Escape));
    EXPECT_FALSE(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup));
    EXPECT_FALSE(m.CanUndo());

    std::string longTitle = "Café";   // as long as it gets, and never cut in the middle of a letter
    for (int i = 0; i < 120; ++i) longTitle += "案";
    type(longTitle.c_str());
    EXPECT_TRUE(press(ImGuiKey_Enter)) << m.statusLine;
    EXPECT_FALSE(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup));
    EXPECT_EQ(m.Game().title, longTitle);
    ASSERT_EQ(m.History().size(), 1u);
    ASSERT_TRUE(m.Undo());
    EXPECT_EQ(m.Game().title, "Two");

    // Another program changed the menu while the form was open, and nobody has looked since: it stays.
    type("Three");
    f.Data("game.json", R"({ "title": "Two", "saves": "two-1a2b", "start": { "map": "R", "x": 2, "y": 2 }, "money": false })");
    EXPECT_TRUE(press(ImGuiKey_Enter)) << m.statusLine;
    EXPECT_EQ(m.Game().title, "Three");
    EXPECT_FALSE(m.Game().money);
    ASSERT_TRUE(m.Undo());

    type(" ");   // no title: Enter saves nothing and the form stays
    EXPECT_FALSE(press(ImGuiKey_Enter));
    EXPECT_TRUE(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup));
    EXPECT_FALSE(m.CanUndo());
}
