#include "tacticsworld.h"

#include <algorithm>
#include <cmath>

namespace canaveral {

void TacticsWorld::groundAt(float fsx, float fsy, float* x, float* z) const {
    // Tactics: sx = 6 (x - z), sy = 3 (x + z) on the ground.
    const float sx = fsx + float(originX), sy = fsy + float(originY);
    *x = (sx / 6.0f + sy / 3.0f) / 2.0f;
    *z = (sy / 3.0f - sx / 6.0f) / 2.0f;
}

void TacticsWorld::hexToWorld(int tile, float* x, float* z) const {
    HexGrid g;
    const ScreenPos c = g.centerOnScreen(g.posOf(tile));
    groundAt(float(c.x), float(c.y), x, z);
}

TacticsWorld buildTacticsWorld(const TacticsMap& map, const std::vector<TacticsTileType>& types,
                               const std::vector<bool>& seeThrough, const std::vector<bool>& invisible) {
    TacticsWorld w;
    HexGrid g;
    // The map's middle on the hex grid's middle.
    int cx = 0, cy = 0;
    tacticsWorldToScreen(map.sizeX / 2, 0, map.sizeZ / 2, &cx, &cy);
    const ScreenPos mid = g.centerOnScreen(g.posOf(g.tileOf({g.width() / 2, g.height() / 2})));
    w.originX = cx - mid.x;
    w.originY = cy - mid.y;
    // Tiles bucketed by 8 x 8 units of ground.
    const int kCell = 8, cols = map.sizeX / kCell + 2, rows = map.sizeZ / kCell + 2;
    std::vector<std::vector<int>> cells(size_t(cols) * rows);
    for (size_t i = 0; i < map.placed.size(); ++i) {
        const TacticsBox& b = map.placed[i].box;
        for (int z = std::max(0, b.z / kCell); z <= std::min(rows - 1, std::max(0, b.ez - 1) / kCell); ++z)
            for (int x = std::max(0, b.x / kCell); x <= std::min(cols - 1, std::max(0, b.ex - 1) / kCell); ++x)
                cells[size_t(z) * cols + x].push_back(int(i));
    }
    auto typeOf = [&](int t) { return t < int(types.size()) ? types[size_t(t)] : TacticsTileType::Unknown; };
    w.ground.assign(size_t(g.tileCount()), -1);
    w.level.present = true;
    w.level.block.assign(size_t(g.tileCount()), uint8_t(kBlockVoid | kBlockMove));
    for (int tile = 0; tile < g.tileCount(); ++tile) {
        float x, z;
        w.hexToWorld(tile, &x, &z);
        if (x < 0 || z < 0 || x >= map.sizeX || z >= map.sizeZ) continue;
        const int cell = std::min(rows - 1, int(z) / kCell) * cols + std::min(cols - 1, int(x) / kCell);
        // The ground: the lowest floor under the middle (upper floors and roofs above it are for later).
        int ground = -1;
        for (int i : cells[size_t(cell)]) {
            const TacticsMap::Placed& p = map.placed[size_t(i)];
            if (typeOf(p.tile) != TacticsTileType::Floor) continue;
            if (x >= p.box.x && x < p.box.ex && z >= p.box.z && z < p.box.ez)
                ground = ground < 0 ? p.box.ey : std::min(ground, p.box.ey);
        }
        if (ground < 0) continue;
        w.ground[size_t(tile)] = ground;
        uint8_t block = 0;
        // Something in the way at chest height round the middle.
        const float probe[5][2] = {{0, 0}, {-1.5f, 0}, {1.5f, 0}, {0, -1.5f}, {0, 1.5f}};
        for (int i : cells[size_t(cell)]) {
            const TacticsMap::Placed& p = map.placed[size_t(i)];
            const TacticsTileType t = typeOf(p.tile);
            if (t == TacticsTileType::Floor || t == TacticsTileType::Roof) continue;
            if (p.box.y > ground + 3 || p.box.ey <= ground + 3) continue;
            bool covers = false;
            for (const auto& d : probe) {
                const float px = x + d[0], pz = z + d[1];
                covers |= px >= p.box.x && px < p.box.ex && pz >= p.box.z && pz < p.box.ez;
            }
            if (!covers) continue;
            block |= kBlockMove | kBlockShot;
            const bool clear = (size_t(p.tile) < seeThrough.size() && seeThrough[size_t(p.tile)]) ||
                               (size_t(p.tile) < invisible.size() && invisible[size_t(p.tile)]);
            if (!clear) block |= kBlockSight;
        }
        w.level.block[size_t(tile)] = block;
    }
    return w;
}

int tacticsDirFor(HexDir d) {
    HexGrid g;
    const HexPos a{100, 100};
    const ScreenPos p = g.centerOnScreen(a), q = g.centerOnScreen(g.neighbor(a, d));
    const double angle = std::atan2(double(p.y - q.y), double(q.x - p.x)) * 180.0 / 3.14159265358979;  // 0 right, 90 up
    const int step = int(std::lround(angle / 45.0));
    return ((3 + step) % 8 + 8) % 8;
}

}  // namespace canaveral
