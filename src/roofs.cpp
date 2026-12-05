#include "roofs.h"

namespace canaveral {

std::vector<bool> hiddenRoofs(const FalloutMap& map, int elevation, int playerTile) {
    constexpr int N = FalloutMap::kSquareSize;
    const auto& squares = map.squares[elevation];
    if (squares.empty() || playerTile < 0) return {};
    // Hex (x, y) lies on square (x / 2, y / 2).
    const int sx = (playerTile % 200) / 2, sy = (playerTile / 200) / 2;
    auto hasRoof = [&](int x, int y) { return squares[size_t(y) * N + x].roof > 1; };
    if (!hasRoof(sx, sy)) return {};
    std::vector<bool> hidden(size_t(N) * N, false);
    std::vector<int> stack{sy * N + sx};
    while (!stack.empty()) {
        const int s = stack.back();
        stack.pop_back();
        const int x = s % N, y = s / N;
        if (hidden[size_t(s)] || !hasRoof(x, y)) continue;
        if (squares[size_t(s)].roofFlags & 0x2) continue;  // an edge the fill stops at
        hidden[size_t(s)] = true;
        if (x > 0) stack.push_back(s - 1);
        if (x < N - 1) stack.push_back(s + 1);
        if (y > 0) stack.push_back(s - N);
        if (y < N - 1) stack.push_back(s + N);
    }
    return hidden;
}

}  // namespace canaveral
