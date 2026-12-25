#pragma once
// The map's ground tiles, made once when a map loads (phase 37): the list the map's batch
// uploads to the GPU once and draws in a call or two, instead of a MapObject a tile that the
// map moved, culled and sorted every frame (40,000 of them on a 200x200 map). Pure: Map
// keeps one, MapRenderer draws it.
//
// Where each tile is on the screen must stay the float it always was: the map moves its
// things with every step (Map::Move: x += dx), and one offset added when drawing gives other
// floats after a walk, so other pixels (Camera says why). Every tile with the same starting x
// gets the same steps, so it has the same x all the time: the mesh keeps one x per column
// of tiles (and one y per row) and adds each step to those. A tile's place is its column's x
// and its row's y, the bits a MapObject of its own would have.
#include "MapCatalog.hpp"
#include "ViewCull.hpp"

#include <glm/vec2.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

struct GroundTile {
    int id = 0;
    int x = 0, y = 0;                // its cell
    std::size_t column = 0, row = 0;  // its place in Columns() and Rows()
    float z = 0.0f;                  // tiles.json's zIndex
    bool water = false;              // drawn as the map's one water animation is now
};

class MapGroundMesh {
public:
    // A z-group of the draw order: [first, end) of Order(), all at one z.
    struct Group {
        float z = 0.0f;
        std::size_t first = 0, end = 0;
    };
    using Range = std::pair<std::size_t, std::size_t>;   // [first, end) of Order()

    // The tiles of `ground` (rows of tile ids) that the catalog knows, row by row, where
    // MapLayout::Place puts them at the starting camera; cells holding `waterId` are water.
    static MapGroundMesh Build(const std::vector<std::vector<int>>& ground, const MapCatalog& catalog, int waterId);

    const std::vector<GroundTile>& Tiles() const { return m_Tiles; }
    bool Empty() const { return m_Tiles.empty(); }
    // Made by another Build (a map loaded again is another mesh); 0 for none.
    std::uint64_t Version() const { return m_Version; }

    // Where each column's and each row's tiles are on the screen now, smallest first.
    const std::vector<float>& Columns() const { return m_Columns; }
    const std::vector<float>& Rows() const { return m_Rows; }
    glm::vec2 At(const GroundTile& t) const { return {m_Columns[t.column], m_Rows[t.row]}; }
    // The map moves by (dx, dy) on the screen, as Map::Move moves everything on it.
    void Move(float dx, float dy);

    // Tiles() back to front, as MapDrawList::Build orders them (by z, then the one made last
    // first), in groups of one z.
    const std::vector<std::size_t>& Order() const { return m_Order; }
    const std::vector<Group>& Groups() const { return m_Groups; }

    // Which tiles are drawn this frame: those whose centre comes within `margin` of `view`
    // (ViewCull::InView, as each tile was culled), until the next Cull or ShowAll.
    void Cull(const ViewCull::ViewRect& view, float margin);
    // Every tile shown or none (Map::SetVisible), until the next Cull.
    void ShowAll(bool shown);
    bool Shown(const GroundTile& t) const;
    std::size_t ShownCount() const { return m_ShownCount; }
    // The part of group g's draw order that holds every tile shown: whole rows of tiles,
    // [first, end) of Order() (empty if none is shown). The other tiles in it are off the
    // screen (culled by a margin wider than a tile), so drawing them changes no pixel.
    Range ShownRange(std::size_t group) const;

private:
    std::uint64_t m_Version = 0;
    std::vector<GroundTile> m_Tiles;
    std::vector<float> m_Columns, m_Rows;
    std::vector<std::size_t> m_Order;
    std::vector<Group> m_Groups;
    // Per group, per row: the part of Order() its tiles in that row take (first > end: none).
    std::vector<std::vector<Range>> m_RowRanges;
    std::vector<int> m_PerCell;   // tiles in each (row, column): m_PerCell[row * columns + column]

    std::optional<bool> m_All;    // ShowAll's, until the next Cull
    std::vector<std::size_t> m_ShownColumns, m_ShownRows;
    std::vector<char> m_ColumnShown, m_RowShown;
    std::size_t m_ShownCount = 0;
};
