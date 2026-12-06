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

// The sequence some of Tactics' sequences draw on top in step with them ("DeathFireOverlay" over "DeathFire": the
// flames; a rocket's back-blast), or "" when there is none.
std::string tacticsOverlay(const TacticsSprite& sprite, const std::string& sequence);

// A character's colours: its skin, hair and clothing layers recoloured so a group of the same sprite doesn't look
// like clones. Each layer's palette keeps its shading (light and dark stay where they are) and takes a new colour.
struct TacticsLook {
    Rgba skin{}, hair{}, clothing{};
    float clothingStrength = 0;  // 0 keeps the sprite's own clothing
};
// A look from a seed: one of the human skin tones, a hair colour from black to grey (and the odd dyed one), and
// clothing in a faded wasteland colour half the time.
TacticsLook tacticsLook(unsigned seed);
// A palette with every colour moved to `colour` at its own brightness, by `strength` (0 none, 1 all the way).
std::vector<Rgba> tintPalette(const std::vector<Rgba>& palette, Rgba colour, float strength);
// The three recoloured palettes for a collection (base layer left as it is), ready for composeTacticsFrame.
struct TacticsLookPalettes {
    std::vector<Rgba> skin, hair, clothing;
    std::array<const std::vector<Rgba>*, 4> forCompose() const { return {nullptr, &skin, &hair, &clothing}; }
};
TacticsLookPalettes lookPalettes(const TacticsCollection& c, const TacticsLook& look);

}  // namespace canaveral
