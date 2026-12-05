// Perks and traits from Fallout 2, as the changes they make to the rules the other modules use. A character's traits
// (two at most, chosen at creation) and perk ranks become one Modifiers value; combat, stealth, lighting and levelling
// read it. Requirements (level, SPECIAL, skills) follow Fallout 2. Effects are Fallout 2's, converted to real time
// where they name action points (a quarter second each, loadout.h).
#pragma once

#include <array>
#include <string>
#include <vector>

#include "stats.h"

namespace canaveral {

enum class Trait {
    FastMetabolism, Bruiser, SmallFrame, OneHander, Finesse, Kamikaze, HeavyHanded, FastShot, BloodyMess, Jinxed,
    GoodNatured, ChemReliant, ChemResistant, SexAppeal, Skilled, Gifted, Count
};
constexpr int kTraitCount = int(Trait::Count);
constexpr int kMaxTraits = 2;

enum class Perk {
    Awareness, BonusHtHAttacks, BonusHtHDamage, BonusMove, BonusRangedDamage, BonusRateOfFire, EarlierSequence,
    FasterHealing, MoreCriticals, NightVision, Toughness, Lifegiver, ActionBoy, BetterCriticals, Sniper, SilentRunning,
    Sharpshooter, Ghost, Count
};
constexpr int kPerkCount = int(Perk::Count);

const char* traitName(Trait t);
const char* perkName(Perk p);
int perkMaxRank(Perk p);

// Everything traits and perks change, in one place.
struct Modifiers {
    std::array<int, kStatCount> special{};  // added to SPECIAL
    int actionPoints = 0;
    float rangedAttackSeconds = 0;  // added to each ranged attack's time (negative: faster)
    float meleeAttackSeconds = 0;
    int criticalChance = 0;          // percent
    int criticalMultiplierHalves = 0;  // added to a critical's multiplier
    int bonusRangedDamage = 0, bonusMeleeDamage = 0;
    int damagePercent = 100;         // all damage dealt (Finesse: 70)
    std::array<int, 7> resistance{}; // percent, by damage type
    int armorClass = 0;
    int sequence = 0;
    int perceptionForRange = 0;      // Sharpshooter: counts as more Perception for range only
    int ambientLight = 0;            // Night Vision: the dark looks this much brighter (lighting.h units)
    bool silentRunning = false;      // sneaking while running
    int sneakInDarkness = 0;         // Ghost: Sneak bonus in dim light
    bool aimedShots = true;          // Fast Shot takes them away
    bool sniper = false;             // ranged hits roll Luck for a critical
    int hitPointsPerLevel = 0;
    int skillPointsPerLevel = 0;
    int allSkills = 0;               // Gifted: -10
    int perkEvery = 3;               // Skilled: 4
    int carryWeight = 0;
    int healingRate = 0;
    int chemDuration = 100;          // percent (Chem Resistant: 50)
};

class PerkRanks {
public:
    int rank(Perk p) const { return ranks_[int(p)]; }
    void add(Perk p) { ++ranks_[int(p)]; }

private:
    std::array<int, kPerkCount> ranks_{};
};

// Whether a character could take the next rank of a perk now.
bool canTakePerk(Perk p, const PerkRanks& have, int level, const Special& s, const Skills& skills);

Modifiers modifiersFor(const std::vector<Trait>& traits, const PerkRanks& perks);

}  // namespace canaveral
