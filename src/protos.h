// Item prototypes read from the game's own PRO files (proto\items\*.pro, named in items.lst), with their names from
// text\english\game\pro_item.msg: weapons, ammunition, armour, drugs. This is how Fallout's content is converted
// into Canaveral's (the owner's ruling: all Fallout content mostly converted): read from the player's own install,
// never committed.
//
// PRO files are big-endian. Every item starts with the same fields (id, name message, art, light, flags, kind,
// material, size, weight, value, inventory art, sound); the rest depends on the kind.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "dat.h"
#include "mapobjects.h"

namespace canaveral {

enum class DamageType { Normal = 0, Laser, Fire, Plasma, Electrical, Emp, Explosion, Count };
constexpr int kDamageTypes = int(DamageType::Count);
const char* damageTypeName(DamageType t);

struct WeaponProto {
    int animation = 0;        // which attack animation set (knife, club, pistol, rifle, ...)
    int minDamage = 0, maxDamage = 0;
    DamageType damageType = DamageType::Normal;
    int range1 = 0, range2 = 0;  // primary and secondary attack ranges
    int projectilePid = -1;
    int minStrength = 0;
    int apCost1 = 0, apCost2 = 0;
    int criticalFailure = 0;
    int perk = -1;
    int burstRounds = 0;
    int caliber = 0;
    int ammoPid = -1;
    int ammoCapacity = 0;
    char sound = 0;  // the weapon's sound code: its sounds are SOUND\SFX\W<kind><code>...
};

struct AmmoProto {
    int caliber = 0;
    int quantity = 0;
    int acModifier = 0, drModifier = 0;
    int damageMultiplier = 1, damageDivisor = 1;
};

struct ArmorProto {
    int armorClass = 0;
    std::array<int, kDamageTypes> resistance{};  // percent
    std::array<int, kDamageTypes> threshold{};
    int perk = -1;
};

struct DrugProto {
    std::array<int, 3> stats{};       // which stats it changes (-1 none; -2 a random amount between the first two)
    std::array<int, 3> immediate{};   // by how much, at once
    int delay1 = 0;                   // minutes until the second change
    std::array<int, 3> after1{};
    int delay2 = 0;
    std::array<int, 3> after2{};
    int addictionChance = 0;
};

struct ItemProto {
    int32_t pid = 0;
    std::string name;
    std::string description;
    ItemKind kind = ItemKind::Misc;
    int fid = -1, inventoryFid = -1;
    int weight = 0, cost = 0, size = 0;
    uint32_t flags = 0, extendedFlags = 0;
    // Fallout's hidden items (extended flag 0x08000000): a robot's or turret's built-in gun, a creature's natural
    // attack. They are used but never shown in an inventory, so they can't be looted.
    bool hidden() const { return (extendedFlags & 0x08000000u) != 0; }
    WeaponProto weapon;
    AmmoProto ammo;
    ArmorProto armor;
    DrugProto drug;
    // Canaveral's own items (canaveralitems.h): the Fallout Tactics item sprite whose inventory picture it shows
    // (a path inside spr-sprites_0.bos); empty for Fallout's items, which use inventoryFid.
    std::string picture;
    int donorInventoryFid = -1;  // a Canaveral item's donor's inventory picture, for engines without the Tactics art
};

// A critter prototype (proto\critters\*.pro, named in critters.lst, names in pro_crit.msg): its base statistics and
// those its prototype adds, its skills, team, AI packet and the experience it is worth.
struct CritterProto {
    int32_t pid = 0;
    std::string name;
    int fid = -1;
    int aiPacket = 0, team = 0;
    std::array<int, 7> special{};
    int maxHitPoints = 0, actionPoints = 0, armorClass = 0, meleeDamage = 0, sequence = 0, criticalChance = 0;
    std::array<int, kDamageTypes> threshold{}, resistance{};
    std::array<int, 18> skills{};  // points on top of SPECIAL's starting values
    int bodyType = 0;              // 0 biped, 1 quadruped, 2 robotic
    int experience = 0;            // awarded for the kill
    int killType = 0;
    DamageType damageType = DamageType::Normal;  // of its unarmed attacks (Fallout 2)
};

class CritterLibrary {
public:
    bool load(DatArchive& dat);
    const std::vector<CritterProto>& critters() const { return critters_; }
    const CritterProto* byName(const std::string& name) const;

private:
    std::vector<CritterProto> critters_;
};

bool parseCritterProto(const std::vector<uint8_t>& data, CritterProto* out);

// Every item prototype in an install.
class ItemLibrary {
public:
    bool load(DatArchive& dat);
    const std::vector<ItemProto>& items() const { return items_; }
    const ItemProto* byPid(int32_t pid) const;
    const ItemProto* byName(const std::string& name) const;  // first with this name (case-insensitive)
    // A library of given prototypes (tests).
    static ItemLibrary fromList(std::vector<ItemProto> list);
    // Adds a prototype (Canaveral's own items); false when its pid is taken.
    bool add(const ItemProto& p);

private:
    std::vector<ItemProto> items_;
    std::map<int32_t, size_t> byPid_;
};

// Reads one item PRO (false when it is too short for its kind).
bool parseItemProto(const std::vector<uint8_t>& data, ItemProto* out);

// Reads a .MSG file: "{number}{sound}{text}" entries.
std::map<int, std::string> parseMessages(const std::vector<uint8_t>& data);

}  // namespace canaveral
