// What a monster drops, Diablo II's way (the owner's ruling: enemies drop only from an item pool): a treasure class
// rolls a number of picks, each either nothing, caps (Diablo II's gold), a consumable (stimpaks and other chems for
// its potions), ammunition, or a piece of equipment (loot.h: weapons, armour and accessories of the monster's level,
// with magic find). Champions get more picks and less nothing, uniques more again and no nothing, and their equipment
// is better (elites.h's minimum quality).
#pragma once

#include <random>
#include <vector>

#include "elites.h"
#include "loot.h"
#include "protos.h"

namespace canaveral {

struct TreasureDrop {
    int32_t pid = -1;
    int count = 1;
    bool equipment = false;
    LootItem item;  // the piece when `equipment`
};

class TreasurePool {
public:
    // The pool from the install's items: caps, the healing and radiation chems, common ammunition, and the loot table.
    void load(const ItemLibrary& items, const LootTable* loot);
    // The picks for a monster of `level` and `rank` killed by someone with `magicFind`; caps scaled by `capsPercent`
    // (Negotiate, abilities.h).
    std::vector<TreasureDrop> roll(int level, EliteRank rank, int magicFind, std::mt19937& rng,
                                   int capsPercent = 100) const;
    int32_t capsPid() const { return caps_; }

private:
    int32_t caps_ = -1;
    std::vector<std::pair<int32_t, int>> consumables_;  // pid, the level from which it drops
    std::vector<std::pair<int32_t, int>> ammo_;
    const LootTable* loot_ = nullptr;
};

}  // namespace canaveral
