// Path planning on a collision grid, as returned by bot_collision. No engine access.
#pragma once
#include <cstdint>

// Breadth-first search over an n x n grid of collision cells (0 unknown, 1 blocked, 2 free) from the
// centre cell (n / 2, n / 2). A cell is walkable when it and its 8 neighbours are free (one cell of
// clearance); diagonal steps may not cut corners. The search picks the reachable cell closest to the
// goal (gx, gy) (grid coordinates, may lie outside the grid) and writes the cell `lookahead` steps
// along the path to it into (*wx, *wy), or the last cell when the path is shorter.
// Returns false when no cell other than the start is reachable or the arguments are invalid.
bool path_next_waypoint(const uint8_t* cells, int n, int gx, int gy, int lookahead, int* wx, int* wy);
