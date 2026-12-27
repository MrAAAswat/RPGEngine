#include "Sight.hpp"

#include <cctype>

namespace Sight {

std::vector<Cell> Cells(int x, int y, const std::string& direction, int range, const Open& open) {
    std::string way;
    for (const char c : direction) way += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const int dx = way == "left" ? -1 : way == "right" ? 1 : 0;
    const int dy = dx != 0 ? 0 : way == "up" ? -1 : 1;
    std::vector<Cell> cells;
    for (int i = 1; i <= range; ++i) {
        const Cell next{x + dx * i, y + dy * i};
        if (!open(next.x, next.y)) break;
        cells.push_back(next);
    }
    return cells;
}

}  // namespace Sight
