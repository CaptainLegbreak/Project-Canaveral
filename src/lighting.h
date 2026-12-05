// Fallout's lighting: every hex has a light level from 0 to 65536. The map's ambient level (the time of day) sets the
// floor of it; objects that give off light (lamps, fires, glowing things: the lighting flag and an intensity) add to
// the hexes around them, fading by an equal step per hex out to their radius (at most 8), and their light stops at
// walls and scenery it cannot pass. A hex's level is the larger of the ambient and the sum of what reaches it.
//
// The fade (intensity, minus (intensity - 655) / (radius + 1) per hex) is Fallout's. Which hexes the light reaches is
// Canaveral's own rule: a hex is lit when the hex line from the light to it crosses no light-blocking hex on the way
// (the blocking hex itself is lit, so walls light up on the side facing the lamp).
#pragma once

#include <cstdint>
#include <vector>

#include "level.h"
#include "mapobjects.h"

namespace canaveral {

constexpr int kLightMax = 65536;
constexpr int kLightMin = kLightMax / 4;  // the darkest the ambient goes (night)
constexpr uint32_t kObjLighting = 0x20;  // the object gives off light

struct LightMap {
    int ambient = kLightMax;
    std::vector<int> added;  // per hex tile, the sum of the lights reaching it (may pass kLightMax)

    // The light level the game draws a hex with.
    int at(int tile) const;
};

// Lights one elevation. `level` gives which hexes stop light (null: nothing does).
LightMap computeLights(const MapContents& contents, int elevation, const LevelElevation* level, int ambient);

// The hexes on the line from a to b, both included, by Fallout's tile numbers; -1 where the line runs off the grid.
std::vector<int> hexLine(int fromTile, int toTile);

}  // namespace canaveral
