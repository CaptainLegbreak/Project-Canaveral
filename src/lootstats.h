// The properties a dropped weapon or armour can carry (loot.h) and the sums the combat reads (skirmish.h): what
// Diablo II's item mods do, with Fallout's names and Fallout 4 / 76 legendary effects.
#pragma once

#include <array>

namespace canaveral {

enum class Property {
    // Weapon: damage and hitting.
    EnhancedDamage,     // percent
    AddedDamage,        // flat, a range
    AttackRating,       // percent
    AttackSpeed,        // percent faster
    CriticalChance,     // percent
    DeadlyStrike,       // percent chance of double damage
    CrushingBlow,       // percent chance to take a quarter of a monster's remaining life (a tenth of a character's)
    OpenWounds,         // percent chance the target bleeds (a tenth of the hit each second for 4 seconds)
    LifeLeech,          // percent of damage dealt
    LifeAfterKill,      // life on each kill
    Knockback,          // percent chance to push the target back a hex
    Slow,               // percent chance to slow the target (half speed for 3 seconds)
    Fear,               // percent chance the target runs for 3 seconds
    IgnoreDefense,      // the target's defense counts for nothing
    FireDamage, ElectricalDamage, PlasmaDamage, LaserDamage, EmpDamage,  // added damage of that kind, a range
    PoisonDamage,       // poison over 4 seconds, a range
    VsHumans, VsMutants, VsGhouls, VsRobots, VsAnimals, VsInsects, VsAliens,  // percent more damage
    Range,              // hexes
    WeaponSkill,        // percent added to the weapon's skill
    // On the wielder or wearer.
    Strength, Perception, Endurance, Charisma, Intelligence, Agility, Luck, AllSpecial,
    Life,               // maximum life
    LifeRegen,          // life per 5 seconds
    MagicFind, CapsFind,  // percent
    // Armour.
    EnhancedDefense,    // percent more of the armour's own Armor Class
    Defense,            // Armor Class
    DamageThreshold,    // to every kind of damage
    ResistNormal, ResistLaser, ResistFire, ResistPlasma, ResistElectrical, ResistEmp, ResistExplosion,
    ResistAll,          // percent to every kind
    DamageReduced,      // flat, after threshold and resistance
    FasterRun,          // percent
    FasterHitRecovery,  // percent shorter staggers
    Thorns,             // damage back to a melee attacker
    Sneak,              // percent
    PoisonResist,       // percent
    ReduceVsHumans, ReduceVsMutants, ReduceVsGhouls, ReduceVsRobots, ReduceVsAnimals, ReduceVsInsects,
    ReduceVsAliens,     // percent less damage from that kind
    // Weapon legendary effects (Fallout 4 and 76 stars).
    TwoShot,            // a second projectile at this percent
    Instigating,        // double damage at full health
    Explosive,          // bursts for a range on everyone within a hex
    Executioners,       // percent more on targets under a third of their life
    Penetrating,        // ignores this percent of resistance
    Vampires,           // heals this percent of each hit
    Bloodied,           // up to this percent more the lower the wielder's life
    Berserkers,         // this percent more while the wielder wears next to no resistance
    Furious,            // percent more per consecutive hit on one target (up to six)
    LuckyCrits,         // critical hits do double their damage
    Nocturnal,          // up to this percent more in the dark
    Staggering,         // percent chance to stagger
    Wounding,           // the target bleeds this much over 5 seconds
    Incendiary,         // the target burns this much over 3 seconds
    Irradiated,         // radiation: this much over 5 seconds, through nothing
    Violent,            // percent more damage, a quarter less attack rating
    // Armour legendary effects.
    Bolstering,         // up to this percent more resistance the lower the wearer's life
    Vanguards,          // up to this percent more resistance the higher the wearer's life
    Cavaliers,          // percent less damage while moving
    Sentinels,          // percent less damage while standing still
    Chameleon,          // Sneak this much higher while standing still
    Punishing,          // percent of melee damage reflected
    Martyrs,            // percent less damage at a fifth of life or less
    Duelists,           // percent chance to stagger a melee attacker
    Unyielding,         // Armor Class this much higher at a fifth of life or less
    Regenerating,       // life per 5 seconds out of a fight's thick (always, here)
    LifeSaving,         // once a fight, a killing blow leaves this percent of life instead
    AutoStim,           // once a fight, under a quarter of life heals this percent
    NocturnalArmor,     // percent less damage in the dark
    Count
};
constexpr int kPropertyCount = int(Property::Count);

// The properties summed over what is wielded or worn: `v` for one-number properties, `lo`/`hi` for ranges.
struct LootStats {
    std::array<int, kPropertyCount> v{}, lo{}, hi{};
    int operator[](Property p) const { return v[size_t(p)]; }
    bool has(Property p) const { return v[size_t(p)] != 0 || hi[size_t(p)] != 0; }
    void add(Property p, int a, int b) {
        v[size_t(p)] += a;
        lo[size_t(p)] += a;
        hi[size_t(p)] += b;
    }
};

}  // namespace canaveral
