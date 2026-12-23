#include "grid.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

double distance(Cell a, Cell b) { return std::hypot(a.x - b.x, a.y - b.y); }

void Grid::merge(int x0, int y0, int w, int h, const uint8_t* cells) {
    for (int y = std::max(y0, y0_); y < std::min(y0 + h, y0_ + h_); y++)
        for (int x = std::max(x0, x0_); x < std::min(x0 + w, x0_ + w_); x++)
            if (const uint8_t v = cells[(size_t)(y - y0) * w + (x - x0)]) cells_[index({x, y})] = v;
}

bool Grid::roomy(Cell c) const {
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (at({c.x + dx, c.y + dy}) != 2) return false;
    return true;
}

bool Grid::clearLine(Cell a, Cell b) const {
    const int n = std::max(std::abs(b.x - a.x), std::abs(b.y - a.y));
    for (int i = 1; i < n; i++)
        if (at({a.x + (b.x - a.x) * i / n, a.y + (b.y - a.y) * i / n}) != 2) return false;
    return true;
}

std::vector<Cell> Grid::path(Cell from, const std::function<bool(Cell)>& goal, bool thin) const {
    std::vector<Cell> out;
    if (!contains(from)) return out;
    std::vector<int32_t> parent(cells_.size(), -2);
    std::vector<Cell> queue;
    queue.push_back(from);
    parent[index(from)] = -1;
    const auto walkable = [&](Cell c) { return thin ? at(c) == 2 : roomy(c) || (distance(c, from) < 4 && at(c) == 2); };
    // Straight neighbours first: the paths keep to straight lines when there is a choice.
    static const int dirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    for (size_t head = 0; head < queue.size(); head++) {
        const Cell c = queue[head];
        if (head && goal(c)) {
            for (int32_t i = (int32_t)index(c); parent[i] != -1; i = parent[i]) out.push_back({x0_ + i % w_, y0_ + i / w_});
            std::reverse(out.begin(), out.end());
            return out;
        }
        for (const auto& d : dirs) {
            const Cell n{c.x + d[0], c.y + d[1]};
            if (!contains(n) || parent[index(n)] != -2 || !walkable(n)) continue;
            if (d[0] && d[1] && (at({c.x + d[0], c.y}) != 2 || at({c.x, c.y + d[1]}) != 2)) continue;  // no corner cutting
            parent[index(n)] = (int32_t)index(c);
            queue.push_back(n);
        }
    }
    return out;
}

std::vector<Cell> Grid::pathTowards(Cell from, Cell to) const {
    Cell best = from;
    path(
        from,
        [&](Cell c) {
            if (distance(c, to) < distance(best, to)) best = c;
            return false;
        },
        true);
    return path(from, [&](Cell c) { return c == best; }, true);
}

Cell nextStride(const Grid& g, Cell from, const std::vector<Cell>& path, int reach) {
    Cell best = path.empty() ? from : path.front();
    for (const Cell& c : path) {
        if (distance(from, c) > reach || !g.clearLine(from, c)) break;
        best = c;
    }
    return best;
}

SeenMap::SeenMap(const Grid& g)
    : x0_(g.x0()), y0_(g.y0()), w_(g.width() / kBlock + 1), h_(g.height() / kBlock + 1), seen_((size_t)w_ * h_, 0) {}

void SeenMap::look(Cell from, int radius) {
    for (int j = 0; j < h_; j++)
        for (int i = 0; i < w_; i++)
            if (distance(from, {x0_ + i * kBlock + kBlock / 2, y0_ + j * kBlock + kBlock / 2}) <= radius) seen_[(size_t)j * w_ + i] = 1;
}

bool SeenMap::seen(Cell c) const {
    const int i = (c.x - x0_) / kBlock, j = (c.y - y0_) / kBlock;
    return c.x < x0_ || c.y < y0_ || i >= w_ || j >= h_ || seen_[(size_t)j * w_ + i];
}
