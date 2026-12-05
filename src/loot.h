// Weapons that drop the way Diablo II's do (the owner's ruling): every weapon a monster drops has a quality and an
// item level (the monster's level), and the better qualities carry affixes with Fallout's flavour.
//
//   Normal     white   the plain Fallout weapon
//   Magic      blue    a prefix, a suffix or both ("Hardened 10mm Pistol of Leeching")
//   Rare       yellow  three to six affixes and a made-up name ("Rust Fang", a Hunting Rifle)
//   Legendary  orange  one Fallout 4 style starred effect (Two Shot, Instigating, Explosive, Executioner's,
//                      Penetrating, Vampire's) and one to three affixes: "Two Shot Assault Rifle"
//   Unique     gold    named weapons from across the series with fixed powers, each on the closest Fallout 2 weapon
//                      (That Gun on the .223 Pistol, Lucky on the .44 Magnum Revolver, Ratslayer on the Hunting Rifle)
//
// Affixes have tiers that unlock with item level, like Diablo II's: a level-3 raider drops "Sturdy" (+10-20%
// damage), a level-20 one "Masterwork" (+60-80%). Luck is magic find. A weapon's properties change the combat
// Weapon it becomes (applyLoot) and, for SPECIAL and life, its wielder.
#pragma once

#include <random>
#include <string>
#include <vector>

#include "protos.h"
#include "skirmish.h"

namespace canaveral {

enum class Quality { Normal, Magic, Rare, Legendary, Unique };
const char* qualityName(Quality q);

enum class Property {
    EnhancedDamage,  // percent
    AddedDamage,     // flat, min..max of the roll below
    AttackRating,    // percent
    AttackSpeed,     // percent faster
    CriticalChance,  // percent
    LifeLeech,       // percent of damage dealt
    FireDamage, ElectricalDamage, PlasmaDamage,  // added damage of that kind (min..max)
    Range,           // hexes
    Strength, Agility, Perception, Luck,  // added to SPECIAL while wielded
    Life,            // added to maximum life while wielded
    MagicFind,       // percent
    // Legendary effects (Fallout 4's stars): one per weapon.
    TwoShot,         // a second projectile: another damage roll at 75%
    Instigating,     // double damage against a target at full health
    Explosive,       // each hit also bursts for `min..max` on everyone within a hex of the target
    Executioners,    // +50% damage against a target under a third of its life
    Penetrating,     // ignores this percent of the target's damage resistance
    Vampires,        // heals this percent of each hit
    Count
};

struct ItemProperty {
    Property property = Property::EnhancedDamage;
    int min = 0, max = 0;  // the rolled value is `min` for one-number properties; both for damage ranges
};

// One weapon in the world: its Fallout prototype, quality, item level, name and rolled properties.
struct LootItem {
    int32_t pid = -1;
    Quality quality = Quality::Normal;
    int itemLevel = 1;
    std::string name;  // shown name: "Hardened 10mm Pistol of Leeching", "Rust Fang", "That Gun"
    std::string base;  // the prototype's name
    std::vector<ItemProperty> properties;
    int value(Property p) const;  // sum of one-number properties of that kind (0 when none)
    bool has(Property p) const;
    // One line per property, as an item card shows them ("+35% Enhanced Damage", "Adds 3-9 Fire Damage").
    std::vector<std::string> describe() const;
};

// A unique: its name, the Fallout 2 weapon it is built on, its fixed properties and the level it can drop from.
struct UniqueWeapon {
    const char* name;
    const char* base;
    int level;
    std::vector<ItemProperty> properties;
};
const std::vector<UniqueWeapon>& uniqueWeapons();

struct DropChances {
    int itemPercent = 25;        // a monster drops a weapon at all (on top of what it carries)
    int magicFind = 0;           // percent, from Luck and gear: better qualities more often
};

class LootTable {
public:
    // The weapons that can drop: every weapon prototype that isn't hidden, a grenade, rock or quest piece.
    void load(const ItemLibrary& items);
    size_t baseCount() const { return bases_.size(); }

    // Rolls a weapon of `itemLevel`: the base is picked among weapons near that level (by damage), then the quality
    // (magic find raises the better ones), then its affixes or its unique. `pid` >= 0 forces the base.
    LootItem roll(int itemLevel, int magicFind, std::mt19937& rng, int32_t pid = -1) const;
    // A quality rolled the Diablo II way: unique, legendary, rare, magic, else normal; better with level and magic find.
    static Quality rollQuality(int itemLevel, int magicFind, std::mt19937& rng);
    // Rolls `quality` on a given base (for tests and set drops).
    LootItem make(const ItemProto& base, Quality quality, int itemLevel, std::mt19937& rng) const;

private:
    std::vector<const ItemProto*> bases_;
    const ItemLibrary* items_ = nullptr;
};

// The combat weapon a loot item makes on top of its plain one (weaponFrom): damage, attack rating (as weapon
// accuracy), speed, criticals, range, added energy damage and the legendary effect; and what it gives its wielder.
void applyLoot(const LootItem& item, Weapon* weapon);
void applyLootToWielder(const LootItem& item, Critter* c);
// Magic find from Luck: 5% per point above 5, nothing below.
int magicFindFromLuck(int luck);

}  // namespace canaveral
