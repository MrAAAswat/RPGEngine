// MapPreview::Build: a map turned into sprites, markers and diagnostics,
// without a window. A small fixture map, then every real map.
#include "MapPreview.hpp"
#include "ContentTools.hpp"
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

// Images by path: sizes for the ones that "exist"; anything else fails to load.
class FakeImages : public ImageSource {
public:
    std::map<std::string, std::pair<int, int>> sizes;
    std::map<std::string, std::string> problems;   // loads, but the game can't draw it
    const LoadedImage& Load(const std::string& path) override {
        LoadedImage& img = m_Cache[path];
        img = LoadedImage{};
        if (auto it = sizes.find(path); it != sizes.end()) {
            img.rgba = Rgba::Blank(it->second.first, it->second.second, 0xFF808080);
            img.ok = true;
            if (auto p = problems.find(path); p != problems.end()) img.problem = p->second;
        } else {
            img.problem = "can't load " + path;
        }
        return img;
    }

private:
    std::map<std::string, LoadedImage> m_Cache;
};

// A Resources folder with a 4x3 map "T":
//   ground: grass everywhere
//   props:  -1,    7, -1, 990
//           -1, 5620, -1,  -1      5620 is unknown
//          103,   -1,300, 999      NPC 103 (visibleIf), item 300, a wall
class Fixture {
public:
    Fixture() : m_Dir(fs::temp_directory_path() / "rpgengine_mappreview") {
        fs::remove_all(m_Dir);
        fs::create_directories(m_Dir / "data");
        fs::create_directories(m_Dir / "maps");
        Data("tiles.json", R"({"tiles": [{"id": 0, "texture": "Grass1.png", "walkable": true}]})");
        Data("props.json", R"({"props": [
            {"id": 7, "comment": "BOX", "textures": ["Box.png"], "offsetY": 24.0, "zIndex": 0.4, "dynamicZ": false, "walkable": false},
            {"id": 8, "comment": "TOWER", "textures": ["Tower.png"], "zIndex": 0.4, "dynamicZ": false, "walkable": false},
            {"id": 990, "comment": "DOOR", "walkable": false},
            {"id": 999, "comment": "WALL", "walkable": false}]})");
        Data("npcs.json", R"({"npcs": [
            {"id": 103, "texture": "Chief", "visibleIf": [{"flag": "x"}]},
            {"id": 104, "texture": "Chief", "visible": false},
            {"id": 105, "texture": "Foo"}]})");
        Data("items.json", R"({"items": [{"id": 300, "name": "Card", "texture": "Card.png"}]})");
        Map("T", "0,0,0,0\n0,0,0,0\n0,0,0,0\n", " -1,   7, -1, 990\n -1,5620, -1,  -1\n103,  -1,300, 999\n");
        std::ofstream(m_Dir / "maps" / "connections.txt", std::ios::binary)
            << "// warps\n"
               "T 0 0 -> X 1 1\n"     // walkable, but no door next to it
               "T 2 0 -> X 1 1\n"     // fine: door at (3,0)
               "T 3 2 -> X 1 1\n"     // on the wall: not walkable, no door
               "X 0 0 -> T 2 1\n"     // lands on grass: fine
               "X 0 0 -> T 3 2\n";    // lands on the wall
        const std::string r = Root();
        images.sizes = {{r + "/tiles/Grass1.png", {16, 16}}, {r + "/props/Box.png", {16, 16}},
                        {r + "/props/Tower.png", {16, 200}}, {r + "/props/Card.png", {16, 16}},
                        {r + "/npcs/Chief_Down.png", {16, 24}}, {r + "/npcs/Grant_Down.png", {16, 24}}};
    }
    ~Fixture() {
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }
    void Data(const std::string& file, const std::string& text) const {
        std::ofstream(m_Dir / "data" / file, std::ios::binary) << text;
    }
    void Map(const std::string& name, const std::string& ground, const std::string& props) const {
        std::ofstream(m_Dir / "maps" / (name + "_ground.csv"), std::ios::binary) << ground;
        std::ofstream(m_Dir / "maps" / (name + "_props.csv"), std::ios::binary) << props;
    }
    std::string Root() const { return m_Dir.generic_u8string(); }
    std::string PropsCsv(const std::string& map) const { return Root() + "/maps/" + map + "_props.csv"; }

    Scene Build(const std::string& map) {
        std::vector<std::string> errors;
        catalog = MapCatalog::Load(Root(), errors);
        EXPECT_TRUE(errors.empty());
        return MapPreview::Build(map, catalog, images, ContentTools::ReadWarps(Root(), nullptr));
    }

    FakeImages images;
    MapCatalog catalog;

private:
    fs::path m_Dir;
};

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
    EXPECT_EQ(errors[0], "layers differ: ground is 4x3, props is 4x2");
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
    const auto warnings = Texts(s, false);
    auto has = [&](const std::string& text) {
        return std::find(warnings.begin(), warnings.end(), text) != warnings.end();
    };
    EXPECT_TRUE(has("warp T (x 0, y 0) -> X (x 1, y 1): no door (990) next to it, so it can never trigger")) << Join(warnings);
    EXPECT_TRUE(has("warp T (x 3, y 2) -> X (x 1, y 1): source cell is not walkable")) << Join(warnings);
    EXPECT_TRUE(has("warp X (x 0, y 0) -> T (x 3, y 2): landing cell is not walkable")) << Join(warnings);
    for (const auto& w : warnings) {
        EXPECT_EQ(w.find("T (x 2, y 0)"), std::string::npos) << w;   // the good warp
        EXPECT_EQ(w.find("T (x 2, y 1)"), std::string::npos) << w;   // the good landing
    }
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
    std::ofstream(fs::u8path(f.Root()) / "maps" / "connections.txt", std::ios::binary) << "X 0 0 -> T 3 0\n";
    const Scene s = f.Build("T");
    for (const auto& w : Texts(s, false)) EXPECT_EQ(w.find("landing"), std::string::npos) << w;
}

TEST(MapPreviewTest, WarpsOutOfGeneratedMapsAreNotChecked) {
    // The game sends the player back to where they entered a generated map
    // (App::HandleOverworldWarping), so connections.txt's landing isn't used.
    Fixture f;
    std::ofstream(fs::u8path(f.Root()) / "maps" / "connections.txt", std::ios::binary) << "GENERATED_CAVE 4 2 -> T 3 2\n";
    const Scene s = f.Build("T");
    for (const auto& w : Texts(s, false)) EXPECT_EQ(w.find("landing"), std::string::npos) << w;
}
