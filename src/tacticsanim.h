// Which animation a Fallout Tactics character plays: its sprites name their sequences by stance, action and the kind
// of weapon in hand ("StandAttackRifleBurst", "CrouchWalk", "ProneBreatheSMG", "DeathMelt"), and this picks the one
// for what a critter is doing in Canaveral's combat, falling back to the closest the sprite has (a burst it lacks
// becomes a single shot, a weapon pose it lacks becomes the bare one). Fallout 2's weapon animation codes map to
// Tactics' weapon kinds, and the way someone dies follows the damage that killed them (fire burns, plasma melts,
// electricity fries, explosions blow apart, bursts riddle).
#pragma once

#include <string>

#include "protos.h"
#include "tactics.h"

namespace canaveral {

enum class TacticsStance { Stand, Crouch, Prone };
enum class TacticsAction {
    Idle, Walk, Run, AttackSingle, AttackBurst, AttackMelee, Throw, Hit, Dodge, FallBack, FallForward, GetUp,
    Pickup, Die
};

// Tactics' weapon kind for a Fallout 2 weapon animation code (0 none, 1 knife, 2 club, 3 hammer, 4 spear, 5 pistol,
// 6 SMG, 7 rifle, 8 big gun, 9 minigun, 10 rocket launcher): "", "Knife", "Club", "Spear", "Pistol", "SMG",
// "Rifle", "Heavy", "Minigun", "Rocket".
const char* tacticsWeaponKind(int falloutWeaponAnimation);

// The sequence to play, or "" when the sprite has nothing close. `damage` and `burst` choose the death.
std::string tacticsSequence(const TacticsSprite& sprite, TacticsStance stance, TacticsAction action,
                            int falloutWeaponAnimation, DamageType damage = DamageType::Normal, bool burst = false);

}  // namespace canaveral
