// Finding a way across a level's hexes: A* over the six neighbours, around blocked hexes and occupied ones.
#pragma once

#include <functional>
#include <vector>

#include "level.h"

namespace canaveral {

// The hexes from `from` (not included) to `to` (included), or empty when there is no way within `maxSteps`.
// `occupied` (optional) marks hexes standing critters hold; the goal may be occupied when `toOccupiedOk` (walking up
// to someone: the path stops next to them).
std::vector<int> findPath(const LevelElevation& level, int from, int to, int maxSteps = 400,
                          const std::function<bool(int)>& occupied = nullptr, bool toOccupiedOk = false);

}  // namespace canaveral
