#include "MapGrid.hpp"

#include <fstream>
#include <iostream>
#include <sstream>

namespace MapGrid {

MapLayer LoadCsv(const std::string& path) {
    MapLayer data;
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "ERROR: Could not open map file at " << path << "!\n";
        return data;
    }
    std::string line;
    while (std::getline(file, line)) {
        // Files with Windows line endings keep a '\r' here on Linux (Windows
        // strips it); without this a trailing comma or a blank line became an
        // extra 0 cell on Linux only.
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<int> row;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) {
            try {
                row.push_back(std::stoi(cell));
            } catch (const std::exception& e) {
                std::cerr << path << ": bad CSV value '" << cell << "' at row " << data.size() << ": " << e.what()
                          << "\n";
                row.push_back(0);
            }
        }
        data.push_back(row);
    }
    return data;
}

int CellAt(const MapLayer& layer, int x, int y, int outside) {
    if (y < 0 || y >= (int)layer.size()) return outside;
    const auto& row = layer[y];
    if (x < 0 || x >= (int)row.size()) return outside;
    return row[x];
}

std::string CheckRectangular(const MapLayer& layer) {
    for (size_t y = 1; y < layer.size(); ++y)
        if (layer[y].size() != layer[0].size())
            return "row " + std::to_string(y) + " has " + std::to_string(layer[y].size()) + " cells, row 0 has " +
                   std::to_string(layer[0].size());
    return "";
}

}  // namespace MapGrid
