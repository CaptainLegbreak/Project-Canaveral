// How a unique looks: Diablo II mostly draws a unique with its base item's picture in other colours, and Canaveral does
// the same with Fallout 2's art (the owner's ruling). Each unique gets a finish (gold, chrome, gunmetal, ember,
// toxic, arc blue, matte black, rust, copper, ivory) from its name and powers, and the finish recolours its base's
// inventory and ground art within Fallout's own palette, so the result stays in the game's style. The art itself is
// read from the player's install when drawn; nothing is stored.
#pragma once

#include <array>
#include <cstdint>

#include "frm.h"
#include "loot.h"

namespace canaveral {

enum class Finish { None, Gold, Chrome, Gunmetal, Ember, Toxic, Arc, Black, Rust, Copper, Ivory, Count };
const char* finishName(Finish f);

// The finish for a piece: None for everything but uniques. Fixed for a unique (its name and powers decide).
Finish finishFor(const LootItem& item);

// A palette remap for a finish: index i of the art becomes remap[i]. Transparent (0) and Fallout's animated colours
// (229-254) are left alone, and nothing is mapped onto them.
std::array<uint8_t, 256> finishRemap(Finish f, const std::array<Rgb, 256>& palette);

// The finish as it will show on `art`: when the finish barely changes the picture (gold on brass knuckles), the next
// metal that does (chrome, then black, copper, gunmetal, gold) is used instead, so a unique always looks different
// from its base.
Finish visibleFinish(Finish f, const FrmFrame& art, const std::array<Rgb, 256>& palette);

}  // namespace canaveral
