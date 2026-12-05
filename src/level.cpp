#include "level.h"

namespace canaveral {

namespace {

bool blocksMovement(const MapObject& o) {
    ObjType t = pidType(o.pid);
    if (t != ObjType::Scenery && t != ObjType::Wall) return false;
    return (uint32_t(o.flags) & kObjNoBlock) == 0;
}

uint8_t blockBits(const MapObject& o) {
    uint8_t bits = kBlockMove;
    if ((uint32_t(o.flags) & kObjLightThru) == 0) bits |= kBlockSight;
    if ((uint32_t(o.flags) & kObjShootThru) == 0) bits |= kBlockShot;
    return bits;
}

}  // namespace

Level buildLevel(const FalloutMap& map, const MapContents& contents) {
    Level level;
    level.entranceTile = map.entranceTile;
    level.entranceElevation = map.entranceElevation;
    level.entranceRotation = map.entranceRotation;
    HexGrid grid;
    for (int e = 0; e < FalloutMap::kElevations; ++e) {
        LevelElevation& le = level.elevations[e];
        le.present = map.hasElevation[e];
        le.block.assign(grid.tileCount(), 0);
        // No ground: hexes over an empty floor square (the black past a map's edge) can't be walked.
        if (le.present && !map.squares[e].empty())
            for (int tile = 0; tile < grid.tileCount(); ++tile) {
                const HexPos p = grid.posOf(tile);
                if (map.squares[e][size_t(p.y / 2) * FalloutMap::kSquareSize + p.x / 2].floor <= 1)
                    le.block[tile] |= kBlockMove | kBlockVoid;
            }
        for (const MapObject& o : contents.objects[e]) {
            ObjType t = pidType(o.pid);
            if (t == ObjType::Misc) {
                int index = o.pid & 0xFFFFFF;
                if (index >= 0x10 && index <= 0x17 && o.extra.size() >= 4)
                    le.exits.push_back({o.tile, o.extra[0], o.extra[1], o.extra[2], o.extra[3]});
                continue;
            }
            if (t == ObjType::Critter) { le.critters.push_back(&o); continue; }
            if (t == ObjType::Item) { le.items.push_back(&o); continue; }
            if (t == ObjType::Scenery || t == ObjType::Wall) le.scenery.push_back(&o);
            if (!grid.validTile(o.tile) || !blocksMovement(o)) continue;
            uint8_t bits = blockBits(o);
            le.block[o.tile] |= bits;
            if (uint32_t(o.flags) & kObjMultiHex) {
                HexPos p = grid.posOf(o.tile);
                for (int d = 0; d < kHexDirCount; ++d) {
                    HexPos n = grid.neighbor(p, static_cast<HexDir>(d));
                    if (grid.contains(n)) le.block[grid.tileOf(n)] |= bits;
                }
            }
        }
    }
    return level;
}

std::vector<uint8_t> Level::axialCollision(int elevation) const {
    std::vector<uint8_t> out(size_t(kAxialHeight) * kHexWidth, 1);
    const LevelElevation& le = elevations[elevation];
    HexGrid grid;
    for (int tile = 0; tile < grid.tileCount(); ++tile) {
        AxialHex a = toAxial(grid.posOf(tile));
        int row = a.r + kAxialROffset;
        bool blocked = !le.present || (le.block[tile] & kBlockMove);
        out[size_t(row) * kHexWidth + a.q] = blocked ? 1 : 0;
    }
    return out;
}

}  // namespace canaveral
