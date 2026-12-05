// Equipping critters from the install's item prototypes (protos.h): a weapon with its ammunition, armour, and drugs
// with their real effects. Fallout's action point costs become attack times: each action point is a quarter second
// (the 10mm Pistol's 5 AP: an aimed shot every 1.25 s), which keeps the slower, deliberate pace the owner asked for.
#pragma once

#include <random>
#include <string>
#include <vector>

#include "protos.h"
#include "skirmish.h"

namespace canaveral {

constexpr float kSecondsPerActionPoint = 0.25f;

// Which skill a weapon uses, from its attack animation, damage type and whether it takes ammunition.
Skill weaponSkill(const ItemProto& weapon);

// A weapon ready to fight with, loaded with `ammo` (may be null: the weapon's own ammunition is assumed to be plain).
Weapon weaponFrom(const ItemProto& weapon, const ItemProto* ammo = nullptr);

// Puts on armour: armour class (on top of Agility), and threshold and resistance for each damage type.
void wearArmor(Critter& c, const ItemProto& armor);

// Applies a drug's immediate effects; returns what it did in words ("+14 hit points", "Strength +2", ...).
std::string applyDrug(Critter& c, const DrugProto& drug, std::mt19937& rng);

// A critter from its prototype: SPECIAL, hit points (scaled by CombatTuning's enemyHitPoints for Canaveral's
// tougher enemies), armour class, threshold and resistance, skills, team, experience; unarmed until given a weapon.
Critter critterFrom(const CritterProto& p, const CombatTuning& tuning);

// Equips a critter from what it carries on the map (its inventory in the map file): its best weapon (the most damage
// it can wield, with ammunition it carries), its best armour, and its stimpaks, healing powder, combat drugs and
// grenades. Returns the names of what it took up.
std::vector<std::string> equipFromInventory(Critter& c, const MapObject& placed, const ItemLibrary& items);

}  // namespace canaveral
