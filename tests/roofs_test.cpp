#include "../src/roofs.h"

#include <cstdio>

using namespace canaveral;

int main() {
    int failures = 0;
    FalloutMap m;
    m.squares[0].assign(100 * 100, MapSquare{});
    // Two roofs: squares (10..12, 20..21) and (14, 20), with (13, 20) empty between them; an edge-marked square at
    // (12, 22) touching the first.
    for (int y = 20; y <= 21; ++y)
        for (int x = 10; x <= 12; ++x) m.squares[0][y * 100 + x].roof = 50;
    m.squares[0][20 * 100 + 14].roof = 50;
    m.squares[0][22 * 100 + 12].roof = 50;
    m.squares[0][22 * 100 + 12].roofFlags = 0x2;
    auto at = [](int sx, int sy) { return (2 * sy) * 200 + 2 * sx; };  // a hex on that square
    auto h = hiddenRoofs(m, 0, at(11, 21));
    int count = 0;
    for (bool b : h) count += b;
    if (count != 6) ++failures, std::printf("FAIL: expected the 6-square roof hidden, got %d\n", count);
    if (h[20 * 100 + 14]) ++failures, std::printf("FAIL: the separate roof was hidden\n");
    if (h[22 * 100 + 12]) ++failures, std::printf("FAIL: the edge square was hidden\n");
    if (!hiddenRoofs(m, 0, at(30, 30)).empty()) ++failures, std::printf("FAIL: outside, something was hidden\n");
    std::printf(failures ? "roofs: %d failures\n" : "roofs: all checks passed\n", failures);
    return failures ? 1 : 0;
}
