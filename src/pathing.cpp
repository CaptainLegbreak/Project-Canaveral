#include "pathing.h"

#include <algorithm>
#include <queue>
#include <unordered_map>

namespace canaveral {

std::vector<int> findPath(const LevelElevation& level, int from, int to, int maxSteps,
                          const std::function<bool(int)>& occupied, bool toOccupiedOk) {
    HexGrid g;
    if (!g.validTile(from) || !g.validTile(to) || from == to) return {};
    const HexPos goal = g.posOf(to);
    struct Node {
        int f, g, tile;
        bool operator>(const Node& o) const { return f != o.f ? f > o.f : g < o.g; }
    };
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    std::unordered_map<int, int> cost, parent;
    cost[from] = 0;
    open.push({g.distance(g.posOf(from), goal), 0, from});
    while (!open.empty()) {
        const Node n = open.top();
        open.pop();
        if (n.tile == to) break;
        if (n.g != cost[n.tile] || n.g >= maxSteps) continue;
        for (int d = 0; d < kHexDirCount; ++d) {
            const HexPos p = g.neighbor(g.posOf(n.tile), static_cast<HexDir>(d));
            if (!g.contains(p)) continue;
            const int t = g.tileOf(p);
            if (level.block[t] & kBlockMove) continue;
            if (occupied && occupied(t) && !(t == to && toOccupiedOk)) continue;
            const int ng = n.g + 1;
            auto it = cost.find(t);
            if (it != cost.end() && it->second <= ng) continue;
            cost[t] = ng;
            parent[t] = n.tile;
            open.push({ng + g.distance(p, goal), ng, t});
        }
    }
    if (!parent.count(to)) return {};
    std::vector<int> path;
    for (int t = to; t != from; t = parent[t]) path.push_back(t);
    std::reverse(path.begin(), path.end());
    if (toOccupiedOk && occupied && occupied(to)) path.pop_back();
    return path;
}

}  // namespace canaveral
