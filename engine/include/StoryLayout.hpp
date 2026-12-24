#pragma once
// Where each block of a StoryGraph goes, in whole cells: a column for how far
// along the story it is (the longest chain of arrows that leads to it) and a
// row inside its lane. Lanes are stacked top to bottom, each as tall as its
// fullest column. In a column the blocks are ordered to keep arrows short
// (the mean row of the blocks they are joined to), ties by id, so the same
// graph always gets the same cells, whatever order its file lists them in.
// An arrow that closes a circle (possible in a derived view) doesn't count.
#include "StoryGraph.hpp"

#include <map>
#include <string>
#include <vector>

struct StoryLayout {
    struct Cell {
        int column = 0, row = 0;   // row: from the top of the whole picture
        bool operator==(const Cell& o) const { return column == o.column && row == o.row; }
    };
    struct Band {
        std::string lane;   // StoryGraph::Lane::id
        int top = 0, rows = 0;
    };
    std::map<std::string, Cell> cells;   // node id -> cell
    std::vector<Band> bands;             // in the graph's lane order
    int columns = 0, rows = 0;

    static StoryLayout Arrange(const StoryGraph& graph);
};
