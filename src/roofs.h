// Which roof tiles to hide, the way Fallout does it: when the player stands on a square that has a roof, that roof
// and every roof square joined to it (side by side, up to a square marked as an edge) is hidden, so the player can
// see inside the building. Leaving the roof shows it again.
#pragma once

#include <vector>

#include "falloutmap.h"

namespace canaveral {

// One flag per square (100 * 100): true where the roof is hidden. Empty when the player's square has no roof.
std::vector<bool> hiddenRoofs(const FalloutMap& map, int elevation, int playerTile);

}  // namespace canaveral
