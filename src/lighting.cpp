#include "lighting.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace canaveral {

int LightMap::at(int tile) const {
    int v = (tile >= 0 && size_t(tile) < added.size()) ? added[tile] : 0;
    return std::max(ambient, std::min(v, kLightMax));
}

std::vector<int> hexLine(int fromTile, int toTile) {
    HexGrid grid;
    const AxialHex a = toAxial(grid.posOf(fromTile)), b = toAxial(grid.posOf(toTile));
    const int dq = b.q - a.q, dr = b.r - a.r;
    const int n = (std::abs(dq) + std::abs(dr) + std::abs(dq + dr)) / 2;
    std::vector<int> out;
    out.reserve(n + 1);
    for (int i = 0; i <= n; ++i) {
        // Cube coordinates along the line, nudged off the edges between hexes so ties break the same way each time.
        const double t = n ? double(i) / n : 0.0;
        const double q = a.q + dq * t + 1e-6, r = a.r + dr * t + 2e-6, s = -q - r;
        double rq = std::round(q), rr = std::round(r), rs = std::round(s);
        const double eq = std::fabs(rq - q), er = std::fabs(rr - r), es = std::fabs(rs - s);
        if (eq > er && eq > es) rq = -rr - rs;
        else if (er > es) rr = -rq - rs;
        const HexPos p = fromAxial({int(rq), int(rr)});
        out.push_back(grid.contains(p) ? grid.tileOf(p) : -1);  // -1: the line runs off the grid here
    }
    return out;
}

LightMap computeLights(const MapContents& contents, int elevation, const LevelElevation* level, int ambient) {
    HexGrid grid;
    LightMap lm;
    lm.ambient = std::clamp(ambient, 0, kLightMax);
    lm.added.assign(grid.tileCount(), 0);
    for (const MapObject& o : contents.objects[elevation]) {
        if (o.lightIntensity <= 0 || !(uint32_t(o.flags) & kObjLighting) || (o.flags & 0x01) || !grid.validTile(o.tile))
            continue;
        const int radius = std::clamp(int(o.lightRadius), 0, 8);
        const int intensity = std::min(int(o.lightIntensity), kLightMax);
        const int step = (intensity - 655) / (radius + 1);
        const AxialHex c = toAxial(grid.posOf(o.tile));
        for (int dq = -radius; dq <= radius; ++dq)
            for (int dr = std::max(-radius, -dq - radius); dr <= std::min(radius, -dq + radius); ++dr) {
                const HexPos p = fromAxial({c.q + dq, c.r + dr});
                if (!grid.contains(p)) continue;
                const int tile = grid.tileOf(p);
                const int d = (std::abs(dq) + std::abs(dr) + std::abs(dq + dr)) / 2;
                if (d > 0 && level) {
                    const std::vector<int> line = hexLine(o.tile, tile);
                    bool blocked = false;
                    for (size_t i = 1; i + 1 < line.size() && !blocked; ++i)
                        blocked = line[i] < 0 || (level->block[size_t(line[i])] & kBlockSight) != 0;
                    if (blocked) continue;
                }
                lm.added[tile] += intensity - d * step;
            }
    }
    return lm;
}

}  // namespace canaveral
