// Combat rolls: the chance to hit, and damage after armour. Built on Fallout 2's rules (skill against armour class,
// range, called shots, darkness, things in the line of fire; damage against threshold then resistance), which the
// owner wants converted. Where Canaveral departs from Fallout it says so here.
//
// Pacing (the owner's choice: like Diablo I, slow at first, enemies take more to kill, take your time): CombatTuning
// carries the knobs. Enemies get more hit points than their Fallout prototypes, and getting hit staggers (Diablo I's
// hit recovery) when a blow takes enough of a critter's health, so a fight is won by positioning and timing rather
// than by out-damaging a crowd.
#pragma once

#include <cstdint>
#include <random>

namespace canaveral {

enum class BodyPart { Torso, Head, Eyes, Groin, LeftArm, RightArm, LeftLeg, RightLeg, Uncalled };

// Fallout's to-hit penalty for aiming at a body part.
int calledShotPenalty(BodyPart part);

struct AttackInput {
    int skill = 0;              // the weapon's skill, percent
    bool ranged = true;
    bool longRange = false;     // scoped / long-range weapons: Perception counts double for range
    int perception = 5;
    int distance = 1;           // hexes
    int targetArmorClass = 0;   // the target's AC: Agility plus armour, and perks
    BodyPart aim = BodyPart::Uncalled;
    int strengthShortfall = 0;  // the weapon's Strength requirement minus the attacker's, if positive
    int light = 65536;          // light level at the target (lighting.h)
    int blockersInLine = 0;     // critters between attacker and target
    int weaponAccuracy = 0;     // bonuses from the weapon, ammo or perks
};

// Percent chance to hit, between 0 and 95 (Fallout's cap). Canaveral keeps a floor of 5 only when the shot is
// possible at all (in range of the weapon: the caller decides that).
int chanceToHit(const AttackInput& in);

struct DamageInput {
    int minDamage = 1, maxDamage = 1;
    int bonus = 0;                       // melee damage for melee attacks, Bonus Ranged Damage per perk rank, ...
    int ammoMultiplier = 1, ammoDivisor = 1;
    int ammoResistanceModifier = 0;      // percent added to the target's resistance (armour piercing: negative)
    int threshold = 0;                   // the target's damage threshold for this damage type
    int resistance = 0;                  // percent, for this damage type
    int criticalMultiplier = 2;          // in halves: 2 = no extra; 4 = double damage, ...
    bool bypassArmor = false;            // some criticals ignore armour: threshold and resistance cut to a fifth
};

// Damage from one hit with a given raw roll (between minDamage and maxDamage), never below 0.
int damageFromRoll(const DamageInput& in, int raw);

// Rolls the raw damage and returns the damage done.
int rollDamage(const DamageInput& in, std::mt19937& rng);

// Percent chance a hit is critical: the attacker's critical chance plus half of the called-shot penalty (aimed shots
// find weak spots), capped at 95. Canaveral's rule; Fallout's own varies by perk and weapon.
int criticalChance(int baseCritical, BodyPart aim);

struct CombatTuning {
    float enemyHitPoints = 1.5f;     // enemies' hit points against their Fallout prototypes
    float staggerFraction = 0.12f;   // a hit taking this much of a critter's maximum hit points staggers it
    float staggerSeconds = 0.4f;     // how long a stagger stops it acting
};

// Whether a hit of `damage` staggers a critter with `maxHitPoints`.
bool staggers(const CombatTuning& t, int damage, int maxHitPoints);

// A d100 roll against a percent chance.
bool rollPercent(int chance, std::mt19937& rng);

}  // namespace canaveral
