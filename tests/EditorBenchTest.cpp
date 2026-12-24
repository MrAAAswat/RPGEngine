// The --bench timing of the map editor: it works on a copy, so the map it
// times is never changed, and it checks the picture it ends with.
#include "EditorBench.hpp"
#include "MapFixture.hpp"

#include <fstream>
#include <iterator>

namespace {
std::string Bytes(const std::string& path) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
}  // namespace

TEST(EditorBenchTest, TimesEditsOnACopyAndChecksThePicture) {
    Fixture f;
    f.WritePngs();
    f.Map("E", "0,0,0\n0,0,0\n", "-1,7,-1\n-1,-1,-1\n");
    const std::string before = Bytes(f.PropsCsv("E"));
    const BenchResult r = EditorBench::Run(f.Root(), "E", 3);
    ASSERT_EQ(r.error, "");
    EXPECT_EQ(r.doMs.size(), 3u);
    EXPECT_EQ(r.undoMs.size(), 3u);
    EXPECT_EQ(r.cellX, 1);
    EXPECT_EQ(r.cellY, 1);
    EXPECT_TRUE(r.checked);
    EXPECT_EQ(r.pixelsDiffer, 0u);
    EXPECT_EQ(Bytes(f.PropsCsv("E")), before);   // the real file
    const std::string report = EditorBench::Report(r);
    EXPECT_NE(report.find("E (3x2 cells"), std::string::npos) << report;
    EXPECT_NE(report.find("Do: median"), std::string::npos) << report;
    EXPECT_NE(report.find("the same as one drawn whole"), std::string::npos) << report;
}

TEST(EditorBenchTest, AMapWithNowhereToPutAWallSaysSo) {
    Fixture f;
    f.WritePngs();
    f.Map("F", "0\n", "-1\n");
    const BenchResult r = EditorBench::Run(f.Root(), "F", 1);
    EXPECT_NE(r.error.find("no empty cell"), std::string::npos) << r.error;
}

TEST(EditorBenchTest, PercentileIsTheNearestRank) {
    EXPECT_EQ(EditorBench::Percentile({5, 1, 3, 2, 4}, 0.5), 3);
    EXPECT_EQ(EditorBench::Percentile({5, 1, 3, 2, 4}, 0.95), 5);
    EXPECT_EQ(EditorBench::Percentile({7}, 0.95), 7);
    EXPECT_EQ(EditorBench::Percentile({}, 0.5), 0);
}
