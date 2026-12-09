#include "pathing.h"

#include <vector>

bool path_next_waypoint(const uint8_t* cells, int n, int gx, int gy, int lookahead, int* wx, int* wy) {
    if (!cells || !wx || !wy || n < 3 || lookahead < 1) return false;
    const auto walkable = [&](int i, int j) {
        if (i < 1 || j < 1 || i >= n - 1 || j >= n - 1) return false;
        for (int dj = -1; dj <= 1; dj++)
            for (int di = -1; di <= 1; di++)
                if (cells[(j + dj) * n + i + di] != 2) return false;
        return true;
    };
    // Reused between calls: the example bot plans every few ticks on a 260 x 260 grid.
    static std::vector<int> parent, queue, path;
    const size_t cellsCount = (size_t)n * n;
    parent.assign(cellsCount, -2);
    queue.resize(cellsCount);
    const int start = (n / 2) * n + n / 2;
    int head = 0, tail = 0, best = start;
    long bestDist = -1;
    queue[tail++] = start;
    parent[start] = -1;
    while (head < tail) {
        const int cur = queue[head++], ci = cur % n, cj = cur / n;
        const long dx = ci - gx, dy = cj - gy, d = dx * dx + dy * dy;
        if (bestDist < 0 || d < bestDist) { bestDist = d; best = cur; }
        for (int dj = -1; dj <= 1; dj++)
            for (int di = -1; di <= 1; di++) {
                if (!di && !dj) continue;
                const int ni = ci + di, nj = cj + dj, next = nj * n + ni;
                if (!walkable(ni, nj) || parent[next] != -2) continue;
                if (di && dj && (!walkable(ci + di, cj) || !walkable(ci, cj + dj))) continue;  // no corner cutting
                parent[next] = cur;
                queue[tail++] = next;
            }
    }
    if (best == start) return false;
    path.clear();
    for (int c = best; c != -1; c = parent[c]) path.push_back(c);  // goal ... start
    int idx = (int)path.size() - 1 - lookahead;
    if (idx < 0) idx = 0;
    *wx = path[idx] % n;
    *wy = path[idx] / n;
    return true;
}
