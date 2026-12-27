#pragma once

#include <functional>
#include <string>
#include <vector>

// Which cells somebody looks over: the one rule for the running game, the map preview and the
// story scripts. Nobody sees past a cell that isn't open.
namespace Sight {

struct Cell {
    int x = 0, y = 0;
    bool operator==(const Cell& o) const { return x == o.x && y == o.y; }
};

using Open = std::function<bool(int x, int y)>;

// The cells in front of somebody at x,y looking in `direction` ("Up", "Down", "Left", "Right", in
// any letters; anything else is Down, as npcs.json's default), nearest first: at most `range` of
// them, up to the first that isn't open.
std::vector<Cell> Cells(int x, int y, const std::string& direction, int range, const Open& open);

}  // namespace Sight
