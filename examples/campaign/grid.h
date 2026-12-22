// A rectangle of map cells and the searches the campaign runs on it. Pure code: no engine access, unit tested.
#pragma once
#include <cstdint>
#include <functional>
#include <vector>

struct Cell {
    int x = 0, y = 0;
    bool operator==(const Cell& o) const { return x == o.x && y == o.y; }
};
double distance(Cell a, Cell b);

// Cells as bot_collision and bot_level_map write them: 0 unknown, 1 blocked, 2 free. Positions are engine coordinates.
class Grid {
public:
    Grid() = default;
    Grid(int x0, int y0, int w, int h) : x0_(x0), y0_(y0), w_(w), h_(h), cells_((size_t)w * h, 0) {}

    bool empty() const { return cells_.empty(); }
    bool contains(Cell c) const { return c.x >= x0_ && c.y >= y0_ && c.x < x0_ + w_ && c.y < y0_ + h_; }
    uint8_t at(Cell c) const { return !contains(c) ? 0 : !avoided_.empty() && avoids(c) ? 1 : cells_[index(c)]; }
    // Counts the cell and its neighbours as blocked, whatever is merged later, until forgive(): something the map does not
    // show stands there.
    void avoid(Cell c) { avoided_.push_back(c); }
    void forgive() { avoided_.clear(); }
    void set(Cell c, uint8_t v) {
        if (contains(c)) cells_[index(c)] = v;
    }
    // Copies the known cells of a w x h block over this grid (what was read later wins).
    void merge(int x0, int y0, int w, int h, const uint8_t* cells);
    void merge(const Grid& other) { merge(other.x0_, other.y0_, other.w_, other.h_, other.cells_.data()); }
    // True when the cell and its 8 neighbours are free: the character fits without brushing a wall.
    bool roomy(Cell c) const;
    // True when no blocked or unknown cell lies on the segment: a shot from a to b passes.
    bool clearLine(Cell a, Cell b) const;

    // Shortest walk from `from` to the nearest cell that satisfies `goal` (the start excluded from the result). With `thin`
    // the walk may brush walls. Empty when there is none.
    std::vector<Cell> path(Cell from, const std::function<bool(Cell)>& goal, bool thin) const;

    // Walk (it may brush walls) to the reachable cell nearest to `to`.
    std::vector<Cell> pathTowards(Cell from, Cell to) const;

    int x0() const { return x0_; }
    int y0() const { return y0_; }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    size_t index(Cell c) const { return (size_t)(c.y - y0_) * w_ + (c.x - x0_); }
    bool avoids(Cell c) const {
        for (const Cell& a : avoided_)
            if (c.x >= a.x - 1 && c.x <= a.x + 1 && c.y >= a.y - 1 && c.y <= a.y + 1) return true;
        return false;
    }
    int x0_ = 0, y0_ = 0, w_ = 0, h_ = 0;
    std::vector<uint8_t> cells_;
    std::vector<Cell> avoided_;
};

// The farthest point of the path, at most `reach` cells away, that a straight run from `from` gets to.
Cell nextStride(const Grid& g, Cell from, const std::vector<Cell>& path, int reach);

// Which parts of a level were looked at, in blocks of kBlock x kBlock cells. Drives the exploration.
class SeenMap {
public:
    static const int kBlock = 10;
    SeenMap() = default;
    explicit SeenMap(const Grid& g);
    void look(Cell from, int radius);  // every block whose centre is within the radius counts as seen
    bool seen(Cell c) const;

private:
    int x0_ = 0, y0_ = 0, w_ = 0, h_ = 0;
    std::vector<uint8_t> seen_;
};
