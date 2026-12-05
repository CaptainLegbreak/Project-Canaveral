// A Fallout map turned into the data the engine's level code works with: which hexes block walking, sight and shots,
// where the exits go, where the player starts, and the objects to place. Coordinates are given both as Fallout hex
// tiles and as the axial hexes the engine's world grid uses (docs/CANAVERAL_ENGINE.md, step 2).
//
// Hexes with no floor under them (the black past a map's ground) can't be walked.
// Blocking follows the original rules: only critters, scenery and walls block; an object flagged no-block never does;
// a multi-hex object also blocks the six hexes around it. Critters are left out of the static collision (they move)
// and listed with the other objects instead.
#pragma once

#include <cstdint>
#include <vector>

#include "falloutmap.h"
#include "hexgrid.h"
#include "mapobjects.h"

namespace canaveral {

enum ObjectFlags : uint32_t {
    kObjFlat = 0x8,
    kObjNoBlock = 0x10,
    kObjMultiHex = 0x800,
    kObjLightThru = 0x20000000,
    kObjShootThru = 0x80000000,
};

enum HexBlock : uint8_t {
    kBlockMove = 0x1,   // nothing can stand here
    kBlockSight = 0x2,  // light and line of sight stop here
    kBlockShot = 0x4,   // projectiles stop here
    kBlockVoid = 0x8,   // no ground here (also kBlockMove)
};

struct LevelExit {
    int tile = -1;         // where the exit grid sits
    int destMap = -1;      // map list index; Fallout 2 uses -2 for the world map
    int destTile = -1;
    int destElevation = 0;
    int destRotation = 0;
};

struct LevelElevation {
    bool present = false;
    std::vector<uint8_t> block;  // per Fallout hex tile (200 * 200), HexBlock bits
    std::vector<LevelExit> exits;
    std::vector<const MapObject*> critters;  // placed by the game, not part of the static collision
    std::vector<const MapObject*> scenery;   // walls and scenery (doors stay listed: they open)
    std::vector<const MapObject*> items;
};

struct Level {
    static constexpr int kHexWidth = HexGrid::kDefaultSize;
    static constexpr int kHexHeight = HexGrid::kDefaultSize;
    // The axial rectangle that holds every Fallout hex: q in [0, 200), r + kAxialROffset in [0, kAxialHeight).
    static constexpr int kAxialROffset = (kHexWidth + 1) / 2;
    static constexpr int kAxialHeight = kHexHeight + kAxialROffset;

    int entranceTile = 0;
    int entranceElevation = 0;
    int entranceRotation = 0;
    LevelElevation elevations[FalloutMap::kElevations];

    // The movement grid in axial coordinates, row-major over [kAxialHeight][kHexWidth]: 1 where the engine must not
    // walk (blocked, or outside Fallout's 200 x 200 hexes).
    std::vector<uint8_t> axialCollision(int elevation) const;
};

// Builds the level from a parsed map; the objects stay owned by `contents`, which must outlive the level.
Level buildLevel(const FalloutMap& map, const MapContents& contents);

}  // namespace canaveral
