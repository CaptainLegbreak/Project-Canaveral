// Weapons and armour that drop the way Diablo II's do (the owner's ruling): every piece a monster drops has a quality
// and an item level (the monster's level), and the better qualities carry affixes with Fallout's flavour and Diablo
// II's families and tiers.
//
//   Normal     white   the plain Fallout weapon or armour
//   Magic      blue    a prefix, a suffix or both ("Vicious 10mm Pistol of the Leech", "Ruby Leather Armor of the Fox")
//   Rare       yellow  three to six affixes and a made-up name ("Rust Fang", a Hunting Rifle; "Ash Hide", armour)
//   Legendary  orange  one Fallout 4 / 76 starred effect (Two Shot, Instigating, Bloodied, Bolstering, Sentinel's...) and
//                      one to three affixes: "Two Shot Assault Rifle", "Bolstering Combat Armor"
//   Unique     gold    named weapons and armour from across the series with fixed powers, each on the closest Fallout 2
//                      piece (lootdata.cpp lists them with the game they come from)
//
// Affixes come in Diablo II's families, each with tiers that unlock with item level (Jagged to Cruel damage, the
// Jackal to the Whale for life, Sturdy to Godly defense, Shimmering to Chromatic resist all...). Luck is magic find;
// gear adds more. Every property works in a fight (skirmish.cpp) or on its wearer (applyLootToWielder).
#pragma once

#include <random>
#include <string>
#include <vector>

#include "lootstats.h"
#include "protos.h"
#include "skirmish.h"

namespace canaveral {

enum class Quality { Normal, Magic, Rare, Legendary, Unique };
const char* qualityName(Quality q);
const char* propertyName(Property p);  // its identifier ("EnhancedDamage"), as the data tables write it

struct ItemProperty {
    Property property = Property::EnhancedDamage;
    int min = 0, max = 0;  // the rolled value is `min` for one-number properties; both for ranges
};

// Where an affix or effect can appear.
enum Slot : int {
    kMelee = 1, kRanged = 2, kWeapon = 3, kArmor = 4,
    // Accessories, Canaveral's take on Diablo II's helm, amulet, rings, boots and charms, on Fallout 2's own items:
    // Head (hats and glasses: the Mirrored Shades, Spectacles), Neck (dog tags, lockets, necklaces), Hand (gloves,
    // Pip-Boys, watches), Feet (the rubber boots), Charm (badges, talismans) and two Rings (the Key Ring's icon stands
    // in until a ring is drawn).
    kHead = 8, kNeck = 16, kHand = 32, kFeet = 64, kCharm = 128, kRing = 256,
    kAccessory = kHead | kNeck | kHand | kFeet | kCharm | kRing,
    kRingSecond = 512,  // where a character wears its second ring (never an item's slot)
    kAnySlot = kWeapon | kArmor | kAccessory
};
const char* slotName(int slot);  // "Head", "Neck", ... for one slot

// An affix: its name, the properties it gives, the item level it needs, its roll, its family (one per item) and slots.
struct Affix {
    const char* name;
    bool prefix;
    Property property;
    int level;
    int lo, hi;            // the value's range (one-number properties), or the minimum's range for damage
    int dlo, dhi;          // for damage ranges: the maximum's range (0: a one-number property)
    int family;
    int slots;
    Property second = Property::Count;  // a second property (Diablo II's Sharp/Fine... add damage and attack rating)
    int lo2 = 0, hi2 = 0;
};
const std::vector<Affix>& affixList();

// A legendary effect: the star, the properties it gives (most one, some two), and where it can appear.
struct LegendaryEffect {
    const char* name;
    int slots;
    std::vector<ItemProperty> properties;
    const char* source;  // "Fallout 4", "Fallout 76"
};
const std::vector<LegendaryEffect>& legendaryList();

// A unique: its name, the Fallout 2 piece it is built on, the level it drops from, its fixed properties and the game
// it comes from.
struct UniqueItem {
    std::string name, base;
    int level;
    std::vector<ItemProperty> properties;
    std::string source;
    std::string lore;  // one line on what it is in its own game
};
const std::vector<UniqueItem>& uniqueList();  // weapons and armour together

// One piece in the world.
struct LootItem {
    int32_t pid = -1;
    bool armor = false;
    int slot = 0;  // kMelee, kRanged, kArmor, or one accessory slot
    Quality quality = Quality::Normal;
    int itemLevel = 1;
    std::string name;  // "Vicious 10mm Pistol of the Leech", "Rust Fang", "That Gun"
    std::string base;  // the prototype's name
    std::vector<ItemProperty> properties;
    int value(Property p) const;  // sum of one-number properties of that kind (0 when none)
    bool has(Property p) const;
    // One line per property, as an item card shows them ("+35% Enhanced Damage", "Adds 3-9 Fire Damage").
    std::vector<std::string> describe() const;
    LootStats stats() const;
};

struct DropChances {
    int itemPercent = 25;      // a monster drops a weapon, armour or accessory at all (on top of what it carries)
    int armorPercent = 30;     // of those, armour
    int accessoryPercent = 25; // and accessories
};

class LootTable {
public:
    // What can drop: every weapon and armour prototype that isn't hidden, thrown, a quest piece or a unique's own.
    void load(const ItemLibrary& items);
    size_t baseCount() const { return weapons_.size() + armors_.size(); }
    size_t weaponBaseCount() const { return weapons_.size(); }
    size_t armorBaseCount() const { return armors_.size(); }
    size_t accessoryBaseCount() const { return accessories_.size(); }

    // Rolls a piece of `itemLevel`: weapon or armour, its base among those near that level, its quality (magic find
    // raises the better ones), then its affixes, legendary effect or unique. `pid` >= 0 forces the base.
    LootItem roll(int itemLevel, int magicFind, std::mt19937& rng, int32_t pid = -1, int armorPercent = 30,
                  int accessoryPercent = 25) const;
    // The accessory slot a prototype fills (0: none).
    static int accessorySlot(const ItemProto& p);
    static Quality rollQuality(int itemLevel, int magicFind, std::mt19937& rng);
    // A roll raised to at least `minimum` (an elite's drop: a unique boss's is at least Magic, a legendary enemy's at
    // least Legendary).
    LootItem rollAtLeast(int itemLevel, int magicFind, Quality minimum, std::mt19937& rng) const;
    LootItem make(const ItemProto& base, Quality quality, int itemLevel, std::mt19937& rng) const;
    // A unique by name (tests, quest rewards), at its own level.
    LootItem unique(const std::string& name) const;

private:
    std::vector<const ItemProto*> weapons_, armors_, accessories_;
    const ItemLibrary* items_ = nullptr;
};

// A weapon's properties onto the combat weapon (damage, attack rating, speed, criticals, range, added damage, the
// on-hit and legendary effects: Weapon::loot) and onto its wielder; armour's onto its wearer.
void applyLoot(const LootItem& item, Weapon* weapon);
void applyLootToWielder(const LootItem& item, Critter* c);
// Worn armour: its affixes raise the armour's Armor Class (Enhanced Defense counts against `baseArmorClass`).
void applyArmorLoot(const LootItem& item, int baseArmorClass, Critter* c);
// A worn accessory: its weapon-side affixes (attack rating, added damage, leech, criticals, speed, elements) join the
// wielded weapon's, as Diablo II's rings do; the rest are its wearer's.
void applyAccessoryLoot(const LootItem& item, Critter* c);
// Magic find from Luck: 5% per point above 5, nothing below.
int magicFindFromLuck(int luck);

}  // namespace canaveral
