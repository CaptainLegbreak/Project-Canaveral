// Finding a way across a level's hexes: A* over the six neighbours, around blocked hexes and occupied ones.
#pragma once

#include <functional>
#include <vector>

#include "level.h"

namespace canaveral {

// The hexes from `from` (not included) to `to` (included), or empty when there is no way within `maxSteps`.
// `occupied` (optional) marks hexes standing critters hold; the goal may be occupied when `toOccupiedOk` (walking up
// to someone: the path stops next to them).
// With `orNearest`, a goal that can't be reached (a wall clicked, a crowd round it) gives the way to the reachable hex
// nearest it instead (Diablo II walks as close as it can), and standing critters only cost extra steps rather than
// blocking (the walker sidesteps or waits when one is really in the way).
std::vector<int> findPath(const LevelElevation& level, int from, int to, int maxSteps = 400,
                          const std::function<bool(int)>& occupied = nullptr, bool toOccupiedOk = false, bool orNearest = false);

}  // namespace canaveral
