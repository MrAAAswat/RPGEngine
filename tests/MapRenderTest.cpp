// MapPreview::Render and RenderPalette: pixel probes on the fixture map, and
// the palette on the real data.
#include "MapFixture.hpp"
#include "ResourcePaths.hpp"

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
