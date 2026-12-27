// Map layers: CSV reading and bounds, without a window.
#include "MapGenerator.hpp"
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

// A play script fails on an error in the log, so on a map it can't read.
TEST(MapGridTest, WhatItCantReadIsLoggedAsAnError) {
    const LoggedErrors errors;
    MapGrid::LoadCsv(WriteTemp("good.csv", "1,2\n"));
    EXPECT_EQ(errors.Text(), "");
    MapGrid::LoadCsv(testing::TempDir() + "missing.csv");
    EXPECT_NE(errors.Text().find("missing.csv"), std::string::npos) << errors.Text();
    MapGrid::LoadCsv(WriteTemp("bad.csv", "1,2\n1,x\n"));
    EXPECT_NE(errors.Text().find("bad CSV value 'x' at row 1"), std::string::npos) << errors.Text();
}

TEST(MapGridTest, ACaveWithoutItsStampsIsLoggedAsAnError) {
    const std::string before = ResourcePaths::Detail::UseRoot(testing::TempDir() + "no_such_folder");
    const LoggedErrors errors;
    MapGenerator::GenerateCave(40, 40, 1);
    ResourcePaths::Detail::UseRoot(before);
    EXPECT_NE(errors.Text().find("city_stamps.json"), std::string::npos) << errors.Text();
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

TEST(MapGridTest, CellColumnWithCrlfAndPadding) {
    const std::string path = WriteTemp("columns.csv", " -1, 562,  7\r\n-1,-1\r\n");
    EXPECT_EQ(MapGrid::CellColumn(path, 0, 0), 2);
    EXPECT_EQ(MapGrid::CellColumn(path, 1, 0), 6);
    EXPECT_EQ(MapGrid::CellColumn(path, 2, 0), 12);
    EXPECT_EQ(MapGrid::CellColumn(path, 1, 1), 4);
}

TEST(MapGridTest, CellColumnRaggedAndPastRow) {
    const std::string path = WriteTemp("ragged.csv", "1,2,3\n4\n");
    EXPECT_EQ(MapGrid::CellColumn(path, 1, 1), 0);   // short row
    EXPECT_EQ(MapGrid::CellColumn(path, 0, 5), 0);   // no such line
    EXPECT_EQ(MapGrid::CellColumn(path, -1, 0), 0);
    EXPECT_EQ(MapGrid::CellColumn(testing::TempDir() + "missing.csv", 0, 0), 0);
}

TEST(MapGridTest, LoadCsvCheckedReportsLineAndCol) {
    std::vector<MapGrid::CsvProblem> problems;
    const auto layer = MapGrid::LoadCsvChecked(WriteTemp("checked.csv", " 1, 2,\r\n3, 5a,4\r\n\r\n\r\n"), problems);
    ASSERT_EQ(layer.size(), 2u);   // blank lines at the end are not rows
    EXPECT_EQ(layer[0], (std::vector<int>{1, 2}));
    EXPECT_EQ(layer[1], (std::vector<int>{3, -1, 4}));   // not a number: -1 (no prop, no tile)
    ASSERT_EQ(problems.size(), 1u);
    EXPECT_EQ(problems[0].line, 2);
    EXPECT_EQ(problems[0].col, 4);
    EXPECT_EQ(problems[0].x, 1);
    EXPECT_EQ(problems[0].text, "5a");
}

TEST(MapGridTest, LoadCsvCheckedMissingFile) {
    std::vector<MapGrid::CsvProblem> problems;
    EXPECT_TRUE(MapGrid::LoadCsvChecked(testing::TempDir() + "missing.csv", problems).empty());
    ASSERT_EQ(problems.size(), 1u);
    EXPECT_EQ(problems[0].line, 0);   // the file itself
}

TEST(MapGridTest, AnEmptyCellIsReportedWhereItIs) {
    std::vector<MapGrid::CsvProblem> problems;
    MapGrid::LoadCsvChecked(WriteTemp("emptycell.csv", "1,2,3\r\n-1,, -1\r\n4,  ,5\r\n"), problems);
    ASSERT_EQ(problems.size(), 2u);
    EXPECT_EQ(problems[0].line, 2);
    EXPECT_EQ(problems[0].col, 4);   // just after the first comma
    EXPECT_EQ(problems[0].x, 1);
    EXPECT_EQ(problems[1].line, 3);
    EXPECT_EQ(problems[1].col, 3);
}
