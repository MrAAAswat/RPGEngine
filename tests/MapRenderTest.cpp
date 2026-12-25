// MapPreview::Render and RenderPalette: pixel probes on the fixture map, and
// the palette on the real data.
#include "MapFixture.hpp"
#include "GameConfig.hpp"
#include "ResourcePaths.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace {

constexpr uint32_t GRASS = 0xFF208020, BOX = 0xFFC04010;

// The art alone, in colour.
RenderOptions Plain(int scale = 1) {
    RenderOptions o;
    o.scale = scale;
    o.plain = true;
    return o;
}

RenderOptions NoLegend(int scale = 1) {
    RenderOptions o;
    o.scale = scale;
    o.legend = false;
    return o;
}

class MapRenderTest : public ::testing::Test {
protected:
    void SetUp() override {
        f.images.colors[f.Root() + "/tiles/Grass1.png"] = GRASS;
        f.images.colors[f.Root() + "/props/Box.png"] = BOX;
        noir.mode = ColorGrade::Mode::NOIR;
    }
    Rgba Draw(const Scene& s, const RenderOptions& o, const ColorGrade& g = {}) {
        return MapPreview::Render(s, f.catalog, f.images, g, o);
    }
    // The pixel (dx, dy) right of and below the top-left of cell (x, y).
    static uint32_t Cell(const Rgba& img, const Scene& s, const RenderOptions& o, int x, int y, int dx, int dy) {
        const auto p = MapPreview::CellToPixel(s, o, x, y);
        return img.At(p.x + dx, p.y + dy);
    }
    Fixture f;
    ColorGrade noir;
};

bool IsReddish(uint32_t c) {
    const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    return r > g + 30 && r > b + 30;
}

}  // namespace

TEST_F(MapRenderTest, CanvasSizeAtScale1And2) {
    f.Map("E", "0,0,0,0\n0,0,0,0\n0,0,0,0\n", "-1,-1,-1,-1\n-1,-1,-1,-1\n-1,-1,-1,-1\n");
    const Scene s = f.Build("E");
    // 4x3 cells of 15.975 px; sprites reach 0.0125 px past the map, which rounds away.
    const Rgba one = Draw(s, Plain(1));
    EXPECT_EQ(one.w, 64);
    EXPECT_EQ(one.h, 48);
    const Rgba two = Draw(s, Plain(2));
    EXPECT_EQ(two.w, 128);
    EXPECT_EQ(two.h, 96);
    // With overlays: a gutter for the coordinates on the top and left.
    const Rgba grid = Draw(s, NoLegend(1));
    EXPECT_EQ(grid.w, 64 + 12);
    EXPECT_EQ(grid.h, 48 + 12);
    EXPECT_EQ(MapPreview::CellToPixel(s, NoLegend(1), 0, 0), glm::ivec2(12, 12));
    EXPECT_EQ(MapPreview::CellToPixel(s, Plain(1), 0, 0), glm::ivec2(0, 0));
}

TEST_F(MapRenderTest, CanvasGrowsForOverflowingSprite) {
    // A 64x96 px image centred on cell (0,0) reaches 24 px left and 40 px up.
    f.images.sizes[f.Root() + "/props/Tower.png"] = {64, 96};
    f.images.colors[f.Root() + "/props/Tower.png"] = BOX;
    f.Map("O", "0,0,0,0\n0,0,0,0\n0,0,0,0\n", "8,-1,-1,-1\n-1,-1,-1,-1\n-1,-1,-1,-1\n");
    const Scene s = f.Build("O");
    const Rgba img = Draw(s, Plain());
    EXPECT_EQ(MapPreview::CellToPixel(s, Plain(), 0, 0), glm::ivec2(24, 40));
    EXPECT_EQ(img.w, 64 + 24);
    EXPECT_EQ(img.h, 48 + 40 + 8);   // and 8 px below the map
    EXPECT_EQ(img.At(0, 0), BOX);    // nothing is cut off
    EXPECT_EQ(img.At(87, 0), 0xFF303030u);   // outside the map and the sprite
}

TEST_F(MapRenderTest, SixteenPropCentrePixel) {
    f.Map("C", "0,0,0\n0,0,0\n0,0,0\n", "-1,-1,-1\n-1,300,-1\n-1,-1,-1\n");
    f.images.colors[f.Root() + "/props/Card.png"] = BOX;
    const Scene s = f.Build("C");
    const Rgba img = Draw(s, Plain());
    EXPECT_EQ(Cell(img, s, Plain(), 1, 1, 8, 8), BOX);
    // Items are drawn at 3/4 of the size: 12 px, centred in the cell.
    EXPECT_EQ(Cell(img, s, Plain(), 1, 1, 0, 8), GRASS);
    EXPECT_EQ(Cell(img, s, Plain(), 1, 1, 3, 8), BOX);
    EXPECT_EQ(Cell(img, s, Plain(), 1, 1, 15, 8), GRASS);
}

TEST_F(MapRenderTest, OffsetPropIs8PxHigherAtScale1) {
    // Prop 7 has offsetY 24 = 32 world units = 8 px.
    f.Map("H", "0,0,0\n0,0,0\n0,0,0\n", "-1,-1,-1\n-1,7,-1\n-1,-1,-1\n");
    const Scene s = f.Build("H");
    const Rgba img = Draw(s, Plain());
    EXPECT_EQ(Cell(img, s, Plain(), 1, 1, 8, -8), BOX);
    EXPECT_EQ(Cell(img, s, Plain(), 1, 1, 8, -9), GRASS);
    EXPECT_EQ(Cell(img, s, Plain(), 1, 1, 8, 7), BOX);
    EXPECT_EQ(Cell(img, s, Plain(), 1, 1, 8, 8), GRASS);
}

TEST_F(MapRenderTest, WallCellIsHatchedRed) {
    const Scene s = f.Build("T");
    RenderOptions o = NoLegend();
    o.warps = false;   // the fixture has a warp on its wall, whose label covers the hatch
    const Rgba img = Draw(s, o);
    int strong = 0;
    for (int dy = 2; dy < 14; ++dy)
        for (int dx = 2; dx < 14; ++dx) strong += Cell(img, s, o, 3, 2, dx, dy) == 0xFFFF0000u;
    EXPECT_GT(strong, 30);
    EXPECT_LT(strong, 100);   // lines, not a solid block
    RenderOptions off = o;
    off.walls = false;
    EXPECT_FALSE(IsReddish(Cell(Draw(s, off), s, off, 3, 2, 5, 5)));
}

TEST_F(MapRenderTest, SolidCellsAreTintedRed) {
    const Scene s = f.Build("T");
    const RenderOptions o = NoLegend();
    const Rgba img = Draw(s, o);
    RenderOptions off = o;
    off.walls = false;
    const Rgba bare = Draw(s, off);
    // The item cell (2,2) is solid; the NPC's cell (0,2) and open grass are not.
    EXPECT_NE(Cell(img, s, o, 2, 2, 2, 2), Cell(bare, s, o, 2, 2, 2, 2));
    EXPECT_EQ(Cell(img, s, o, 2, 1, 2, 2), Cell(bare, s, o, 2, 1, 2, 2));
}

TEST_F(MapRenderTest, UnknownIdCellHasRed) {
    const Scene s = f.Build("T");
    RenderOptions o = NoLegend();
    o.walls = false;   // the box is drawn whatever is switched off
    EXPECT_EQ(Cell(Draw(s, o), s, o, 1, 1, 0, 8), 0xFFFF0000u);
}

TEST_F(MapRenderTest, WarpsAreMarkedAndCanBeHidden) {
    const Scene s = f.Build("T");
    const RenderOptions on = NoLegend();
    RenderOptions off = on;
    off.warps = false;
    EXPECT_NE(Draw(s, on).px, Draw(s, off).px);
}

TEST_F(MapRenderTest, ImagesTheGameCantDrawAreMagenta) {
    f.images.problems[f.Root() + "/props/Box.png"] = "grayscale PNG";
    const Scene s = f.Build("T");
    EXPECT_EQ(Cell(Draw(s, Plain()), s, Plain(), 1, 0, 8, 0), 0xFFFF00FFu);
}

TEST_F(MapRenderTest, LegendHasOneRowPerDistinctId) {
    f.Map("R", "0,0,0,0\n0,0,0,0\n0,0,0,0\n", "7,7,-1,999\n-1,-1,-1,999\n103,-1,300,999\n");
    const Scene s = f.Build("R");
    const auto rows = MapPreview::LegendRows(s, f.catalog);
    std::vector<std::pair<int, int>> got;
    for (const auto& r : rows) got.push_back({r.entry->id, r.count});
    // Ground tiles first, then the props layer, each by id.
    EXPECT_EQ(got, (std::vector<std::pair<int, int>>{{0, 12}, {7, 2}, {103, 1}, {300, 1}, {999, 3}}));
    RenderOptions with;
    const Rgba img = Draw(s, with);
    const Rgba without = Draw(s, NoLegend());
    EXPECT_GT(img.h, without.h + 5 * 32);   // one column of rows two cells high
    EXPECT_EQ(MapPreview::CellToPixel(s, with, 2, 1), MapPreview::CellToPixel(s, NoLegend(), 2, 1));
}

TEST_F(MapRenderTest, GradeChangesArtNotOverlays) {
    const Scene s = f.Build("T");
    const RenderOptions graded = NoLegend();
    RenderOptions colour = graded;
    colour.grade = false;
    const Rgba a = Draw(s, graded, noir), b = Draw(s, colour, noir);
    Rgba expected = Rgba::Blank(1, 1, GRASS);
    Raster::ApplyGrade(expected, noir);
    RenderOptions plain = Plain();
    EXPECT_EQ(Cell(Draw(s, plain, noir), s, plain, 2, 1, 8, 8), expected.At(0, 0));
    plain.grade = false;
    EXPECT_EQ(Cell(Draw(s, plain, noir), s, plain, 2, 1, 8, 8), GRASS);
    // Hatch pixels are the same in both.
    int hatch = 0;
    for (int dy = 2; dy < 14; ++dy)
        for (int dx = 2; dx < 14; ++dx) {
            if (Cell(b, s, colour, 3, 2, dx, dy) != 0xFFFF0000u) continue;
            ++hatch;
            EXPECT_EQ(Cell(a, s, graded, 3, 2, dx, dy), 0xFFFF0000u);
        }
    EXPECT_GT(hatch, 0);
}

TEST_F(MapRenderTest, PlainHasNoOverlays) {
    f.Map("P", "0,0,0\n0,0,0\n0,0,0\n", "999,-1,990\n-1,-1,-1\n-1,-1,5620\n");
    const Scene s = f.Build("P");
    const Rgba img = Draw(s, Plain());
    for (uint32_t px : img.px) ASSERT_EQ(px, GRASS);
}

TEST_F(MapRenderTest, EmptySceneDrawsSomething) {
    const Scene s = f.Build("Nowhere");   // the files don't exist
    const Rgba img = Draw(s, RenderOptions{});
    EXPECT_GT(img.w, 0);
    EXPECT_GT(img.h, 0);
}

TEST_F(MapRenderTest, PaletteAnchorOutlinePosition) {
    f.Build("T");
    f.images.sizes[f.Root() + "/props/Tower.png"] = {48, 16};
    RenderOptions o;
    o.scale = 2;
    const auto boxes = MapPreview::PaletteLayout(f.catalog, f.images, o);
    std::string summary;
    const Rgba img = MapPreview::RenderPalette(f.catalog, f.images, {}, o, summary);
    bool found = false;
    for (const auto& b : boxes) {
        // The anchor cell (the field you type the id into) is outlined in yellow.
        EXPECT_EQ(img.At(b.anchor.x, b.anchor.y), 0xFFFFD800u) << b.entry->id;
        EXPECT_GE(b.anchor.x, b.box.x);
        EXPECT_GE(b.anchor.y, b.box.y);
        if (b.entry->id != 8) continue;
        found = true;
        EXPECT_EQ(b.cellsW, 3);   // one cell either side of the anchor
        EXPECT_EQ(b.cellsH, 1);
        EXPECT_NEAR(b.anchor.x - b.box.x, 32, 1);
        EXPECT_EQ(b.anchor.y, b.box.y);
    }
    EXPECT_TRUE(found);
    EXPECT_EQ(summary, "1 tile, 4 props, 3 NPCs, 1 item");
}

TEST_F(MapRenderTest, PaletteListsEachIdOnce) {
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    PngIO images;
    const auto boxes = MapPreview::PaletteLayout(catalog, images, RenderOptions{});
    EXPECT_EQ(boxes.size(), catalog.Entries().size());
    std::set<std::pair<bool, int>> seen;
    for (const auto& b : boxes) EXPECT_TRUE(seen.insert({b.entry->kind == EntryKind::TILE, b.entry->id}).second);
    std::string summary;
    const Rgba img = MapPreview::RenderPalette(catalog, images, {}, RenderOptions{}, summary);
    for (const auto& b : boxes) {
        EXPECT_GE(b.box.x, 0);
        EXPECT_LE(b.box.x + b.box.w, img.w) << b.entry->id;
        EXPECT_LE(b.box.y + b.box.h, img.h) << b.entry->id;
    }
}

TEST_F(MapRenderTest, FreeIdsAreRanges) {
    EXPECT_EQ(MapPreview::FreeIds({1, 2, 5, 9}), "3-4, 6-8, 10+");
    EXPECT_EQ(MapPreview::FreeIds({3}), "1-2, 4+");
    EXPECT_EQ(MapPreview::FreeIds({1, 3}), "2, 4+");
    EXPECT_EQ(MapPreview::FreeIds({}), "1+");
}

TEST_F(MapRenderTest, PaletteMarksHiddenNpcs) {
    f.Build("T");
    std::string summary;
    const Rgba img = MapPreview::RenderPalette(f.catalog, f.images, {}, RenderOptions{}, summary);
    for (const auto& b : MapPreview::PaletteLayout(f.catalog, f.images, RenderOptions{})) {
        if (b.entry->id != 104) continue;   // "visible": false
        int cyan = 0;
        for (int y = 0; y < b.box.h; ++y)
            for (int x = 0; x < b.box.w; ++x) cyan += img.At(b.box.x + x, b.box.y + y) == 0xFF40E0FFu;
        EXPECT_GT(cyan, 10);   // not all under the anchor's outline
    }
}

TEST_F(MapRenderTest, CameraViewIsTheGamesWindow) {
    std::string row, rows;
    for (int x = 0; x < 40; ++x) row += x ? ",0" : "0";
    for (int y = 0; y < 30; ++y) rows += row + "\n";
    f.Map("Big", rows, rows);
    const Scene s = f.Build("Big");
    for (int scale : {1, 4}) {
        const RenderOptions o = Plain(scale);
        const auto v = MapPreview::CameraView(s, o, 20, 15);
        EXPECT_EQ(v.w, 320 * scale);   // 1280x720 at 4 screen pixels per art pixel
        EXPECT_EQ(v.h, 180 * scale);
        const auto cell = MapPreview::CellToPixel(s, o, 20, 15);   // the player's cell is in the middle
        EXPECT_NEAR(v.x + v.w / 2, cell.x + 8 * scale, 1);
        EXPECT_NEAR(v.y + v.h / 2, cell.y + 8 * scale, 1);
    }
    RenderOptions o = NoLegend();
    const Rgba without = Draw(s, o);
    o.camera = {20, 15};
    const Rgba with = Draw(s, o);
    const auto v = MapPreview::CameraView(s, o, 20, 15);
    EXPECT_NE(with.At(v.x, v.y + 50), without.At(v.x, v.y + 50));
    o.camera = {0, 0};   // the corner is outside the map: the line follows the picture's edge
    EXPECT_NE(Draw(s, o).At(0, 50), without.At(0, 50));
}

TEST_F(MapRenderTest, WarpLabelsDontCoverEachOtherOrTheWarps) {
    // Six doors side by side, each a warp both ways.
    f.Map("D", "0,0,0,0,0,0\n0,0,0,0,0,0\n0,0,0,0,0,0\n", "990,990,990,990,990,990\n-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1\n");
    std::string warps;
    for (int x = 0; x < 6; ++x) {
        const std::string d = "D " + std::to_string(x) + " 1", e = "X 1 1";
        warps += d + " -> " + e + "\n" + e + " -> " + d + "\n";
    }
    f.Connections(warps);
    const Scene s = f.Build("D");
    for (int scale : {1, 3}) {
        const RenderOptions o = NoLegend(scale);
        const auto labels = MapPreview::WarpLabels(s, o);
        ASSERT_EQ(labels.size(), 6u);
        const Rgba img = Draw(s, o);
        auto overlap = [](const MapPreview::PixelRect& a, const MapPreview::PixelRect& b) {
            return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
        };
        for (size_t i = 0; i < labels.size(); ++i) {
            EXPECT_EQ(labels[i].text, "> X 1,1");
            const auto& r = labels[i].rect;
            EXPECT_TRUE(r.x >= 0 && r.y >= 0 && r.x + r.w <= img.w && r.y + r.h <= img.h);
            for (size_t j = 0; j < i; ++j) EXPECT_FALSE(overlap(r, labels[j].rect)) << i << " and " << j;
            for (int x = 0; x < 6; ++x) {
                const auto p = MapPreview::CellToPixel(s, o, x, 1);
                EXPECT_FALSE(overlap(r, {p.x + 1, p.y + 1, 14 * scale, 14 * scale})) << i << " covers the warp at " << x;
            }
        }
    }
}

TEST_F(MapRenderTest, BrokenWarpsHaveRedLabels) {
    const Scene s = f.Build("T");
    const RenderOptions o = NoLegend();
    const Rgba img = Draw(s, o);
    int red = 0, good = 0;
    for (const auto& l : MapPreview::WarpLabels(s, o)) {
        int reds = 0, greens = 0;
        for (int y = 0; y < l.rect.h; ++y)
            for (int x = 0; x < l.rect.w; ++x) {
                const uint32_t c = img.At(l.rect.x + x, l.rect.y + y);
                reds += c == 0xFFFF5040u;
                greens += c == 0xFF40FF80u;
            }
        EXPECT_GT(l.bad ? reds : greens, 10);
        EXPECT_EQ(l.bad ? greens : reds, 0);
        (l.bad ? red : good)++;
    }
    EXPECT_EQ(red, 2);
    EXPECT_EQ(good, 1);
}

TEST_F(MapRenderTest, NpcCellsAreMarkedAsBlocking) {
    f.Data("npcs.json", R"({"npcs": [
        {"id": 103, "texture": "Chief", "visibleIf": [{"flag": "x"}]}, {"id": 104, "texture": "Chief", "visible": false},
        {"id": 106, "texture": "Chief"}, {"id": 107, "texture": "Chief", "movement": {"type": "PATROL"}}]})");
    f.Map("N", "0,0,0,0,0\n", "103,104,106,107,-1\n");
    const Scene s = f.Build("N");
    RenderOptions o = NoLegend();
    o.grid = false;
    const Rgba img = Draw(s, o);
    RenderOptions off = o;
    off.walls = false;
    const Rgba bare = Draw(s, off);
    auto outline = [&](int x) {   // cyan pixels on the cell's left edge
        int n = 0;
        for (int dy = 0; dy < 16; ++dy) n += Cell(img, s, o, x, 0, 0, dy) == 0xFF40E0FFu;
        return n;
    };
    for (int x = 0; x < 4; ++x) EXPECT_NE(Cell(img, s, o, x, 0, 8, 14), Cell(bare, s, o, x, 0, 8, 14)) << x;   // tinted
    EXPECT_EQ(Cell(img, s, o, 4, 0, 8, 14), Cell(bare, s, o, 4, 0, 8, 14));
    for (int x : {1, 2}) EXPECT_EQ(outline(x), 16) << x;   // always there, also when it isn't drawn: a whole line
    for (int x : {0, 3}) EXPECT_TRUE(outline(x) > 4 && outline(x) < 14) << x << ": " << outline(x);   // dashed
}

TEST_F(MapRenderTest, ChangedPartIsWhereTheDrawingDiffers) {
    f.Map("M", "0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n0,0,0,0,0\n", "-1,-1,-1,-1,-1\n-1,7,-1,-1,-1\n-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1\n");
    const Scene s = f.Build("M");
    const RenderOptions o = NoLegend();
    const auto nothing = MapPreview::ChangedPart(s, s, o);
    ASSERT_TRUE(nothing.has_value());
    EXPECT_EQ(nothing->w, 0);

    // The box one cell to the right: the part holds where it was and where it is now.
    Scene moved = s;
    const auto box = std::find_if(moved.sprites.begin(), moved.sprites.end(), [](const Sprite& p) { return p.id == 7; });
    ASSERT_NE(box, moved.sprites.end());
    box->rect.cx += GameConfig::EFFECTIVE_TILE_SIZE;
    ++box->x;
    const auto part = MapPreview::ChangedPart(s, moved, o);
    ASSERT_TRUE(part.has_value());
    const glm::ivec2 was = MapPreview::CellToPixel(s, o, 1, 1), is = MapPreview::CellToPixel(s, o, 2, 1);
    EXPECT_LE(part->x, was.x);
    EXPECT_GE(part->x + part->w, is.x + 16);
    EXPECT_LE(part->y, was.y - 8);   // its art reaches 8 px above its cell
    EXPECT_LT(part->w * part->h, Draw(s, o).w * Draw(s, o).h / 2);
    // Drawn over the old picture, that part makes the new one.
    Rgba picture = Draw(s, o);
    MapPreview::RenderPart(picture, *part, moved, f.images, {}, o);
    EXPECT_EQ(picture.px, Draw(moved, o).px);

    // An overlay that came: a wall's hatching.
    Scene walled = s;
    walled.markers.push_back({Marker::WALL, 3, 2, ""});
    const auto wall = MapPreview::ChangedPart(s, walled, o);
    ASSERT_TRUE(wall.has_value());
    EXPECT_GT(wall->w, 0);
    picture = Draw(s, o);
    MapPreview::RenderPart(picture, *wall, walled, f.images, {}, o);
    EXPECT_EQ(picture.px, Draw(walled, o).px);

    // The whole picture is drawn again with the legend (its counts), or for a map of another size.
    EXPECT_FALSE(MapPreview::ChangedPart(s, moved, RenderOptions{}).has_value());
    Scene wider = s;
    ++wider.w;
    EXPECT_FALSE(MapPreview::ChangedPart(s, wider, o).has_value());
}

TEST_F(MapRenderTest, LightsOnALitMapAndPartsRedrawnExactly) {
    f.Data("props.json", R"({"props": [
        {"id": 7, "comment": "BOX", "textures": ["Box.png"], "offsetY": 24.0, "zIndex": 0.4, "dynamicZ": false, "walkable": false},
        {"id": 9, "comment": "LAMP", "light": {"radius": 1.5, "color": [1, 1, 1]}}]})");
    const std::string grass = "0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n0,0,0,0,0,0,0,0\n";
    f.Map("M", grass, "-1,-1,-1,-1,-1,-1,-1,-1\n-1,9,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1,-1\n"
                      "-1,-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1,-1\n-1,-1,-1,-1,-1,-1,-1,-1\n");
    // Not lit (no "lighting" in display.json): the light is known but changes nothing.
    const Scene unlit = f.Build("M");
    EXPECT_FALSE(unlit.lighting);
    ASSERT_EQ(unlit.lights.size(), 1u);
    EXPECT_EQ(Cell(Draw(unlit, Plain()), unlit, Plain(), 7, 5, 8, 8), GRASS);

    f.Data("display.json", R"({"lighting": {"ambient": 0.25, "maps": {"M": {}}}})");
    const Scene s = f.Build("M");
    ASSERT_TRUE(s.lighting);
    const Rgba lit = Draw(s, Plain());
    // Far from the lamp: a quarter of the grass's green (0x80 x 64/255); beside it, all of it.
    EXPECT_EQ(Cell(lit, s, Plain(), 7, 5, 8, 8), 0xFF082008u);
    EXPECT_EQ(Cell(lit, s, Plain(), 1, 1, 8, 8), GRASS);
    const uint32_t between = Cell(lit, s, Plain(), 2, 1, 8, 8);
    EXPECT_LT((between >> 8) & 0xFF, 0x80u);
    EXPECT_GT((between >> 8) & 0xFF, 0x20u);

    // The lamp a cell to the right: only the light's circles are drawn again, and come out as
    // the whole picture.
    Scene moved = s;
    moved.lights[0].point.x += GameConfig::EFFECTIVE_TILE_SIZE;
    ++moved.lights[0].x;
    const RenderOptions o = NoLegend();
    const auto part = MapPreview::ChangedPart(s, moved, o);
    ASSERT_TRUE(part.has_value());
    EXPECT_GT(part->w, 0);
    Rgba picture = Draw(s, o);
    EXPECT_LT(part->w * part->h, picture.w * picture.h / 2);
    MapPreview::RenderPart(picture, *part, moved, f.images, {}, o);
    EXPECT_EQ(picture.px, Draw(moved, o).px);
    // Another ambient light: everything again.
    Scene darker = s;
    darker.lighting->level = 0.1f;
    EXPECT_FALSE(MapPreview::ChangedPart(s, darker, o).has_value());
}
