// The map's ground made once a map (phase 37): each tile where MapLayout::Place puts it and,
// after any walk, at the very float a tile of its own moved by every step would be; water
// tiles drawn by the water animation; cells without a known tile left out; culled as each
// tile was.
#include "MapDrawList.hpp"
#include "MapFixture.hpp"
#include "MapGroundMesh.hpp"
#include "MapLayout.hpp"
#include "ViewCull.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace {

// Grass (z 0), water (id 1, z 0.1) and a brick a little raised (z 0.1, yOffset 3).
MapCatalog Tiles(Fixture& f) {
    f.Data("tiles.json", R"({"tiles": [
        {"id": 0, "texture": "Grass1.png", "zIndex": 0.0, "walkable": true},
        {"id": 1, "texture": "Water1.png", "zIndex": 0.1, "walkable": false},
        {"id": 2, "texture": "Brick.png", "zIndex": 0.1, "yOffset": 3.0, "walkable": true}]})");
    std::vector<std::string> errors;
    MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    EXPECT_TRUE(errors.empty());
    return catalog;
}

std::vector<std::vector<int>> Grid(int width, int height) {
    std::vector<std::vector<int>> ground(static_cast<size_t>(height), std::vector<int>(static_cast<size_t>(width), 0));
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) ground[y][x] = (x * 7 + y * 3) % 5 == 0 ? 1 : (x + y) % 4 == 0 ? 2 : 0;
    return ground;
}

// A walk: steps as Player moves the map, a warp (Map::WarpTo's one big move) and more steps.
std::vector<glm::vec2> Walk() {
    std::vector<glm::vec2> steps;
    steps.push_back({-(GameConfig::CAMERA_START_X + 17 * GameConfig::EFFECTIVE_TILE_SIZE),
                     -(GameConfig::CAMERA_START_Y - 11 * GameConfig::EFFECTIVE_TILE_SIZE)});
    for (int i = 0; i < 45; ++i) steps.push_back({-4.26f, 0.0f});
    for (int i = 0; i < 30; ++i) steps.push_back({0.0f, 3.195f});
    for (int i = 0; i < 15; ++i) steps.push_back({GameConfig::EFFECTIVE_TILE_SIZE / 15.0f, -GameConfig::EFFECTIVE_TILE_SIZE / 15.0f});
    return steps;
}

}  // namespace

TEST(MapGroundMeshTest, InstancesMatchPlace) {
    Fixture f;
    const MapCatalog catalog = Tiles(f);
    const auto ground = Grid(30, 20);
    MapGroundMesh mesh = MapGroundMesh::Build(ground, catalog, 1);
    ASSERT_EQ(mesh.Tiles().size(), 600u);
    EXPECT_EQ(mesh.Columns().size(), 30u);   // one x a column
    EXPECT_EQ(mesh.Rows().size(), 40u);      // the raised brick's rows are rows of their own

    // Where each tile is: MapLayout::Place at first, then each step added, as to a tile of its own.
    std::vector<glm::vec2> own;
    for (const GroundTile& t : mesh.Tiles()) {
        const WorldRect r = MapLayout::Place(*catalog.Find(t.id, true), t.x, t.y, 0, 0);
        own.push_back({r.cx, r.cy});
    }
    for (size_t i = 0; i < own.size(); ++i) {
        EXPECT_EQ(mesh.At(mesh.Tiles()[i]).x, own[i].x);
        EXPECT_EQ(mesh.At(mesh.Tiles()[i]).y, own[i].y);
    }
    for (const glm::vec2& step : Walk()) {
        mesh.Move(step.x, step.y);
        for (auto& p : own) {
            p.x += step.x;
            p.y += step.y;
        }
    }
    for (size_t i = 0; i < own.size(); ++i) {   // the same bits
        ASSERT_EQ(mesh.At(mesh.Tiles()[i]).x, own[i].x) << i;
        ASSERT_EQ(mesh.At(mesh.Tiles()[i]).y, own[i].y) << i;
    }

    // Back to front as MapDrawList orders the tiles, in a group for each z.
    std::vector<DrawSource> sources;
    for (const GroundTile& t : mesh.Tiles()) {
        DrawSource s;
        s.z = t.z;
        sources.push_back(s);
    }
    std::vector<size_t> drawn;
    for (const BatchSprite& s : MapDrawList::Build(sources)) drawn.push_back(s.source);
    EXPECT_EQ(mesh.Order(), drawn);
    ASSERT_EQ(mesh.Groups().size(), 2u);
    EXPECT_EQ(mesh.Groups()[0].z, 0.0f);
    EXPECT_EQ(mesh.Groups()[1].z, 0.1f);
    EXPECT_EQ(mesh.Groups()[0].end, mesh.Groups()[1].first);
    EXPECT_EQ(mesh.Groups()[1].end, mesh.Tiles().size());
}

TEST(MapGroundMeshTest, WaterInstancesAnimate) {
    // Every water tile draws the map's one water animation, whatever frame it is on; no other does.
    Fixture f;
    const MapCatalog catalog = Tiles(f);
    const MapGroundMesh mesh = MapGroundMesh::Build({{0, 1, 2}, {1, 1, 0}}, catalog, 1);
    std::vector<bool> water;
    for (const GroundTile& t : mesh.Tiles()) water.push_back(t.water);
    EXPECT_EQ(water, (std::vector<bool>{false, true, false, true, true, false}));
    EXPECT_FALSE(MapGroundMesh::Build({{0, 1, 2}}, catalog, 2).Tiles()[1].water);   // only the id it is told
}

TEST(MapGroundMeshTest, EmptyCellsSkipped) {
    // -1 (no tile) and ids tiles.json doesn't have are not ground; rows may be short.
    Fixture f;
    const MapCatalog catalog = Tiles(f);
    const MapGroundMesh mesh = MapGroundMesh::Build({{-1, 0, 77}, {2}, {}, {-1, -1, 0, 0}}, catalog, 1);
    std::vector<std::pair<int, int>> cells;
    for (const GroundTile& t : mesh.Tiles()) cells.push_back({t.x, t.y});
    EXPECT_EQ(cells, (std::vector<std::pair<int, int>>{{1, 0}, {0, 1}, {2, 3}, {3, 3}}));
    EXPECT_TRUE(MapGroundMesh::Build({{-1, -1}}, catalog, 1).Empty());
    EXPECT_TRUE(MapGroundMesh{}.Empty());
    EXPECT_EQ(MapGroundMesh{}.Version(), 0u);
    EXPECT_NE(mesh.Version(), MapGroundMesh::Build({{0}}, catalog, 1).Version());   // another load, another mesh
}

TEST(MapGroundMeshTest, CullingMatchesEachTile) {
    // The tiles shown are those ViewCull::InView kept, tile by tile, and each group's shown
    // range of the draw order holds every one of them.
    Fixture f;
    const MapCatalog catalog = Tiles(f);
    MapGroundMesh mesh = MapGroundMesh::Build(Grid(60, 45), catalog, 1);
    EXPECT_EQ(mesh.ShownCount(), mesh.Tiles().size());   // all, until the map first culls
    const ViewCull::ViewRect view = ViewCull::Window();
    std::vector<size_t> positionOf(mesh.Tiles().size());
    for (size_t i = 0; i < mesh.Order().size(); ++i) positionOf[mesh.Order()[i]] = i;
    int checked = 0;
    for (const glm::vec2& step : Walk()) {
        mesh.Move(step.x, step.y);
        mesh.Cull(view, ViewCull::MARGIN_TILES);
        size_t shown = 0;
        for (size_t i = 0; i < mesh.Tiles().size(); ++i) {
            const GroundTile& t = mesh.Tiles()[i];
            const bool inView = ViewCull::InView(view, mesh.At(t), {0.0f, 0.0f}, ViewCull::MARGIN_TILES);
            ASSERT_EQ(mesh.Shown(t), inView) << i;
            if (!inView) continue;
            ++shown;
            size_t g = 0;
            while (mesh.Groups()[g].end <= positionOf[i]) ++g;
            const auto range = mesh.ShownRange(g);
            ASSERT_GE(positionOf[i], range.first);
            ASSERT_LT(positionOf[i], range.second);
        }
        ASSERT_EQ(mesh.ShownCount(), shown);
        if (shown > 0) ++checked;
    }
    EXPECT_GT(checked, 80);
    EXPECT_LT(mesh.ShownCount(), mesh.Tiles().size() / 2);   // the window shows a part of it

    mesh.ShowAll(false);   // Map::SetVisible
    EXPECT_EQ(mesh.ShownCount(), 0u);
    EXPECT_FALSE(mesh.Shown(mesh.Tiles()[0]));
    EXPECT_EQ(mesh.ShownRange(0).first, mesh.ShownRange(0).second);
    mesh.ShowAll(true);
    EXPECT_EQ(mesh.ShownRange(1), (MapGroundMesh::Range{mesh.Groups()[1].first, mesh.Groups()[1].end}));
}
