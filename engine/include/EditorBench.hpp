#pragma once
// How long the map editor takes from an edit to the new picture (--map-view
// MAP --bench N): the real path (MapViewerModel::Do and Undo: write the CSV,
// rebuild the scene, redraw) on a copy of the game's maps and data, so the
// real files are never touched. Its images are read from the real folder.
#include <string>
#include <vector>

struct BenchResult {
    std::string map;
    int sceneW = 0, sceneH = 0;
    size_t sprites = 0;
    int pictureW = 0, pictureH = 0;
    int cellX = -1, cellY = -1;          // where the wall went
    std::vector<double> doMs, undoMs;    // one per round, in milliseconds
    int partDo = 0, partUndo = 0;        // how many drew only the part that changed
    bool checked = false;                // the last edit's picture was compared with one drawn whole
    size_t pixelsDiffer = 0;             // how many of its pixels differed from that one (should be 0)
    std::string error;                   // "" if it ran
};

namespace EditorBench {

// `rounds` times: a wall on one empty walkable cell of `map` (MapEditor::PaintWalls,
// MapViewerModel::Do) and its undo, each timed with the rebuild and the redraw.
// Then the picture after one more edit is compared with the whole picture drawn again.
BenchResult Run(const std::string& resourceRoot, const std::string& map, int rounds);

// The value below which a share `p` (0..1) of the times lie: p = 0.5 is the
// median, 0.95 the 95th percentile (the nearest rank, so one of the times).
double Percentile(std::vector<double> times, double p);

// "NTUT (50x67 cells, 3702 sprites, picture 827x1214): Do median 61.0 p95 70.2 max 75.0 ms; Undo ...".
std::string Report(const BenchResult& result);

}  // namespace EditorBench
