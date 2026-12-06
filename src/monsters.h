// Fallout's people and creatures as Diablo II monsters (the owner's ruling, Dec 5): every NPC fights with set stats
// for its kind, scaled by its level the way Diablo II's monster levels scale them, not with the weapons and armour it
// carries, with its kind's own trick (beasts make wounds bleed, mutants and robots fire bursts, deathclaws knock
// back and crush, ghouls feed, insects and spore plants poison). Nothing it carries is worn, wielded or dropped: what
// falls when it dies comes from the item pool (treasure.h, loot.h, elites.h). Its kind decides its attack (a raider's gun, a radscorpion's sting, a robot's laser), its life, its
// defense and its resistances (a robot shrugs off fire and lasers but shorts out to EMP and electricity, a ghoul
// can't be poisoned, a spore plant burns), and the elite modifiers (elites.h) add Diablo II's champions' and uniques'
// affixes on top.
#pragma once

#include <random>

#include "protos.h"
#include "skirmish.h"

namespace canaveral {

enum class MonsterClass { Brawler, Gunner, Beast, Insect, Mutant, Ghoul, Robot, Deathclaw, Plant, Count };
const char* monsterClassName(MonsterClass c);

// A kind's stats at level 1 (Diablo II's monstats); makeMonster scales them by level (its monlvl).
struct MonsterStats {
    MonsterClass cls;
    int lifeMin, lifeMax;
    int damageMin, damageMax;
    bool ranged;
    int range;                  // hexes
    float secondsPerAttack;
    DamageType damageType;
    Skill skill;                // the attack's skill, for its attack rating
    int skillLevel;             // that skill at level 1, growing 3 a level
    int armorClass;             // defense at level 1, growing 2 a level
    std::array<int, kDamageTypes> resistance;  // percent; negative: takes more
    int poisonResist;           // percent (100: immune)
    float secondsPerHex;        // how fast it walks
    int weaponArt;              // the weapon it is drawn holding (Fallout's animation set; 0 none)
};
const MonsterStats& monsterStats(MonsterClass c);

// The kind for a Fallout critter prototype: its kill type (super mutant, ghoul, robot, deathclaw, radscorpion, dog...)
// and, for people, whether what it was placed carrying was a gun (`carriedWeaponAnimation`: Fallout's animation code
// of the best weapon it held on the map, 0 none): only to choose a gunner over a brawler and the gun it is drawn
// with, never as its weapon.
MonsterClass monsterClassFor(const CritterProto& p, int carriedWeaponAnimation = 0);

// The fighter: its prototype's name, SPECIAL (for its senses and speed), art, experience and level (from its
// experience, balance.h), with its kind's attack, life, defense and resistances at that level; nothing carried.
// `areaLevel` > 0: Diablo II's area level, which every monster in the area fights at instead of its own.
Critter makeMonster(const CritterProto& p, MonsterClass cls, std::mt19937& rng, int areaLevel = 0);

// The weapon animation code of the best weapon a placed critter carries on the map (for monsterClassFor); 0 none.
int carriedWeaponAnimation(const MapObject& placed, const ItemLibrary& items);

}  // namespace canaveral
