#pragma once
// A map layer as read from CSV: rows of tile or prop IDs. No SDL, so the
// reading and bounds rules are tested without a window.
#include <string>
#include <vector>

using MapLayer = std::vector<std::vector<int>>;

namespace MapGrid {
// Reads a CSV layer (LF or CRLF line endings, read the same on every OS). A trailing comma adds no cell; a cell that isn't a number
// becomes 0 (reported to stderr). A missing file gives an empty layer.
MapLayer LoadCsv(const std::string& path);
// The cell at (x, y), or `outside` when the layer has no such cell. Each row is
// checked on its own, so ragged layers and empty ones are safe.
int CellAt(const MapLayer& layer, int x, int y, int outside);
// "" if every row has the same length, else which row differs.
std::string CheckRectangular(const MapLayer& layer);
}  // namespace MapGrid
