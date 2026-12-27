// MapPreview::Build: a map turned into sprites, markers and diagnostics,
// without a window. A small fixture map, then every real map.
#include "MapPreview.hpp"
#include "ContentTools.hpp"
#include "MapFixture.hpp"
#include "GameConfig.hpp"
#include "MapGrid.hpp"
#include "PngIO.hpp"
#include "ResourcePaths.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>

namespace fs = std::filesystem;

namespace {

const Sprite* FindSprite(const Scene& s, int id) {
    for (const auto& sprite : s.sprites)
        if (sprite.id == id && sprite.kind != EntryKind::TILE) return &sprite;
    return nullptr;
}

std::vector<std::string> Texts(const Scene& s, bool errors) {
    std::vector<std::string> out;
    for (const auto& d : s.diagnostics)
        if (d.error == errors) out.push_back(d.text);
    return out;
}

bool HasMarker(const Scene& s, Marker::Kind kind, int x, int y) {
    return std::any_of(s.markers.begin(), s.markers.end(),
                       [&](const Marker& m) { return m.kind == kind && m.x == x && m.y == y; });
}

std::vector<Diagnostic> Errors(const Scene& s) {
    std::vector<Diagnostic> out;
    for (const auto& d : s.diagnostics)
        if (d.error) out.push_back(d);
    return out;
}

std::string Join(const std::vector<std::string>& v) {
    std::string out;
    for (const auto& s : v) out += s + "\n";
    return out;
}

}  // namespace

TEST(MapPreviewTest, SpriteRectsMatchLayout) {
    Fixture f;
    const Scene s = f.Build("T");
    EXPECT_EQ(s.map, "T");
    EXPECT_EQ(s.w, 4);
    EXPECT_EQ(s.h, 3);
    int tiles = 0;
    for (const auto& sprite : s.sprites) tiles += sprite.kind == EntryKind::TILE;
    EXPECT_EQ(tiles, 12);
    const Sprite* box = FindSprite(s, 7);
    ASSERT_NE(box, nullptr);
    const WorldRect want = MapLayout::Place(*f.catalog.Find(7, false), 1, 0, 16, 16);
    EXPECT_FLOAT_EQ(box->rect.cx, want.cx);
    EXPECT_FLOAT_EQ(box->rect.cy, want.cy);
    EXPECT_FLOAT_EQ(box->rect.w, 64.0f);
    EXPECT_FALSE(box->dynamicZ);
    EXPECT_FLOAT_EQ(box->baseZ, 0.4f);
    const Sprite* card = FindSprite(s, 300);
    ASSERT_NE(card, nullptr);
    EXPECT_FLOAT_EQ(card->rect.w, 48.0f);   // items at scale 3
    // Each sprite's image is recorded beside it.
    ASSERT_EQ(s.spriteImage.size(), s.sprites.size());
    EXPECT_EQ(s.spriteImage[box - s.sprites.data()], f.Root() + "/props/Box.png");
    EXPECT_EQ(s.idCounts.at(7), 1);
}

TEST(MapPreviewTest, UnknownIdIsAnErrorWithLineAndField) {
    Fixture f;
    const Scene s = f.Build("T");
    const auto it = std::find_if(s.diagnostics.begin(), s.diagnostics.end(),
                                 [](const Diagnostic& d) { return d.text.find("5620") != std::string::npos; });
    ASSERT_NE(it, s.diagnostics.end()) << Join(Texts(s, true));
    EXPECT_TRUE(it->error);
    EXPECT_EQ(it->text, "unknown id 5620 at T (x 1, y 1) = line 2, field 2");
    EXPECT_EQ(it->file, f.PropsCsv("T"));
    EXPECT_EQ(it->line, 2);
    EXPECT_EQ(it->col, MapGrid::CellColumn(f.PropsCsv("T"), 1, 1));
    EXPECT_EQ(it->col, 5);
    EXPECT_TRUE(HasMarker(s, Marker::UNKNOWN_ID, 1, 1));
}

TEST(MapPreviewTest, BrokenCellsAreReportedAndTheRestDraws) {
    Fixture f;
    // Mid-edit: a half-typed id, a trailing comma, blank lines at the end.
    f.Map("B", "0,0,0\n0,0,0\n", "-1,5a,7,\n-1,-1,-1\n\n\n");
    const Scene s = f.Build("B");
    const auto errors = Texts(s, true);
    ASSERT_EQ(errors.size(), 1u) << Join(errors);
    EXPECT_EQ(errors[0], "not a number: \"5a\" at B (x 1, y 0) = line 1, field 2");
    EXPECT_NE(FindSprite(s, 7), nullptr);
    EXPECT_EQ(s.w, 3);
    EXPECT_EQ(s.h, 2);
}

TEST(MapPreviewTest, LayerSizeMismatchIsAnErrorAndStillDraws) {
    Fixture f;
    f.Map("L", "0,0,0,0\n0,0,0,0\n0,0,0,0\n", "-1,7,-1,-1\n-1,-1,-1,-1\n");
    const Scene s = f.Build("L");
    const auto errors = Texts(s, true);
    ASSERT_EQ(errors.size(), 1u) << Join(errors);
    EXPECT_EQ(errors[0], "1 row is missing: this layer has 2 rows, the ground layer has 3");
    const auto& d = *std::find_if(s.diagnostics.begin(), s.diagnostics.end(), [](const Diagnostic& d) { return d.error; });
    EXPECT_EQ(d.file, f.PropsCsv("L"));
    EXPECT_EQ(d.line, 2);   // its last row
    EXPECT_NE(FindSprite(s, 7), nullptr);
    EXPECT_EQ(s.h, 3);
}

TEST(MapPreviewTest, MissingMapFileIsAnError) {
    Fixture f;
    const Scene s = f.Build("Nowhere");
    ASSERT_FALSE(Texts(s, true).empty());
    EXPECT_NE(Texts(s, true)[0].find("can't open"), std::string::npos);
}

TEST(MapPreviewTest, VisibleIfGetsAMarker) {
    Fixture f;
    const Scene s = f.Build("T");
    EXPECT_TRUE(HasMarker(s, Marker::NPC_COND, 0, 2));
    const Sprite* chief = FindSprite(s, 103);
    ASSERT_NE(chief, nullptr);
    EXPECT_EQ(chief->kind, EntryKind::NPC);
    EXPECT_TRUE(chief->dynamicZ);
    EXPECT_EQ(s.spriteImage[chief - s.sprites.data()], f.Root() + "/npcs/Chief_Down.png");
}

TEST(MapPreviewTest, VisibleFalseDrawsNothingButMarks) {
    Fixture f;
    f.Map("H", "0,0\n", "104,-1\n");
    const Scene s = f.Build("H");
    EXPECT_EQ(FindSprite(s, 104), nullptr);
    EXPECT_TRUE(HasMarker(s, Marker::NPC_HIDDEN, 0, 0));
    EXPECT_TRUE(Texts(s, true).empty()) << Join(Texts(s, true));
}

TEST(MapPreviewTest, MissingNpcSpriteUsesGrantSizeAndErrors) {
    Fixture f;
    f.Map("G", "0,0\n", "105,-1\n");
    const Scene s = f.Build("G");
    const Sprite* npc = FindSprite(s, 105);
    ASSERT_NE(npc, nullptr);
    EXPECT_EQ(s.spriteImage[npc - s.sprites.data()], f.Root() + "/npcs/Grant_Down.png");
    EXPECT_FLOAT_EQ(npc->rect.h, 24 * GameConfig::SCALE);
    const auto errors = Texts(s, true);
    ASSERT_EQ(errors.size(), 1u) << Join(errors);
    EXPECT_EQ(errors[0], "NPC 105: no sprite for texture \"Foo\" (the game draws Grant)");
    const auto& d = *std::find_if(s.diagnostics.begin(), s.diagnostics.end(), [](const Diagnostic& d) { return d.error; });
    EXPECT_EQ(d.file, f.Root() + "/data/npcs.json");   // points at the NPC's entry
}

TEST(MapPreviewTest, ImagesTheGameCantDrawAreErrors) {
    Fixture f;
    f.images.problems[f.Root() + "/props/Box.png"] = "grayscale PNG: the game can't draw it (save it as RGB or RGBA)";
    const Scene s = f.Build("T");
    const auto errors = Texts(s, true);
    const auto it = std::find_if(errors.begin(), errors.end(),
                                 [](const std::string& e) { return e.find("grayscale") != std::string::npos; });
    ASSERT_NE(it, errors.end()) << Join(errors);
    EXPECT_EQ(*it, "grayscale PNG: the game can't draw it (save it as RGB or RGBA); used by props.json prop 7 textures[0]");
}

TEST(MapPreviewTest, WallsDoorsAndSolidCellsAreMarked) {
    Fixture f;
    const Scene s = f.Build("T");
    EXPECT_TRUE(HasMarker(s, Marker::DOOR, 3, 0));
    EXPECT_TRUE(HasMarker(s, Marker::WALL, 3, 2));
    EXPECT_TRUE(HasMarker(s, Marker::SOLID, 3, 2));
    EXPECT_TRUE(HasMarker(s, Marker::SOLID, 1, 0));    // the solid box
    EXPECT_TRUE(HasMarker(s, Marker::SOLID, 2, 2));    // the item
    EXPECT_FALSE(HasMarker(s, Marker::SOLID, 0, 0));
    EXPECT_FALSE(HasMarker(s, Marker::SOLID, 0, 2));   // NPCs aren't static
}

TEST(MapPreviewTest, WarpChecks) {
    Fixture f;
    const Scene s = f.Build("T");
    const auto warnings = Texts(s, true);   // errors: no real map has one (the plan's notes)
    auto has = [&](const std::string& text) {
        return std::find(warnings.begin(), warnings.end(), text) != warnings.end();
    };
    EXPECT_TRUE(has("T 0 0 -> X 1 1: T 0 0 has no door (990) next to it, so the warp can never trigger")) << Join(warnings);
    EXPECT_TRUE(has("T 3 2 -> X 1 1: T 3 2 is not walkable (prop 999 WALL), so the warp can never trigger")) << Join(warnings);
    EXPECT_TRUE(has("X 2 0 -> T 3 2: it lands on a cell that is not walkable (prop 999 WALL)")) << Join(warnings);
    for (const auto& w : warnings) {
        EXPECT_EQ(w.find("T 2 0"), std::string::npos) << w;   // the good warp
        EXPECT_EQ(w.find("T 2 1"), std::string::npos) << w;   // the good landing
    }
    EXPECT_EQ(warnings.size(), 4u) << Join(warnings);   // these three and the unknown id: one per cause
    EXPECT_TRUE(HasMarker(s, Marker::WARP_FROM, 2, 0));
    EXPECT_TRUE(HasMarker(s, Marker::WARP_TO, 2, 1));
}

TEST(MapPreviewTest, TallPropWarns) {
    Fixture f;
    f.Map("V", "0,0\n", "8,-1\n");
    const Scene s = f.Build("V");
    const auto warnings = Texts(s, false);
    ASSERT_EQ(warnings.size(), 1u) << Join(warnings);
    EXPECT_EQ(warnings[0], "prop 8 (Tower.png): 400 world units from its centre to its edge, more than the 383 "
                           "the game keeps drawn off-screen; it pops in at the screen edge");
}

TEST(MapPreviewTest, DiagnosticFormat) {
    const Diagnostic inside{"C:/game/Resources/maps/T_props.csv", 2, 5, true, "unknown id 1"};
    EXPECT_EQ(inside.Format("C:/game"), "Resources/maps/T_props.csv:2:5: error: unknown id 1");
    EXPECT_EQ(inside.Format("C:/game/"), "Resources/maps/T_props.csv:2:5: error: unknown id 1");
    const Diagnostic outside{"D:\\other\\x.png", 1, 1, false, "w"};
    EXPECT_EQ(outside.Format("C:/game"), "D:/other/x.png:1:1: warning: w");
}

TEST(MapPreviewTest, RealMapsBuildWithoutErrors) {
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    ASSERT_TRUE(errors.empty()) << Join(errors);
    PngIO images;
    const auto warps = ContentTools::ReadWarps(ResourcePaths::Root(), nullptr);
    for (const auto& map : ContentTools::MapNames(ResourcePaths::Root())) {
        if (map.rfind("GENERATED_", 0) == 0) continue;
        const Scene s = MapPreview::Build(map, catalog, images, warps);
        EXPECT_TRUE(Texts(s, true).empty()) << map << ":\n" << Join(Texts(s, true));
        // The counts the PR records (warp checks and draw-order warnings on real data).
        std::map<std::string, int> kinds;
        for (const auto& w : Texts(s, false)) {
            const std::string kind = w.rfind("warp ", 0) == 0 ? w.substr(w.find("): ") + 3)
                                     : w.find("draw order") != std::string::npos ? "draw order"
                                                                                  : "tall prop";
            ++kinds[kind];
        }
        std::cout << "[ counts   ] " << map << ":";
        for (const auto& [k, n] : kinds) std::cout << " " << n << "x " << k << ";";
        std::cout << "\n";
    }
}

TEST(MapPreviewTest, LandingOnADoorIsFine) {
    // Warps into a building land the player on its door cell (990), and they
    // step off into the room: Resources/maps/PokeMart_props.csv line 10.
    Fixture f;
    f.Connections("X 0 0 -> T 3 0\n");
    for (const auto& w : Texts(f.Build("T"), true)) EXPECT_EQ(w.find("->"), std::string::npos) << w;
}

TEST(MapPreviewTest, WarpsOutOfGeneratedMapsAreNotChecked) {
    // The game sends the player back to where they entered a generated map
    // (App::HandleOverworldWarping), so connections.txt's landing isn't used.
    Fixture f;
    f.Connections("GENERATED_CAVE 4 2 -> T 3 2\n");
    for (const auto& w : Texts(f.Build("T"), true)) EXPECT_EQ(w.find("->"), std::string::npos) << w;
}

TEST(MapPreviewTest, AShortOrBlankRowIsReportedInItsOwnFileAndLine) {
    Fixture f;
    const std::string good = "-1,-1,-1\n-1,-1,-1\n-1,-1,-1\n";
    struct Case {
        std::string ground, props, file, text;
        int line;
    };
    const Case cases[] = {
        {"0,0,0\n\n0,0,0\n", good, "R_ground.csv", "this row has 0 cells, the others have 3", 2},
        {"0\n0,0,0\n0,0,0\n", good, "R_ground.csv", "this row has 1 cell, the others have 3", 1},   // the first row is the odd one
        {"0,0,0\n0,0,0\n0,0,0\n", "-1,-1,-1\n-1,-1,-1\n-1,-1\n", "R_props.csv", "this row has 2 cells, the others have 3", 3},
    };
    for (const auto& c : cases) {
        f.Map("R", c.ground, c.props);
        const Scene s = f.Build("R");
        std::vector<Diagnostic> errors;
        for (const auto& d : s.diagnostics)
            if (d.error) errors.push_back(d);
        ASSERT_EQ(errors.size(), 1u) << Join(Texts(s, true));
        EXPECT_EQ(errors[0].file, f.Root() + "/maps/" + c.file);
        EXPECT_EQ(errors[0].line, c.line);
        EXPECT_EQ(errors[0].text, c.text);
        EXPECT_EQ(errors[0].y, c.line - 1);   // the viewer can go to it
    }
}

TEST(MapPreviewTest, ACorruptNpcImageIsAnErrorNotAnotherSprite) {
    Fixture f;
    const std::string down = f.Root() + "/npcs/Foo_Down.png";
    f.images.corrupt = {down};
    f.images.sizes[f.Root() + "/npcs/Foo_Up.png"] = {16, 24};
    f.Map("C", "0,0\n", "105,-1\n");
    const Scene s = f.Build("C");
    const Sprite* npc = FindSprite(s, 105);
    ASSERT_NE(npc, nullptr);
    EXPECT_EQ(s.spriteImage[npc - s.sprites.data()], down);   // what the game loads, so it is drawn magenta
    const auto errors = Texts(s, true);
    ASSERT_EQ(errors.size(), 1u) << Join(errors);
    EXPECT_EQ(errors[0], "can't load " + down + "; used by npcs.json NPC 105 texture");
}

TEST(MapPreviewTest, AWarpToAMapThatDoesntExistIsReportedWhereItIsWritten) {
    Fixture f;
    f.Map("Office", "0,0\n", "-1,990\n");
    f.Map("StartTown", "0,0\n", "-1,990\n");
    f.Connections("// doors\n  Office 0 0 -> StartTwon 1 0\n");
    const Scene s = f.Build("Office");
    const auto errors = Errors(s);
    ASSERT_EQ(errors.size(), 1u) << Join(Texts(s, true));
    EXPECT_EQ(errors[0].text, "Office 0 0 -> StartTwon 1 0: there is no map \"StartTwon\"; did you mean \"StartTown\"?");
    EXPECT_EQ(errors[0].file, f.Root() + "/maps/connections.txt");
    EXPECT_EQ(errors[0].line, 2);
    EXPECT_EQ(errors[0].col, 17);   // at the name to fix
    EXPECT_EQ(errors[0].x, 0);      // the viewer goes to the warp's cell
    EXPECT_EQ(errors[0].y, 0);
}

TEST(MapPreviewTest, AWarpOutsideItsMapIsOneProblemOnBothMaps) {
    Fixture f;
    f.Map("Office", "0,0\n", "-1,990\n");
    f.Connections("Office 0 0 -> X 99 99\nX 0 0 -> Office 1 0\n");
    const std::string text = "Office 0 0 -> X 99 99: 99 99 is outside X, which is 3x2 cells (x 0-2, y 0-1)";
    EXPECT_EQ(Texts(f.Build("Office"), true), std::vector<std::string>{text});
    const Scene x = f.Build("X");
    ASSERT_EQ(Texts(x, true), std::vector<std::string>{text});
    EXPECT_EQ(Errors(x)[0].x, 2);   // the nearest cell X has
    EXPECT_EQ(Errors(x)[0].y, 1);

    f.Connections("Office 0 7 -> X 0 1\nX 0 0 -> Office 1 0\n");   // not also "not walkable" and "no door"
    EXPECT_EQ(Texts(f.Build("Office"), true),
              std::vector<std::string>{"Office 0 7 -> X 0 1: 0 7 is outside Office, which is 2x1 cells (x 0-1, y 0-0)"});
}

TEST(MapPreviewTest, AWarpThatStartsOnTheDoorSaysWhereToStand) {
    Fixture f;
    f.Connections("X 1 0 -> T 2 1\n");
    EXPECT_EQ(Texts(f.Build("X"), true),
              std::vector<std::string>{"X 1 0 -> T 2 1: X 1 0 is the door (990) itself; use the walkable cell in front of it, "
                                       "where the player stands: 0 0, 2 0 or 1 1"});
}

TEST(MapPreviewTest, BrokenWarpsAreMarkedBad) {
    Fixture f;
    const Scene s = f.Build("T");
    auto bad = [&](Marker::Kind kind, int x, int y) {
        for (const auto& m : s.markers)
            if (m.kind == kind && m.x == x && m.y == y) return m.bad;
        ADD_FAILURE() << "no marker at " << x << "," << y;
        return false;
    };
    EXPECT_TRUE(bad(Marker::WARP_FROM, 0, 0));
    EXPECT_FALSE(bad(Marker::WARP_FROM, 2, 0));
    EXPECT_TRUE(bad(Marker::WARP_FROM, 3, 2));
    EXPECT_FALSE(bad(Marker::WARP_TO, 2, 1));
    EXPECT_TRUE(bad(Marker::WARP_TO, 3, 2));
}

TEST(MapPreviewTest, MissingRowsDontCauseWarpErrors) {
    Fixture f;
    f.Map("Office", "0,0\n0,0\n0,0\n", "-1,-1\n");
    f.Connections("Office 0 1 -> X 0 1\nX 0 0 -> Office 0 2\n");
    const std::vector<std::string> one = {"2 rows are missing: this layer has 1 row, the ground layer has 3"};
    EXPECT_EQ(Texts(f.Build("Office"), true), one);
    EXPECT_TRUE(Texts(f.Build("X"), true).empty());
}

TEST(MapPreviewTest, MissingColumnsAreCounted) {
    Fixture f;
    f.Map("C", "0\n0\n", "-1,-1,-1\n-1,-1,-1\n");
    const Scene s = f.Build("C");
    ASSERT_EQ(Texts(s, true), std::vector<std::string>{"2 cells are missing in every row: this layer's rows have 1 cell, the props layer's have 3"});
    EXPECT_EQ(Errors(s)[0].file, f.Root() + "/maps/C_ground.csv");
}

TEST(MapPreviewTest, AnIdOfTheOtherLayerSaysSo) {
    Fixture f;
    f.Data("tiles.json", R"({"tiles": [{"id": 0, "texture": "Grass1.png"}, {"id": 19, "texture": "HouseFloor.png"}]})");
    f.Map("O", "0,300,7\n", "-1,-1,19\n");
    EXPECT_EQ(Texts(f.Build("O"), true),
              (std::vector<std::string>{
                  "300 is an item (Card); this is the ground layer. At O (x 1, y 0) = line 1, field 2",
                  "7 is a prop (Box.png); this is the ground layer. At O (x 2, y 0) = line 1, field 3",
                  "19 is a ground tile (HouseFloor.png); this is the props layer. At O (x 2, y 0) = line 1, field 3"}));
}

TEST(MapPreviewTest, AWarpThatMisspellsThisMapIsShownHere) {
    Fixture f;
    f.Map("Office", "0,0\n", "-1,990\n");
    f.Connections("X 0 0 -> Offise 0 0\n");
    const std::vector<std::string> one = {"X 0 0 -> Offise 0 0: there is no map \"Offise\"; did you mean \"Office\"?"};
    EXPECT_EQ(Texts(f.Build("Office"), true), one);
    EXPECT_EQ(Texts(f.Build("X"), true), one);
}

// At a moment of the story: an NPC whose visibleIf doesn't hold isn't drawn, and one with looks wears the first that holds.
TEST(MapPreviewTest, StateHidesNpcsWhoseConditionFails) {
    Fixture f;   // NPC 103 has visibleIf flag x
    f.Build("T");
    const auto warps = ContentTools::ReadWarps(f.Root(), nullptr);
    const Scene everyone = MapPreview::Build("T", f.catalog, f.images, warps);
    const Scene without = MapPreview::Build("T", f.catalog, f.images, warps, [](const nlohmann::json&) { return false; });
    const Scene with = MapPreview::Build("T", f.catalog, f.images, warps, [](const nlohmann::json&) { return true; });
    EXPECT_NE(FindSprite(everyone, 103), nullptr);
    EXPECT_EQ(FindSprite(without, 103), nullptr);
    EXPECT_NE(FindSprite(with, 103), nullptr);
    // Still where it stands, for the editor.
    EXPECT_EQ(MapGrid::CellAt(without.props, 0, 2, -1), 103);
}

TEST(MapPreviewTest, StatePicksTheLook) {
    Fixture f;
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "looks": [{"if": [{"flag": "y"}], "texture": "Grant"}]},
                                     {"id": 104, "texture": "Chief", "visible": false}, {"id": 105, "texture": "Foo"}]})");
    f.Build("T");
    const auto warps = ContentTools::ReadWarps(f.Root(), nullptr);
    auto imageOf103 = [&](const MapPreview::StoryHolds& holds) {
        const Scene s = MapPreview::Build("T", f.catalog, f.images, warps, holds);
        for (size_t i = 0; i < s.sprites.size(); ++i)
            if (s.sprites[i].id == 103) return std::filesystem::u8path(s.spriteImage[i]).filename().u8string();
        return std::string();
    };
    EXPECT_EQ(imageOf103({}), "Chief_Down.png");   // without a moment: the texture
    EXPECT_EQ(imageOf103([](const nlohmann::json& c) { return c.dump().find("\"y\"") != std::string::npos; }), "Grant_Down.png");
    EXPECT_EQ(imageOf103([](const nlohmann::json&) { return false; }), "Chief_Down.png");
}

namespace {

// The text of the SIGHT marker of whoever stands at x,y; "" if they have none.
std::string Sees(const Scene& s, int x, int y) {
    for (const auto& m : s.markers)
        if (m.kind == Marker::SIGHT && m.x == x && m.y == y) return m.text;
    return "";
}

// A watcher (110, looks right over 4 cells), one who always stands there (111) and one who can be away (103).
void Watchers(Fixture& f) {
    f.Data("tiles.json", R"({"tiles": [{"id": 0, "texture": "Grass1.png", "walkable": true},
                                       {"id": 1, "texture": "Grass1.png", "walkable": false}]})");
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "visibleIf": [{"flag": "x"}]},
        {"id": 110, "texture": "Chief", "sightRange": 4, "sightDirection": "Right"},
        {"id": 111, "texture": "Chief"},
        {"id": 112, "texture": "Chief", "sightRange": 2, "sightDirection": "right"}]})");
}

}  // namespace

TEST(MapPreviewTest, SightStopsAtACellThatNeverOpens) {
    Fixture f;
    Watchers(f);
    f.Map("S", "0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n0,0,1,0,0\n0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n",
          "110,-1,-1,999,-1\n"     // a wall
          "110,-1,111,-1,-1\n"     // somebody who always stands there
          "110,300,103,-1,-1\n"    // an item and somebody who can be away: both can go
          "110,-1,-1,-1,-1\n"      // a solid tile
          "-1,-1,-1,110,-1\n"      // the edge of the map
          "110,999,-1,-1,-1\n"     // nothing at all
          "112,-1,-1,-1,-1\n");    // any letters, as in the game
    const Scene s = f.Build("S");
    EXPECT_EQ(Sees(s, 0, 0), "Right 2");
    EXPECT_EQ(Sees(s, 0, 1), "Right 1");
    EXPECT_EQ(Sees(s, 0, 2), "Right 4");
    EXPECT_EQ(Sees(s, 0, 3), "Right 1");
    EXPECT_EQ(Sees(s, 3, 4), "Right 1");
    EXPECT_EQ(Sees(s, 0, 5), "Right 0");
    EXPECT_EQ(Sees(s, 0, 6), "right 2");
}

TEST(MapPreviewTest, AWallPutIntoASightLineRedrawsIt) {
    Fixture f;
    Watchers(f);
    const std::string ground = "0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n";
    const std::string rest = "-1,-1,-1,-1,-1,-1,-1,-1\n";
    f.Map("S", ground, rest + "110,-1,-1,-1,-1,-1,-1,-1\n" + rest + rest + rest);
    const Scene open = f.Build("S");
    f.Map("S", ground, rest + "110,-1,999,-1,-1,-1,-1,-1\n" + rest + rest + rest);
    const Scene walled = f.Build("S");
    EXPECT_EQ(Sees(open, 0, 1), "Right 4");
    EXPECT_EQ(Sees(walled, 0, 1), "Right 1");

    RenderOptions o;
    o.legend = false;
    o.grid = false;
    // The middle of a cell beyond the wall: tinted before, as the floor around it afterwards.
    const auto pixel = [&](const Rgba& img, const Scene& s, int x, int y) {
        const glm::ivec2 at = MapPreview::CellToPixel(s, o, x, y);
        return img.px[static_cast<size_t>(at.y + 8) * img.w + at.x + 8];
    };
    const Rgba before = MapPreview::Render(open, f.catalog, f.images, {}, o);
    const Rgba after = MapPreview::Render(walled, f.catalog, f.images, {}, o);
    EXPECT_NE(pixel(before, open, 3, 1), pixel(before, open, 3, 2));
    EXPECT_EQ(pixel(after, walled, 3, 1), pixel(after, walled, 3, 2));
    const auto part = MapPreview::ChangedPart(open, walled, o);
    ASSERT_TRUE(part.has_value());
    Rgba picture = before;
    MapPreview::RenderPart(picture, *part, walled, f.images, {}, o);
    EXPECT_EQ(picture.px, after.px);
}

TEST(MapPreviewTest, TheMazeWatcherDoesntSeeThroughItsWall) {
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    ASSERT_TRUE(errors.empty());
    PngIO images;
    const Scene s = MapPreview::Build("maze", catalog, images, ContentTools::ReadWarps(ResourcePaths::Root(), nullptr));
    std::vector<std::string> sees;
    for (const auto& m : s.markers)
        if (m.kind == Marker::SIGHT && MapGrid::CellAt(s.props, m.x, m.y, -1) == 133) sees.push_back(m.text.substr(m.text.find(' ') + 1));
    EXPECT_EQ(sees, std::vector<std::string>{"2"});
}

TEST(MapPreviewTest, AnEmptySightDirectionIsDownAsInTheGame) {
    Fixture f;
    f.Data("npcs.json", R"({"npcs": [{"id": 110, "texture": "Chief", "sightRange": 3, "sightDirection": ""}]})");
    f.Map("S", "0\n0\n0\n", "110\n-1\n999\n");
    EXPECT_EQ(Sees(f.Build("S"), 0, 0), "Down 1");
}
