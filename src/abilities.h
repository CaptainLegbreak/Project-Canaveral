// Diablo II's skills on Fallout's (the owner's ruling, docs/CANAVERAL_SKILLS.md): twelve skill lines distilled from
// every Fallout game's skills, each unlocking active abilities as its percentage rises, the percentage working as a
// Diablo II skill level. Action Points are mana: each ability costs AP, which refills over time (Agility raises the
// most, Intelligence the refill). Perks stay passives and synergies.
//
// The framework and the six fighting lines (Guns, Heavy Weapons, Energy Weapons, Demolitions, Melee, Unarmed) are
// here; the other six follow (CANAVERAL_SKILLS.md's order of work).
#pragma once

#include <string>
#include <vector>

#include "stats.h"

namespace canaveral {

enum class SkillLine {
    Guns, HeavyWeapons, EnergyWeapons, Demolitions, Melee, Unarmed,
    Medicine, Infiltration, Science, Engineering, Leadership, Survival, Count
};
const char* skillLineName(SkillLine l);
// A line's percentage from Fallout's skills: the line's own skill, or the best of those it merges (Demolitions: Throwing
// and Traps; Medicine: First Aid and Doctor; Infiltration: Sneak, Lockpick and Steal; Leadership: Speech and Barter;
// Survival: Outdoorsman and Gambling).
int skillLinePercent(SkillLine l, const std::array<int, kSkillCount>& skills);

enum class AbilityId {
    // Guns
    AimedShot, BurstFire, PenetratingRound, Kneecap, FanTheHammer, Ricochet, DeadEye,
    // Melee
    PowerSwing, Cleave, Charge, Whirlwind, Rend, Execute,
    // Unarmed
    Haymaker, Combo, ParalyzingPalm, IronFist, Counter, GroundPound,
    // Energy Weapons
    Overcharge, BeamSweep, Arc, EmpPulse, PlasmaSplash, StaticField,
    // Heavy Weapons
    SpinUp, SuppressingFire, FlameWall, RocketVolley, Brace, MiniNuke,
    // Demolitions
    FragToss, Molotov, ClusterBomb, MineField, PlasmaMine, KnifeFan, RemoteDetonation,
    // Medicine
    FieldDressing, StimBurst, ChemMastery, Purge, Revive, AdrenalineShot,
    // Leadership
    Intimidate, Rally, Inspire, Persuade, Negotiate, CommandersCall,
    // Engineering
    DeployTurret, Eyebot, MisterHandy, Protectron, Assaultron, SentryBot, FieldRepair,
    // Science
    Hack, Overload, Scan, RadPulse, NeuralDisruptor, Teleport,
    // Infiltration
    SneakAttack, SmokeBomb, ShadowStep, Pickpocket, StealthField, MarkForDeath,
    // Survival
    Tame, PoisonBlade, Snare, Scavenge, PackLeader, MysteriousStranger,
    Count
};

struct Ability {
    AbilityId id;
    const char* name;
    SkillLine line;
    int unlockPercent;   // the line's percentage that unlocks it
    int apCost;          // per use; per second for a toggle
    bool toggle;         // stays on, draining AP (Diablo II's auras)
    const char* text;
    bool passive = false;  // always working, never used (Diablo II's passive skills)
};
const std::vector<Ability>& abilityList();
const Ability& ability(AbilityId id);

// The abilities a character has with these skills.
std::vector<AbilityId> abilitiesFor(const std::array<int, kSkillCount>& skills);
// Diablo II's skill level: how much an ability gains from the line's percentage (+1% damage per 5% of skill above
// the unlock, for example), as a percent bonus.
int abilityBonusPercent(const Ability& a, int linePercent);

// Action Points as mana.
// Negotiate (Leadership): caps dropped, in percent (100 without it).
int negotiateCapsPercent(int leadershipPercent);
// Scavenge (Survival): the chance in percent of one more treasure roll from a kill (0 without it).
int scavengePercent(int survivalPercent);
int maxActionPoints(const Special& s);    // 10 + 2 x Agility
float apPerSecond(const Special& s);      // 1 + Intelligence / 3

}  // namespace canaveral
