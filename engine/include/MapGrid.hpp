#pragma once
// A map layer as read from CSV: rows of tile or prop IDs. No SDL, so the
// reading and bounds rules are tested without a window.
#include <iosfwd>
#include <string>
#include <vector>

using MapLayer = std::vector<std::vector<int>>;

namespace MapGrid {
// Reads a CSV layer (LF or CRLF line endings, read the same on every OS). A trailing comma adds no cell; a cell that isn't a number
// becomes 0. A missing file gives an empty layer. Both are logged as errors, so a play script fails.
MapLayer LoadCsv(const std::string& path);
// The cell at (x, y), or `outside` when the layer has no such cell. Each row is
// checked on its own, so ragged layers and empty ones are safe.
int CellAt(const MapLayer& layer, int x, int y, int outside);
// "" if every row has the same length, else which row differs.
std::string CheckRectangular(const MapLayer& layer);

// A cell LoadCsvChecked couldn't read. line is 1-based (0: the file itself
// couldn't be opened); col is the 1-based character column; x the field index.
struct CsvProblem {
    int line = 0, col = 0, x = 0;
    std::string text;   // the cell as written, or why the file couldn't be read
};
// Like LoadCsv, but a cell that isn't a whole number becomes -1 (no tile, no
// prop) and is reported, and blank lines at the end of the file are not rows.
MapLayer LoadCsvChecked(const std::string& path, std::vector<CsvProblem>& problems);
// The same for text already read.
MapLayer ParseCsvChecked(std::istream& text, std::vector<CsvProblem>& problems);
// The 1-based column of field x's first non-space character on line y + 1, or 0 if there is none.
int CellColumn(const std::string& path, int x, int y);
// The same for one line of text.
int CellColumnInLine(const std::string& line, int x);
}  // namespace MapGrid
