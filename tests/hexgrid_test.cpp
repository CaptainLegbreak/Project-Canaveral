#include "../src/hexgrid.h"

#include <cstdio>
#include <queue>
#include <vector>

using namespace canaveral;

static int failures = 0;
#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (!(cond)) {                                      \
            ++failures;                                     \
            if (failures < 20) {                            \
                std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                std::printf(__VA_ARGS__);                   \
                std::printf("\n");                          \
            }                                               \
        }                                                   \
    } while (0)

int main() {
    HexGrid g;
    // Every neighbour is one step away, lies in its own direction on screen, and leads back the opposite way.
    for (int y = 1; y < 199; y += 7) {
        for (int x = 1; x < 199; x += 3) {
            HexPos p{x, y};
            for (int d = 0; d < kHexDirCount; ++d) {
                HexPos n = g.neighbor(p, static_cast<HexDir>(d));
                CHECK(g.distance(p, n) == 1, "distance (%d,%d)->(%d,%d) dir %d", x, y, n.x, n.y, d);
                CHECK(static_cast<int>(g.direction(p, n)) == d, "direction (%d,%d) dir %d got %d", x, y, d,
                      static_cast<int>(g.direction(p, n)));
                HexPos back = g.neighbor(n, static_cast<HexDir>((d + 3) % 6));
                CHECK(back == p, "opposite (%d,%d) dir %d", x, y, d);
            }
        }
    }
    // Distances agree with a breadth-first walk over the neighbours.
    HexGrid small(40, 40);
    for (int start = 0; start < small.tileCount(); start += 97) {
        std::vector<int> dist(small.tileCount(), -1);
        std::queue<int> q;
        dist[start] = 0;
        q.push(start);
        while (!q.empty()) {
            int t = q.front();
            q.pop();
            for (int d = 0; d < kHexDirCount; ++d) {
                HexPos n = small.neighbor(small.posOf(t), static_cast<HexDir>(d));
                if (!small.contains(n)) continue;
                int nt = small.tileOf(n);
                if (dist[nt] < 0) {
                    dist[nt] = dist[t] + 1;
                    q.push(nt);
                }
            }
        }
        for (int t = 0; t < small.tileCount(); ++t)
            CHECK(dist[t] == small.distance(small.posOf(start), small.posOf(t)), "bfs %d->%d: %d vs %d", start, t,
                  dist[t], small.distance(small.posOf(start), small.posOf(t)));
    }
    // Screen round trips: a hex's centre, and points well inside its box, map back to it.
    for (int y = 0; y < 200; y += 5) {
        for (int x = 0; x < 200; x += 5) {
            HexPos p{x, y};
            ScreenPos c = g.centerOnScreen(p);
            CHECK(g.fromScreen(c) == p, "centre (%d,%d)", x, y);
            for (int ox = -6; ox <= 6; ox += 6)
                for (int oy = -3; oy <= 3; oy += 3)
                    CHECK(g.fromScreen({c.x + ox, c.y + oy}) == p, "near centre (%d,%d) %+d %+d", x, y, ox, oy);
        }
    }
    // Hex centres never overlap: distinct hexes, distinct centres.
    CHECK(g.toScreen({0, 0}).x != g.toScreen({1, 0}).x || g.toScreen({0, 0}).y != g.toScreen({1, 0}).y, "overlap");
    // Walking stops at the edge.
    CHECK(g.step({0, 100}, HexDir::NE, 10).x == 0, "edge stop");
    // Axial coordinates: round trip, neighbours are the six square-grid steps, and the screen is linear.
    for (int y = 0; y < 200; y += 3)
        for (int x = 0; x < 200; x += 1) {
            const HexPos p{x, y};
            CHECK(fromAxial(toAxial(p)) == p, "axial round trip (%d,%d)", x, y);
            const ScreenPos a = g.toScreen(p), b = axialToScreen(toAxial(p));
            CHECK(a.x == b.x && a.y == b.y, "axial screen (%d,%d): %d,%d vs %d,%d", x, y, a.x, a.y, b.x, b.y);
            if (x > 0 && x < 199 && y > 0 && y < 199)
                for (int d = 0; d < kHexDirCount; ++d) {
                    const AxialHex n = toAxial(g.neighbor(p, static_cast<HexDir>(d))), s = axialStep(static_cast<HexDir>(d));
                    const AxialHex o = toAxial(p);
                    CHECK(n.q - o.q == s.q && n.r - o.r == s.r, "axial step (%d,%d) dir %d", x, y, d);
                }
        }
    std::printf(failures ? "hexgrid: %d failures\n" : "hexgrid: all checks passed\n", failures);
    return failures ? 1 : 0;
}
