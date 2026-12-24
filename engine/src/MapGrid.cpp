#include "MapGrid.hpp"

#include <algorithm>
#include <cctype>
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

namespace {

void StripCr(std::string& line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
}

// A whole number, allowing spaces around it; false for anything else ("5a", "").
bool ParseCell(const std::string& cell, int& value) {
    size_t a = 0, b = cell.size();
    while (a < b && std::isspace(static_cast<unsigned char>(cell[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(cell[b - 1]))) --b;
    if (a == b) return false;
    try {
        size_t used = 0;
        value = std::stoi(cell.substr(a, b - a), &used);
        return used == b - a;
    } catch (const std::exception&) {
        return false;
    }
}

}  // namespace

MapLayer LoadCsvChecked(const std::string& path, std::vector<CsvProblem>& problems) {
    std::ifstream file(path, std::ios::binary);
    if (file.is_open()) return ParseCsvChecked(file, problems);
    problems.push_back({0, 0, 0, "can't open " + path});
    return {};
}

MapLayer ParseCsvChecked(std::istream& file, std::vector<CsvProblem>& problems) {
    MapLayer data;
    std::string line;
    for (int n = 1; std::getline(file, line); ++n) {
        StripCr(line);
        std::vector<int> row;
        // The fields between the commas, as std::getline(..., ',') reads them:
        // nothing after a last comma, and none in an empty line.
        for (size_t start = 0, x = 0;; ++x) {   // start: where the field begins in the line
            const size_t comma = line.find(',', start);
            if (comma == std::string::npos && start == line.size()) break;
            const size_t end = comma == std::string::npos ? line.size() : comma;
            const std::string cell = line.substr(start, end - start);
            int value = -1;
            if (!ParseCell(cell, value)) {
                size_t a = 0, b = cell.size();
                while (a < b && std::isspace(static_cast<unsigned char>(cell[a]))) ++a;
                while (b > a && std::isspace(static_cast<unsigned char>(cell[b - 1]))) --b;
                // An empty cell is reported where it starts.
                problems.push_back({n, static_cast<int>(start + (a < b ? a : 0)) + 1, static_cast<int>(x), cell.substr(a, b - a)});
                value = -1;
            }
            row.push_back(value);
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
        data.push_back(std::move(row));
    }
    while (!data.empty() && data.back().empty()) data.pop_back();   // blank lines at the end
    return data;
}

int CellColumnInLine(const std::string& text, int x) {
    if (x < 0) return 0;
    std::string line = text;
    StripCr(line);
    size_t start = 0;
    for (int field = 0; field < x; ++field) {
        const size_t comma = line.find(',', start);
        if (comma == std::string::npos) return 0;
        start = comma + 1;
    }
    size_t end = line.find(',', start);
    if (end == std::string::npos) end = line.size();
    for (size_t i = start; i < end; ++i)
        if (!std::isspace(static_cast<unsigned char>(line[i]))) return static_cast<int>(i) + 1;
    return 0;
}

int CellColumn(const std::string& path, int x, int y) {
    if (y < 0) return 0;
    std::ifstream file(path, std::ios::binary);
    std::string line;
    for (int n = 0; std::getline(file, line); ++n)
        if (n == y) return CellColumnInLine(line, x);
    return 0;
}

}  // namespace MapGrid
