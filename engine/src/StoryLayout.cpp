#include "StoryLayout.hpp"

#include <algorithm>
#include <cstdint>
#include <set>

namespace {

struct Graph {
    std::vector<std::string> ids;               // sorted
    std::vector<std::vector<size_t>> out, in;   // arrows that count, by index
};

// The nodes and arrows by index, without the arrows that close a circle:
// followed from each node in id order, an arrow back to a node still being
// followed is left out.
Graph Index(const StoryGraph& g) {
    Graph out;
    for (const auto& n : g.nodes) out.ids.push_back(n.id);
    std::sort(out.ids.begin(), out.ids.end());
    out.ids.erase(std::unique(out.ids.begin(), out.ids.end()), out.ids.end());
    auto at = [&](const std::string& id) {
        const auto it = std::lower_bound(out.ids.begin(), out.ids.end(), id);
        return it != out.ids.end() && *it == id ? static_cast<size_t>(it - out.ids.begin()) : out.ids.size();
    };
    const size_t n = out.ids.size();
    std::vector<std::vector<size_t>> all(n);
    for (const auto& e : g.edges) {
        const size_t a = at(e.from), b = at(e.to);
        if (a < n && b < n && a != b) all[a].push_back(b);
    }
    for (auto& list : all) {
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
    }
    out.out.assign(n, {});
    out.in.assign(n, {});
    std::vector<int> state(n, 0);   // 0 new, 1 being followed, 2 done
    for (size_t root = 0; root < n; ++root) {
        if (state[root]) continue;
        std::vector<std::pair<size_t, size_t>> stack{{root, 0}};   // node, next arrow
        state[root] = 1;
        while (!stack.empty()) {
            auto& [node, next] = stack.back();
            if (next == all[node].size()) {
                state[node] = 2;
                stack.pop_back();
                continue;
            }
            const size_t to = all[node][next++];
            if (state[to] == 1) continue;   // closes a circle
            out.out[node].push_back(to);
            out.in[to].push_back(node);
            if (state[to] == 0) {
                state[to] = 1;
                stack.push_back({to, 0});
            }
        }
    }
    return out;
}

}  // namespace

StoryLayout StoryLayout::Arrange(const StoryGraph& graph) {
    StoryLayout layout;
    const Graph g = Index(graph);
    const size_t n = g.ids.size();
    if (n == 0) return layout;

    // Columns: the longest chain of arrows that leads to each node.
    std::vector<int> column(n, 0);
    std::vector<size_t> waiting(n);
    std::set<size_t> ready;
    for (size_t i = 0; i < n; ++i)
        if ((waiting[i] = g.in[i].size()) == 0) ready.insert(i);
    while (!ready.empty()) {
        const size_t i = *ready.begin();
        ready.erase(ready.begin());
        for (const size_t to : g.out[i]) {
            column[to] = std::max(column[to], column[i] + 1);
            if (--waiting[to] == 0) ready.insert(to);
        }
    }

    // Lanes, in the graph's order; a node whose lane isn't listed goes in one more, last.
    std::vector<std::string> lanes;
    for (const auto& l : graph.lanes) lanes.push_back(l.id);
    std::vector<size_t> lane(n, 0);
    bool extra = false;
    for (const auto& node : graph.nodes) {
        const size_t i = static_cast<size_t>(std::lower_bound(g.ids.begin(), g.ids.end(), node.id) - g.ids.begin());
        const auto it = std::find(lanes.begin(), lanes.end(), node.lane);
        lane[i] = static_cast<size_t>(it - lanes.begin());
        extra = extra || it == lanes.end();
    }
    if (extra) lanes.push_back("");   // the extra lane gets the id "", like StoryGraph's "No quest"
    int columns = 0;
    for (const int c : column) columns = std::max(columns, c + 1);

    // Each lane's columns, first in id order, then ordered by the mean row of
    // the blocks they are joined to: sweeps to the right (what leads to them)
    // and back (what they lead to).
    std::vector<std::vector<std::vector<size_t>>> cells(lanes.size(), std::vector<std::vector<size_t>>(columns));
    for (size_t i = 0; i < n; ++i) cells[lane[i]][static_cast<size_t>(column[i])].push_back(i);
    std::vector<int64_t> row(n, 0);
    auto number = [&] {
        for (const auto& laneCells : cells)
            for (const auto& list : laneCells)
                for (size_t k = 0; k < list.size(); ++k) row[list[k]] = static_cast<int64_t>(k);
    };
    number();
    auto order = [&](std::vector<size_t>& list, bool forward) {
        struct Key {
            int64_t sum = 0, count = 0;   // the mean row of its neighbours in the lane: sum / count
            size_t node = 0;
        };
        std::vector<Key> keys;
        for (const size_t i : list) {
            Key k{0, 0, i};
            for (const size_t j : forward ? g.in[i] : g.out[i])
                if (lane[j] == lane[i]) {
                    k.sum += row[j];
                    ++k.count;
                }
            if (k.count == 0) {   // nothing to go by: where it is now
                k.sum = row[i];
                k.count = 1;
            }
            keys.push_back(k);
        }
        std::stable_sort(keys.begin(), keys.end(), [&](const Key& a, const Key& b) {
            const int64_t l = a.sum * b.count, r = b.sum * a.count;
            if (l != r) return l < r;
            if (row[a.node] != row[b.node]) return row[a.node] < row[b.node];
            return g.ids[a.node] < g.ids[b.node];
        });
        for (size_t k = 0; k < keys.size(); ++k) list[k] = keys[k].node;
    };
    for (int sweep = 0; sweep < 4; ++sweep) {
        const bool forward = sweep % 2 == 0;
        for (auto& laneCells : cells)
            for (int c = forward ? 1 : columns - 2; forward ? c < columns : c >= 0; c += forward ? 1 : -1) {
                order(laneCells[static_cast<size_t>(c)], forward);
                for (size_t k = 0; k < laneCells[static_cast<size_t>(c)].size(); ++k)
                    row[laneCells[static_cast<size_t>(c)][k]] = static_cast<int64_t>(k);
            }
    }

    // Lanes stacked top to bottom, each as tall as its fullest column.
    int top = 0;
    for (size_t l = 0; l < lanes.size(); ++l) {
        int rows = 0;
        for (const auto& list : cells[l]) rows = std::max(rows, static_cast<int>(list.size()));
        if (rows == 0) continue;
        layout.bands.push_back({lanes[l], top, rows});
        for (int c = 0; c < columns; ++c) {
            const auto& list = cells[l][static_cast<size_t>(c)];
            for (size_t k = 0; k < list.size(); ++k) layout.cells[g.ids[list[k]]] = {c, top + static_cast<int>(k)};
        }
        top += rows;
    }
    layout.columns = columns;
    layout.rows = top;
    return layout;
}
