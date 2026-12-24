// MapLayout: where the game draws each tile, prop, NPC and item (Map.cpp).
#include "MapLayout.hpp"
#include "GameConfig.hpp"
#include "ViewCull.hpp"

#include <gtest/gtest.h>

namespace {
CatalogEntry Entry(EntryKind kind, float drawScale, float offsetX, float offsetY) {
    CatalogEntry e;
    e.kind = kind;
    e.drawScale = drawScale;
    e.offsetX = offsetX;
    e.offsetY = offsetY;
    return e;
}
}  // namespace

TEST(MapLayoutTest, CellCentreOrigin) {
    // Map.cpp:345-350: CAMERA_START + x * EFFECTIVE_TILE_SIZE, Y up.
    const glm::vec2 c = MapLayout::CellCentre(0, 0);
    EXPECT_FLOAT_EQ(c.x, -288.0f);
    EXPECT_FLOAT_EQ(c.y, 288.0f);
}

TEST(MapLayoutTest, CellPitch) {
    EXPECT_NEAR(MapLayout::CellCentre(10, 0).x, -288.0f + 639.0f, 1e-3);
    EXPECT_NEAR(MapLayout::CellCentre(0, 10).y, 288.0f - 639.0f, 1e-3);
}

TEST(MapLayoutTest, PropOffsetRaisesSprite) {
    // offsetY 24 in props.json is 32 world units (catalog), drawn 32 higher.
    const WorldRect r = MapLayout::Place(Entry(EntryKind::PROP, GameConfig::SCALE, -16.0f, 32.0f), 0, 0, 16, 32);
    EXPECT_FLOAT_EQ(r.cx, -288.0f - 16.0f);
    EXPECT_FLOAT_EQ(r.cy, 288.0f + 32.0f);
    EXPECT_FLOAT_EQ(r.w, 64.0f);
    EXPECT_FLOAT_EQ(r.h, 128.0f);
}

TEST(MapLayoutTest, ItemRectIsThreeTimesImage) {
    const WorldRect r = MapLayout::Place(Entry(EntryKind::ITEM, 3.0f, 0, 0), 2, 1, 16, 16);
    EXPECT_FLOAT_EQ(r.w, 48.0f);
    EXPECT_FLOAT_EQ(r.h, 48.0f);
    EXPECT_FLOAT_EQ(r.cx, MapLayout::CellCentre(2, 1).x);
    EXPECT_FLOAT_EQ(r.cy, MapLayout::CellCentre(2, 1).y);
}

TEST(MapLayoutTest, TallPropOverCullMargin) {
    // TechBuilding12.png is 304 px tall: 608 world units from centre to edge,
    // more than the 383.4 the game keeps drawn off-screen (ViewCull::MARGIN_PROPS).
    const WorldRect r = MapLayout::Place(Entry(EntryKind::PROP, GameConfig::SCALE, 0, 0), 0, 0, 144, 304);
    EXPECT_FLOAT_EQ(r.h / 2, 608.0f);
    EXPECT_NEAR(ViewCull::MARGIN_PROPS, 383.4f, 1e-3);
    EXPECT_NEAR(ViewCull::MARGIN_TILES, 127.8f, 1e-3);
    EXPECT_GT(r.h / 2, ViewCull::MARGIN_PROPS);
}
