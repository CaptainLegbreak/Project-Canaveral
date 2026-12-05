// Canaveral's own items: pieces Fallout 2 has no item for, pictured with Fallout Tactics' inventory art (itemart.h)
// and built on the closest Fallout 2 item (its donor), whose statistics, ground art and animation in the hand they
// keep: the AK-47 and M-14 beside Fallout 2's rifles, the Razor Glove, Tiger Claws and knuckleduster for the unarmed,
// the Brotherhood bracelet for the Hand slot and night vision goggles for the Head. Uniques that are those things in
// their own games are built on them (lootdata.cpp).
#pragma once

#include "protos.h"

namespace canaveral {

constexpr int32_t kCanaveralItemPids = 0x00000400;  // Canaveral's items number from here (Fallout 2's stay below)

// Adds the items whose donors the library has; returns how many.
int addCanaveralItems(ItemLibrary& items);

}  // namespace canaveral
