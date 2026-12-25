#include "MapGroundMesh.hpp"

#include "MapLayout.hpp"

#include <algorithm>
#include <atomic>
#include <numeric>

namespace {

std::uint64_t NextVersion() {
    static std::atomic<std::uint64_t> last{0};
    return ++last;
}

// Where `value` is in `sorted` (it is there).
std::size_t IndexOf(const std::vector<float>& sorted, float value) {
    return static_cast<std::size_t>(std::lower_bound(sorted.begin(), sorted.end(), value) - sorted.begin());
}

}  // namespace

MapGroundMesh MapGroundMesh::Build(const std::vector<std::vector<int>>& ground, const MapCatalog& catalog, int waterId) {
    MapGroundMesh mesh;
    mesh.m_Version = NextVersion();
    std::vector<glm::vec2> starts;   // each tile's centre at the starting camera, as Map placed it
    for (std::size_t y = 0; y < ground.size(); ++y) {
        for (std::size_t x = 0; x < ground[y].size(); ++x) {
            const int id = ground[y][x];
            const CatalogEntry* tile = catalog.Find(id, true);
            if (!tile) continue;
            const WorldRect r = MapLayout::Place(*tile, static_cast<int>(x), static_cast<int>(y), 0, 0);
            GroundTile t;
            t.id = id;
            t.x = static_cast<int>(x);
            t.y = static_cast<int>(y);
            t.z = tile->baseZ;
            t.water = id == waterId;
            mesh.m_Tiles.push_back(t);
            starts.push_back({r.cx, r.cy});
        }
    }
    for (const glm::vec2& s : starts) {
        mesh.m_Columns.push_back(s.x);
        mesh.m_Rows.push_back(s.y);
    }
    for (auto* values : {&mesh.m_Columns, &mesh.m_Rows}) {
        std::sort(values->begin(), values->end());
        values->erase(std::unique(values->begin(), values->end()), values->end());
    }
    for (std::size_t i = 0; i < mesh.m_Tiles.size(); ++i) {
        mesh.m_Tiles[i].column = IndexOf(mesh.m_Columns, starts[i].x);
        mesh.m_Tiles[i].row = IndexOf(mesh.m_Rows, starts[i].y);
    }

    // MapDrawList::Build's order: the last made first, then a stable sort by z.
    mesh.m_Order.resize(mesh.m_Tiles.size());
    std::iota(mesh.m_Order.rbegin(), mesh.m_Order.rend(), std::size_t{0});
    std::stable_sort(mesh.m_Order.begin(), mesh.m_Order.end(),
                     [&](std::size_t a, std::size_t b) { return mesh.m_Tiles[a].z < mesh.m_Tiles[b].z; });
    for (std::size_t i = 0; i < mesh.m_Order.size(); ++i) {
        const float z = mesh.m_Tiles[mesh.m_Order[i]].z;
        if (mesh.m_Groups.empty() || mesh.m_Groups.back().z != z) mesh.m_Groups.push_back({z, i, i});
        mesh.m_Groups.back().end = i + 1;
    }
    const std::size_t rows = mesh.m_Rows.size(), columns = mesh.m_Columns.size();
    const Range none{mesh.m_Order.size(), 0};
    mesh.m_RowRanges.assign(mesh.m_Groups.size(), std::vector<Range>(rows, none));
    for (std::size_t g = 0; g < mesh.m_Groups.size(); ++g) {
        for (std::size_t i = mesh.m_Groups[g].first; i < mesh.m_Groups[g].end; ++i) {
            Range& r = mesh.m_RowRanges[g][mesh.m_Tiles[mesh.m_Order[i]].row];
            r.first = std::min(r.first, i);
            r.second = std::max(r.second, i + 1);
        }
    }
    mesh.m_PerCell.assign(rows * columns, 0);
    for (const GroundTile& t : mesh.m_Tiles) ++mesh.m_PerCell[t.row * columns + t.column];

    // A tile was drawn until the map first culled it.
    mesh.m_ColumnShown.assign(columns, 0);
    mesh.m_RowShown.assign(rows, 0);
    mesh.ShowAll(true);
    return mesh;
}

void MapGroundMesh::Move(float dx, float dy) {
    for (float& x : m_Columns) x += dx;
    for (float& y : m_Rows) y += dy;
}

void MapGroundMesh::Cull(const ViewCull::ViewRect& view, float margin) {
    m_All.reset();
    m_ShownColumns.clear();
    m_ShownRows.clear();
    for (std::size_t c = 0; c < m_Columns.size(); ++c) {
        m_ColumnShown[c] = ViewCull::InViewAcross(view, m_Columns[c], 0.0f, margin);
        if (m_ColumnShown[c]) m_ShownColumns.push_back(c);
    }
    for (std::size_t r = 0; r < m_Rows.size(); ++r) {
        m_RowShown[r] = ViewCull::InViewUp(view, m_Rows[r], 0.0f, margin);
        if (m_RowShown[r]) m_ShownRows.push_back(r);
    }
    m_ShownCount = 0;
    const std::size_t columns = m_Columns.size();
    for (const std::size_t r : m_ShownRows)
        for (const std::size_t c : m_ShownColumns) m_ShownCount += static_cast<std::size_t>(m_PerCell[r * columns + c]);
}

void MapGroundMesh::ShowAll(bool shown) {
    m_All = shown;
    m_ShownCount = shown ? m_Tiles.size() : 0;
}

bool MapGroundMesh::Shown(const GroundTile& t) const {
    if (m_All) return *m_All;
    return m_ColumnShown[t.column] && m_RowShown[t.row];
}

MapGroundMesh::Range MapGroundMesh::ShownRange(std::size_t group) const {
    const Group& g = m_Groups[group];
    if (m_All) return *m_All ? Range{g.first, g.end} : Range{g.first, g.first};
    Range shown{g.end, g.first};
    if (!m_ShownColumns.empty()) {
        for (const std::size_t r : m_ShownRows) {
            const Range& row = m_RowRanges[group][r];
            if (row.first >= row.second) continue;
            shown.first = std::min(shown.first, row.first);
            shown.second = std::max(shown.second, row.second);
        }
    }
    if (shown.first >= shown.second) return {g.first, g.first};
    return shown;
}
