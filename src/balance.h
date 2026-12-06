// Canaveral's balance, after Diablo II (the owner's ruling, Dec 5 2026): the player mows through packs of weaker
// monsters while a crowd still wears him down over many seconds. Diablo II's rules, carried over to SPECIAL:
//
//   - To hit: 200% x AR / (AR + DEF) x alvl / (alvl + dlvl), kept between 5% and 95%. Attack rating comes from the
//     weapon's skill and the attacker's level, defense from Armor Class (Agility, armour, perks) and level. Distance
//     and darkness don't change it (they matter for seeing, not hitting).
//   - Levels on everyone: the player's character level, and a monster level for every critter (from what killing it is
//     worth, as Diablo II's monsters give experience by level).
//   - Life: the player's (and companions') grows with level and Endurance the way Diablo II's grows with level and
//     Vitality; monsters keep their Fallout hit points.
//   - Monsters: their Fallout hit points, 60% of their weapons' damage, a quarter slower to attack than the hero, and
//     no critical hits; the hero and companions keep everything.
//   - Damage: armour's threshold and resistance stay (Diablo II's flat and percent damage reduction); a hit of a
//     twelfth of a critter's life staggers it (hit recovery, combat.h).
//
// Fallout 2's own rules stay an option (Rules::Fallout2).
#pragma once

#include "stats.h"

namespace canaveral {

enum class Rules { Diablo2, Fallout2 };

struct Balance {
    Rules rules = Rules::Diablo2;
    int arPerSkillPoint = 3;     // attack rating per point of weapon skill
    int arPerLevel = 10;
    int defensePerAc = 5;        // defense per point of Armor Class
    int defensePerLevel = 3;
    int lifeBase = 40, lifePerEndurance = 10, lifePerLevel = 3;  // plus Endurance more per level
    // Monsters (every critter that isn't a character: balance applies to them, not to the player's side), as Diablo II
    // makes them: individually weaker than the hero, dangerous in numbers.
    int monsterLifePercent = 100;    // of their Fallout hit points
    int monsterDamagePercent = 60;   // of their weapons' damage
    int monsterAttackPercent = 125;  // of their weapons' attack time (slower swings and shots than the hero's)
    bool monsterCriticals = false;   // Diablo II's monsters don't land critical hits
    // Diablo II's spread of area levels (1 to about 40 over Normal) from Fallout 2's encounter tables, whose mean
    // monster levels only run from about 3 to 10: stretched so the start stays low and the late game climbs.
    double areaRawMin = 3.0, areaRawMax = 10.0, areaCurve = 1.5;
    int areaLevelMin = 1, areaLevelMax = 40;
};

// The rules in force (one per game, like Iblis's other options).
Balance& balance();

// An area level from a table's mean monster level (encounters.h): Diablo II's spread under its rules, the mean itself
// under Fallout 2's.
int stretchAreaLevel(double meanMonsterLevel);

// Diablo II's experience by level difference: full for a monster within five levels of the character; less for one
// more than five below (a tenth less for each level further, down to a twentieth); for one more than five above, the
// share five levels' worth would give (5 / difference). Fallout 2's rules: always full.
float experienceFactor(int characterLevel, int monsterLevel);

int attackRating(int skillPercent, int level);
int defenseRating(int armorClass, int level);
// Diablo II's chance to hit, percent, 5..95.
int diabloHitChance(int attackRating, int defense, int attackerLevel, int defenderLevel);
// The monster level of a critter worth `experience` (Fallout's kill experience): a rat 1-2, a raider about 4, a
// deathclaw about 13.
int monsterLevel(int experience);
// The player's (or a companion's) life at `level`.
int characterLife(const Special& s, int level);

}  // namespace canaveral
