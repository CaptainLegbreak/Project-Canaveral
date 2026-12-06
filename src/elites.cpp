#include "elites.h"

#include <algorithm>

namespace canaveral {
namespace {
using P = Property;
}

const char* eliteModName(EliteMod m) {
    switch (m) {
        case EliteMod::ExtraStrong: return "Extra Strong";
        case EliteMod::ExtraFast: return "Extra Fast";
        case EliteMod::StoneSkin: return "Stone Skin";
        case EliteMod::FireEnchanted: return "Fire Enchanted";
        case EliteMod::LightningEnchanted: return "Lightning Enchanted";
        case EliteMod::MultipleShots: return "Multiple Shots";
        case EliteMod::Glowing: return "Glowing";
        case EliteMod::Cursed: return "Cursed";
        case EliteMod::Vampiric: return "Vampiric";
        case EliteMod::Berserk: return "Berserk";
        case EliteMod::Shielded: return "Shielded";
        case EliteMod::Count: break;
    }
    return "";
}

const char* eliteRankName(EliteRank r) {
    switch (r) {
        case EliteRank::Normal: return "";
        case EliteRank::Champion: return "Champion";
        case EliteRank::Unique: return "Unique";
        case EliteRank::Legendary: return "Legendary";
        case EliteRank::Uber: return "Uber";
    }
    return "";
}

std::vector<EliteMod> rollEliteMods(int n, bool ranged, std::mt19937& rng) {
    std::vector<EliteMod> pool;
    for (int k = 0; k < int(EliteMod::Count); ++k)
        if (EliteMod(k) != EliteMod::MultipleShots || ranged) pool.push_back(EliteMod(k));
    std::shuffle(pool.begin(), pool.end(), rng);
    pool.resize(size_t(std::clamp(n, 0, int(pool.size()))));
    return pool;
}

void makeElite(Critter& c, EliteRank rank, const std::vector<EliteMod>& mods, std::mt19937& rng) {
    if (rank == EliteRank::Normal) return;
    c.elite = int(rank);
    // Life and level: champions three times the life and two levels up, uniques four times and three, legendary
    // enemies three times and two (and their mutation).
    const int lifeTimes = rank == EliteRank::Unique ? 4 : 3;
    c.maxHitPoints *= lifeTimes;
    c.hitPoints = c.maxHitPoints;
    c.level += rank == EliteRank::Unique ? 3 : 2;
    c.experience *= rank == EliteRank::Unique ? 5 : 3;
    c.weapon.loot.add(P::EnhancedDamage, 25, 25);  // every elite hits a little harder
    if (rank == EliteRank::Legendary) c.canMutate = true;
    if (rank == EliteRank::Uber) {
        // Diablo II's Uber Diablo: the strongest thing in the game. Its makeElite life and level so far are undone and
        // set again from its base.
        c.maxHitPoints = c.maxHitPoints / lifeTimes * 10;
        c.hitPoints = c.maxHitPoints;
        c.level = std::max(c.level, 99);
        c.experience *= 4;
        c.weapon.loot.add(P::EnhancedDamage, 175, 175);  // with the elite's 25: triple
        for (int& r : c.resistance) r = std::min(95, std::max(r, 0) + 50);
        c.packet.fleeAtHealthPercent = 0;
        c.packet.fleesWhenOutmatched = false;
    }
    const int lvl = std::max(1, c.level);
    for (EliteMod m : mods) switch (m) {
            case EliteMod::ExtraStrong: c.weapon.loot.add(P::EnhancedDamage, 75, 75); break;
            case EliteMod::ExtraFast:
                c.secondsPerHex *= 0.66f;
                c.weapon.secondsPerAttack *= 0.75f;
                break;
            case EliteMod::StoneSkin:
                c.armorClass += 20;
                for (int& r : c.resistance) r = std::min(90, r + 25);
                break;
            case EliteMod::FireEnchanted:
                c.weapon.loot.add(P::FireDamage, 2 + lvl / 2, 6 + lvl);
                c.deathBurst = 10 + 2 * lvl;
                c.resistance[size_t(DamageType::Fire)] = std::max(c.resistance[size_t(DamageType::Fire)], 75);
                break;
            case EliteMod::LightningEnchanted:
                c.weapon.loot.add(P::ElectricalDamage, 1, 8 + 2 * lvl);
                c.resistance[size_t(DamageType::Electrical)] = std::max(c.resistance[size_t(DamageType::Electrical)], 75);
                break;
            case EliteMod::Shielded:
                for (DamageType t : {DamageType::Laser, DamageType::Fire, DamageType::Plasma, DamageType::Electrical})
                    c.resistance[size_t(t)] = std::min(95, c.resistance[size_t(t)] + 40);
                break;
            case EliteMod::MultipleShots: c.weapon.loot.add(P::TwoShot, 75, 75); break;
            case EliteMod::Glowing: c.auraPerSecond = 2.0f + lvl / 4.0f; break;
            case EliteMod::Cursed: c.weapon.loot.add(P::Slow, 50, 50); break;
            case EliteMod::Vampiric: c.weapon.loot.add(P::LifeLeech, 15, 15); break;
            case EliteMod::Berserk:
                c.weapon.loot.add(P::Bloodied, 60, 60);
                c.packet.fleeAtHealthPercent = 0;
                c.packet.fleesWhenOutmatched = false;
                break;
            case EliteMod::Count: break;
        }
    // Hell's immunities: from level 20 an elite can't be hurt by one kind of damage.
    if (lvl >= 20 && rank != EliteRank::Uber) {  // (the Uber tier resists everything by half, immune to nothing)
        static const DamageType kImmune[] = {DamageType::Normal, DamageType::Laser, DamageType::Fire, DamageType::Plasma,
                                             DamageType::Electrical};
        const DamageType t = kImmune[std::uniform_int_distribution<int>(0, 4)(rng)];
        c.resistance[size_t(t)] = 100;
        c.immunity = int(t);
    }
    if (rank == EliteRank::Unique) c.name = uniqueMonsterName(c, rng);
    else if (rank == EliteRank::Legendary) c.name = "Legendary " + c.name;
}

EliteMod makeMinion(Critter& c, const std::string& bossName, const std::vector<EliteMod>& bossMods, std::mt19937& rng) {
    (void)rng;
    EliteMod share = EliteMod::Count;
    for (EliteMod want : {EliteMod::FireEnchanted, EliteMod::LightningEnchanted, EliteMod::ExtraFast, EliteMod::Cursed})
        if (std::find(bossMods.begin(), bossMods.end(), want) != bossMods.end()) {
            share = want;
            break;
        }
    // Otherwise the boss's first modifier, except its glow: an aura is the boss's own (eight radiation auras round
    // one hero would be no fight).
    for (EliteMod m : bossMods)
        if (share == EliteMod::Count && m != EliteMod::Glowing) share = m;
    if (share == EliteMod::MultipleShots && !c.weapon.ranged) share = EliteMod::Count;
    if (share != EliteMod::Count) {
        // The modifier's effect alone: makeElite's extras (life, level, harder hits, name) are put back.
        const Critter before = c;
        std::mt19937 quiet(1);
        makeElite(c, EliteRank::Champion, {share}, quiet);
        c.maxHitPoints = before.maxHitPoints;
        c.hitPoints = before.hitPoints;
        c.level = before.level;
        c.experience = before.experience;
        c.elite = 0;
        c.immunity = before.immunity;
        // Only an enchantment's own element resistance stays (not Hell's immunity, which is the boss's alone).
        auto res = before.resistance;
        if (share == EliteMod::FireEnchanted) res[size_t(DamageType::Fire)] = std::max(res[size_t(DamageType::Fire)], 75);
        if (share == EliteMod::LightningEnchanted)
            res[size_t(DamageType::Electrical)] = std::max(res[size_t(DamageType::Electrical)], 75);
        c.resistance = res;
        c.weapon.loot.add(Property::EnhancedDamage, -25, -25);  // the elite's harder hits aren't a minion's
    }
    c.name = bossName + "'s " + c.name;
    return share;
}

const std::vector<SuperUnique>& superUniqueList() {
    using M = EliteMod;
    static const std::vector<SuperUnique> kList = {
        {"Metzger", "Metzger the Slaver", {M::ExtraStrong, M::Cursed}},
        {"Lo Pan", "Lo Pan, Master of the Shi", {M::ExtraFast, M::LightningEnchanted}},
        {"Big Jesus Mordino", "Big Jesus Mordino", {M::ExtraStrong, M::StoneSkin}},
        {"Mr. Salvatore", "Mr. Salvatore, the Don", {M::MultipleShots, M::Vampiric}},
        {"John Bishop", "John Bishop, King of New Reno", {M::StoneSkin, M::ExtraStrong}},
        {"Mother Deathclaw", "The Mother Deathclaw", {M::ExtraStrong, M::Berserk, M::StoneSkin}},
        {"Keeng Ra'at", "Keeng Ra'at, King of the Rats", {M::ExtraFast, M::Vampiric}},
        {"Mike the Masticator", "Mike the Masticator", {M::ExtraStrong, M::Berserk}},
        {"Queen Alien", "The Alien Queen", {M::Glowing, M::ExtraStrong, M::StoneSkin}},
        {"Vorpal Rat", "The Vorpal Rat", {M::ExtraFast, M::ExtraStrong, M::Cursed}},
        {"Bridge Guardian", "The Bridge Guardian", {M::StoneSkin, M::Shielded, M::ExtraStrong}},
        {"The Dragon", "The Dragon, Master of Kung Fu", {M::ExtraFast, M::FireEnchanted}},
        {"Master Khung", "Master Khung", {M::ExtraFast, M::Cursed}},
        {"Master Krall", "Master Krall", {M::ExtraStrong, M::StoneSkin}},
        {"Sgt. Stark", "Sergeant Stark", {M::MultipleShots, M::Shielded}},
        {"Mean Centaur", "The Mean Centaur", {M::Glowing, M::Vampiric}},
        {"Nasty Floater", "The Nasty Floater", {M::Glowing, M::Cursed}},
        {"Frank Horrigan", "Frank Horrigan, the Enclave's Monster",
         {M::ExtraStrong, M::StoneSkin, M::Shielded, M::MultipleShots, M::ExtraFast}, EliteRank::Uber},
    };
    return kList;
}

const SuperUnique* superUniqueFor(const std::string& name) {
    for (const SuperUnique& su : superUniqueList())
        if (name == su.prototype) return &su;
    return nullptr;
}

void makeSuperUnique(Critter& c, const SuperUnique& su, std::mt19937& rng) {
    std::vector<EliteMod> mods = su.mods;
    if (!c.weapon.ranged) mods.erase(std::remove(mods.begin(), mods.end(), EliteMod::MultipleShots), mods.end());
    makeElite(c, su.rank, mods, rng);
    c.name = su.title;  // its own name, not a rolled one
}

std::string uniqueMonsterName(const Critter& c, std::mt19937& rng) {
    static const char* kPeople[] = {"Rotgut", "Ironjaw", "Skullcap", "Grizzle", "Mad Dog", "Crusher", "Two-Bit",
                                    "Gutter", "Pockmark", "Slagg", "Scab", "Lockjaw", "Hacksaw", "Cinder", "Dusty",
                                    "Ma Barker", "Big Sal", "Knuckles", "Sledge", "Copperhead"};
    static const char* kBeasts[] = {"Old Scar", "Bonegrinder", "Blackfang", "Mother", "the Hollow-Eyed",
                                    "Shredder", "Ghostclaw", "Tusk", "Red Mange", "Gnasher"};
    static const char* kEpithets[] = {"the Butcher", "the Glowing", "Who Never Sleeps", "the Unkillable",
                                      "of the Wastes", "the Tyrant", "the Defiler", "the Hungry", "the Rad-Touched",
                                      "the Collector", "the Mean", "the Slaver", "Twice-Dead", "the Bloated"};
    auto pick = [&](const char* const* arr, size_t n) { return arr[std::uniform_int_distribution<size_t>(0, n - 1)(rng)]; };
    const bool person = c.kind == CreatureKind::Human || c.kind == CreatureKind::Mutant || c.kind == CreatureKind::Ghoul;
    if (!person) return std::string(pick(kBeasts, std::size(kBeasts))) + " the " + c.name;
    return std::string(pick(kPeople, std::size(kPeople))) + " " + pick(kEpithets, std::size(kEpithets));
}

EliteDrops eliteDrops(EliteRank rank) {
    switch (rank) {
        case EliteRank::Normal: return {25, 0, 0};
        case EliteRank::Champion: return {70, 50, 0};
        case EliteRank::Unique: return {200, 150, 1};     // two drops, at least magic
        case EliteRank::Legendary: return {100, 100, 3};  // a legendary (or better), as Fallout 4's always do
        case EliteRank::Uber: return {700, 300, 2};        // seven drops, at least rare
    }
    return {};
}

}  // namespace canaveral
