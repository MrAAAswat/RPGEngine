// Map layers: CSV reading and bounds, without a window.
#include "MapGrid.hpp"
#include "TestHelpers.hpp"

#include <cstdio>
#include <fstream>

namespace {
std::string WriteTemp(const std::string& name, const std::string& text) {
    const std::string path = testing::TempDir() + name;
    std::ofstream(path, std::ios::binary) << text;
    return path;
}
}  // namespace

TEST(MapGridTest, ReadsCsvLikeTheMapFiles) {
    const auto layer = MapGrid::LoadCsv(WriteTemp("grid.csv", " 1, 2,-1,\r\n3,x,4\r\n\r\n"));
    ASSERT_EQ(layer.size(), 3u);
    EXPECT_EQ(layer[0], (std::vector<int>{1, 2, -1}));   // trailing comma: no extra cell
    EXPECT_EQ(layer[1], (std::vector<int>{3, 0, 4}));    // not a number: 0
    EXPECT_TRUE(layer[2].empty());
    EXPECT_TRUE(MapGrid::LoadCsv(testing::TempDir() + "missing.csv").empty());
}

TEST(MapGridTest, CellsOutsideAnyRowAreOutside) {
    const MapLayer ragged = {{1, 2, 3}, {4}, {}};
    EXPECT_EQ(MapGrid::CellAt(ragged, 2, 0, -1), 3);
    EXPECT_EQ(MapGrid::CellAt(ragged, 0, 1, -1), 4);
    EXPECT_EQ(MapGrid::CellAt(ragged, 1, 1, -1), -1);   // short row
    EXPECT_EQ(MapGrid::CellAt(ragged, 0, 2, -1), -1);   // empty row
    EXPECT_EQ(MapGrid::CellAt(ragged, -1, 0, 7), 7);
    EXPECT_EQ(MapGrid::CellAt(ragged, 0, 3, 7), 7);
    EXPECT_EQ(MapGrid::CellAt({}, 0, 0, 0), 0);         // empty layer
}

TEST(MapGridTest, RectangularCheck) {
    EXPECT_EQ(MapGrid::CheckRectangular({{1, 2}, {3, 4}}), "");
    EXPECT_EQ(MapGrid::CheckRectangular({}), "");
    EXPECT_EQ(MapGrid::CheckRectangular({{1, 2}, {3}}), "row 1 has 1 cells, row 0 has 2");
}
