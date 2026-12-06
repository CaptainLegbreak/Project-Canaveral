#include "treasure.h"

#include <algorithm>

namespace canaveral {

void TreasurePool::load(const ItemLibrary& items, const LootTable* loot) {
    loot_ = loot;
    for (const char* n : {"Bottle Caps", "Money", "Caps"})
        if (const ItemProto* p = items.byName(n)) {
            caps_ = p->pid;
            break;
        }
    consumables_.clear();
    ammo_.clear();
    // Diablo II's potions: healing first, better ones deeper.
    const std::pair<const char*, int> chems[] = {{"Healing Powder", 1}, {"Stimpak", 1},  {"Rad-X", 3},
                                                 {"RadAway", 5},        {"Super Stimpak", 12}};
    for (const auto& [n, lvl] : chems)
        if (const ItemProto* p = items.byName(n)) consumables_.push_back({p->pid, lvl});
    const std::pair<const char*, int> rounds[] = {{"10mm JHP", 1},           {"10mm AP", 1},   {".223 FMJ", 4},
                                                  {"5mm JHP", 6},            {"Small Energy Cell", 8},
                                                  {"Micro Fusion Cell", 14}, {"2mm EC", 25}};
    for (const auto& [n, lvl] : rounds)
        if (const ItemProto* p = items.byName(n)) ammo_.push_back({p->pid, lvl});
}

std::vector<TreasureDrop> TreasurePool::roll(int level, EliteRank rank, int magicFind, std::mt19937& rng,
                                            int capsPercent) const {
    std::vector<TreasureDrop> out;
    const int lvl = std::max(1, level);
    // Picks and the chance each comes up empty (Diablo II's NoDrop), by rank.
    int picks = 1, nothing = 60;
    switch (rank) {
        case EliteRank::Champion: picks = 2, nothing = 30; break;
        case EliteRank::Unique: picks = 5, nothing = 0; break;
        case EliteRank::Legendary: picks = 3, nothing = 10; break;
        case EliteRank::Uber: picks = 6, nothing = 0; break;
        default: break;
    }
    const EliteDrops ed = eliteDrops(rank);
    auto percent = [&]() { return std::uniform_int_distribution<int>(1, 100)(rng); };
    auto pickFrom = [&](const std::vector<std::pair<int32_t, int>>& list) -> int32_t {
        std::vector<int32_t> can;
        for (const auto& [pid, from] : list)
            if (from <= lvl) can.push_back(pid);
        return can.empty() ? -1 : can[std::uniform_int_distribution<size_t>(0, can.size() - 1)(rng)];
    };
    bool equipmentGiven = false;
    // The Uber tier always drops its charm (Diablo II's Annihilus).
    if (rank == EliteRank::Uber && loot_) {
        TreasureDrop d;
        d.item = loot_->unique("Horrigan's Mutagen");
        d.pid = d.item.pid;
        d.equipment = true;
        if (d.pid >= 0) out.push_back(d), equipmentGiven = true;
    }
    for (int k = 0; k < picks; ++k) {
        if (percent() <= nothing) continue;
        // A unique boss's first pick is always equipment (Diablo II's uniques always drop something worth having).
        const int r = rank == EliteRank::Unique && !equipmentGiven ? 100 : percent();
        TreasureDrop d;
        if (r <= 30 && caps_ >= 0) {
            d.pid = caps_;
            d.count = std::uniform_int_distribution<int>(2 * lvl + 3, 6 * lvl + 10)(rng);  // gold by level
            d.count = std::max(1, d.count * capsPercent / 100);
        } else if (r <= 55 && !consumables_.empty()) {
            d.pid = pickFrom(consumables_);
        } else if (r <= 70 && !ammo_.empty()) {
            d.pid = pickFrom(ammo_);
            d.count = std::uniform_int_distribution<int>(5, 20)(rng);
        } else if (loot_) {
            d.item = loot_->rollAtLeast(lvl, magicFind + ed.magicFind, Quality(ed.minimumQuality), rng);
            d.pid = d.item.pid;
            d.equipment = true;
            equipmentGiven = true;
        }
        if (d.pid >= 0) out.push_back(d);
    }
    return out;
}

}  // namespace canaveral
