#include "pathing.h"

#include <algorithm>
#include <queue>
#include <unordered_map>

namespace canaveral {

std::vector<int> findPath(const LevelElevation& level, int from, int to, int maxSteps,
                          const std::function<bool(int)>& occupied, bool toOccupiedOk, bool orNearest) {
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
    int nearest = from, nearestD = g.distance(g.posOf(from), goal), expanded = 0;
    while (!open.empty()) {
        const Node n = open.top();
        open.pop();
        if (n.tile == to) break;
        const int hd = g.distance(g.posOf(n.tile), goal);
        if (hd < nearestD) nearestD = hd, nearest = n.tile;
        if (orNearest && ++expanded > 6000) break;  // enough looking: go as near as was found
        if (n.g != cost[n.tile] || n.g >= maxSteps) continue;
        for (int d = 0; d < kHexDirCount; ++d) {
            const HexPos p = g.neighbor(g.posOf(n.tile), static_cast<HexDir>(d));
            if (!g.contains(p)) continue;
            const int t = g.tileOf(p);
            if (level.block[t] & kBlockMove) continue;
            const bool held = occupied && occupied(t) && !(t == to && toOccupiedOk);
            if (held && !orNearest) continue;
            const int ng = n.g + (held ? 6 : 1);  // a critter in the way: around it if that is short, else through (wait)
            auto it = cost.find(t);
            if (it != cost.end() && it->second <= ng) continue;
            cost[t] = ng;
            parent[t] = n.tile;
            open.push({ng + g.distance(p, goal), ng, t});
        }
    }
    int end = to;
    if (!parent.count(to)) {
        if (!orNearest || nearest == from) return {};
        end = nearest;
    }
    std::vector<int> path;
    for (int t = end; t != from; t = parent[t]) path.push_back(t);
    std::reverse(path.begin(), path.end());
    if (end == to && toOccupiedOk && occupied && occupied(to)) path.pop_back();
    return path;
}

}  // namespace canaveral
