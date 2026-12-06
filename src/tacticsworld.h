// A Fallout Tactics map as a place Canaveral's real-time combat can run (skirmish.h works on Fallout's 200 x 200 hex
// grid): each hex is laid on the Tactics map at the same size on screen (a hex 32 pixels across, Tactics' tiles at
// their own scale), its ground is the top of the lowest floor under it, and it is blocked where a wall or object stands in
// the way of walking (and of sight and shots unless it can be seen through) or where there is no floor. The fight
// runs on the hexes; Tactics' characters are drawn where the hexes lie on the map, in its drawing order.
#pragma once

#include <vector>

#include "hexgrid.h"
#include "level.h"
#include "tactics.h"

namespace canaveral {

struct TacticsWorld {
    int originX = 0, originY = 0;  // a Fallout screen position plus this is the Tactics screen position
    std::vector<int> ground;       // per hex: the floor's height there, -1 for none
    LevelElevation level;          // the blocked hexes, for the fight
    // A Fallout screen position (HexGrid's) as a point on the Tactics ground (y = 0).
    void groundAt(float fsx, float fsy, float* x, float* z) const;
    // A hex's middle on the Tactics ground.
    void hexToWorld(int tile, float* x, float* z) const;
    int groundOf(int tile) const { return tile >= 0 && size_t(tile) < ground.size() ? ground[size_t(tile)] : -1; }
};

// `seeThrough`: per tile kind (TacticsMap::tiles), whether it lets sight through; `invisible`: Tactics' invisible
// blocking tiles (they stop walking but aren't drawn).
TacticsWorld buildTacticsWorld(const TacticsMap& map, const std::vector<TacticsTileType>& types,
                               const std::vector<bool>& seeThrough, const std::vector<bool>& invisible);

// Tactics' eight directions for one of Fallout's six hex directions (the sprite's direction index, clockwise on
// screen: 0 faces the upper left, 1 up, 2 the upper right, 3 right, 4 the lower right, 5 down, 6 the lower left, 7 left;
// read from the sprites themselves).
int tacticsDirFor(HexDir d);

}  // namespace canaveral
