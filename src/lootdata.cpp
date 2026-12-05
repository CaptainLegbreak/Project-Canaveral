// The loot tables: affixes in Diablo II's families and tiers with Fallout's names beside them, the Fallout 4 and 76
// legendary effects, and the uniques from across the series (Fallout, Fallout 2, Fallout 3, New Vegas, Fallout 4,
// Fallout 76 and their add-ons). Names and what the items do in their own games come from the Fallout wikis; the
// numbers are Canaveral's, on Diablo II's scale. Each unique sits on the Fallout 2 weapon or armour closest to its
// original (a .357 on the .44 Magnum Revolver, a machete on the Wakizashi Blade, a lever-action on the Hunting Rifle).
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sstream>

#include "loot.h"

namespace canaveral {
namespace {
using P = Property;
constexpr int M = kMelee, R = kRanged, W = kWeapon, A = kArmor, ANY = kAnySlot;
}  // namespace

const char* propertyName(Property p) {
    static const char* kNames[] = {
        "EnhancedDamage", "AddedDamage", "AttackRating", "AttackSpeed", "CriticalChance", "DeadlyStrike",
        "CrushingBlow", "OpenWounds", "LifeLeech", "LifeAfterKill", "Knockback", "Slow", "Fear", "IgnoreDefense",
        "FireDamage", "ElectricalDamage", "PlasmaDamage", "LaserDamage", "EmpDamage", "PoisonDamage", "VsHumans",
        "VsMutants", "VsGhouls", "VsRobots", "VsAnimals", "VsInsects", "VsAliens", "Range", "WeaponSkill", "Strength",
        "Perception", "Endurance", "Charisma", "Intelligence", "Agility", "Luck", "AllSpecial", "Life", "LifeRegen",
        "MagicFind", "CapsFind", "EnhancedDefense", "Defense", "DamageThreshold", "ResistNormal", "ResistLaser",
        "ResistFire", "ResistPlasma", "ResistElectrical", "ResistEmp", "ResistExplosion", "ResistAll", "DamageReduced",
        "FasterRun", "FasterHitRecovery", "Thorns", "Sneak", "PoisonResist", "ReduceVsHumans", "ReduceVsMutants",
        "ReduceVsGhouls", "ReduceVsRobots", "ReduceVsAnimals", "ReduceVsInsects", "ReduceVsAliens", "TwoShot",
        "Instigating", "Explosive", "Executioners", "Penetrating", "Vampires", "Bloodied", "Berserkers", "Furious",
        "LuckyCrits", "Nocturnal", "Staggering", "Wounding", "Incendiary", "Irradiated", "Violent", "Bolstering",
        "Vanguards", "Cavaliers", "Sentinels", "Chameleon", "Punishing", "Martyrs", "Duelists", "Unyielding",
        "Regenerating", "LifeSaving", "AutoStim", "NocturnalArmor"};
    static_assert(sizeof(kNames) / sizeof(kNames[0]) == size_t(Property::Count), "a name for every property");
    return int(p) >= 0 && p < Property::Count ? kNames[int(p)] : "";
}

namespace {

// "EnhancedDamage:40 FireDamage:5-15 Luck:2" -> properties.
std::vector<ItemProperty> parseProps(const char* text) {
    std::vector<ItemProperty> out;
    std::istringstream in(text);
    std::string tok;
    while (in >> tok) {
        const size_t colon = tok.find(':');
        const std::string name = tok.substr(0, colon);
        ItemProperty ip;
        bool found = false;
        for (int k = 0; k < int(Property::Count); ++k)
            if (name == propertyName(Property(k))) {
                ip.property = Property(k);
                found = true;
            }
        if (!found) continue;
        if (colon != std::string::npos) {
            const std::string v = tok.substr(colon + 1);
            ip.min = std::atoi(v.c_str());
            const size_t dash = v.find('-', 1);
            ip.max = dash == std::string::npos ? ip.min : std::atoi(v.c_str() + dash + 1);
        } else {
            ip.min = ip.max = 1;  // a flag (IgnoreDefense, LuckyCrits)
        }
        out.push_back(ip);
    }
    return out;
}

}  // namespace

// clang-format off
const std::vector<Affix>& affixList() {
    static const std::vector<Affix> list = {
        // ---------- Weapon prefixes ----------
        // Enhanced damage: Diablo II's names, and Fallout's beside them (family 1).
        {"Jagged",        true, P::EnhancedDamage, 1,  10, 20, 0, 0, 1, W},
        {"Improved",      true, P::EnhancedDamage, 1,  10, 20, 0, 0, 1, W},
        {"Deadly",        true, P::EnhancedDamage, 5,  21, 30, 0, 0, 1, W},
        {"Vicious",       true, P::EnhancedDamage, 9,  31, 40, 0, 0, 1, W},
        {"Tuned",         true, P::EnhancedDamage, 9,  31, 40, 0, 0, 1, W},
        {"Brutal",        true, P::EnhancedDamage, 13, 41, 50, 0, 0, 1, W},
        {"Massive",       true, P::EnhancedDamage, 18, 51, 65, 0, 0, 1, W},
        {"Masterwork",    true, P::EnhancedDamage, 18, 51, 65, 0, 0, 1, W},
        {"Savage",        true, P::EnhancedDamage, 24, 66, 80, 0, 0, 1, W},
        {"Merciless",     true, P::EnhancedDamage, 30, 81, 100, 0, 0, 1, W},
        {"Pre-War",       true, P::EnhancedDamage, 30, 81, 100, 0, 0, 1, W},
        {"Ferocious",     true, P::EnhancedDamage, 36, 101, 200, 0, 0, 1, W},
        {"Cruel",         true, P::EnhancedDamage, 42, 201, 300, 0, 0, 1, W},
        {"Experimental",  true, P::EnhancedDamage, 42, 201, 300, 0, 0, 1, W},
        // Damage and attack rating together: Diablo II's Sharp to Master's (family 1 too: one damage prefix).
        {"Sharp",         true, P::EnhancedDamage, 3,  10, 20, 0, 0, 1, W, P::AttackRating, 5, 10},
        {"Fine",          true, P::EnhancedDamage, 8,  21, 30, 0, 0, 1, W, P::AttackRating, 11, 20},
        {"Warrior's",     true, P::EnhancedDamage, 13, 31, 40, 0, 0, 1, W, P::AttackRating, 21, 30},
        {"Soldier's",     true, P::EnhancedDamage, 18, 41, 50, 0, 0, 1, W, P::AttackRating, 31, 40},
        {"Knight's",      true, P::EnhancedDamage, 24, 51, 65, 0, 0, 1, W, P::AttackRating, 41, 50},
        {"Lord's",        true, P::EnhancedDamage, 30, 66, 80, 0, 0, 1, W, P::AttackRating, 51, 65},
        {"King's",        true, P::EnhancedDamage, 36, 81, 100, 0, 0, 1, W, P::AttackRating, 66, 80},
        {"Master's",      true, P::EnhancedDamage, 42, 101, 120, 0, 0, 1, W, P::AttackRating, 81, 100},
        // Attack rating: Diablo II's metals, and Fallout's sights (family 2).
        {"Bronze",        true, P::AttackRating, 1,  5, 10, 0, 0, 2, W},
        {"Calibrated",    true, P::AttackRating, 1,  5, 10, 0, 0, 2, W},
        {"Iron",          true, P::AttackRating, 4,  11, 20, 0, 0, 2, W},
        {"Steel",         true, P::AttackRating, 8,  21, 30, 0, 0, 2, W},
        {"Scoped",        true, P::AttackRating, 8,  21, 30, 0, 0, 2, R},
        {"Silver",        true, P::AttackRating, 13, 31, 45, 0, 0, 2, W},
        {"Gold",          true, P::AttackRating, 18, 46, 60, 0, 0, 2, W},
        {"Precision",     true, P::AttackRating, 18, 46, 60, 0, 0, 2, W},
        {"Platinum",      true, P::AttackRating, 25, 61, 80, 0, 0, 2, W},
        {"Meteoric",      true, P::AttackRating, 33, 81, 100, 0, 0, 2, W},
        {"Targeting",     true, P::AttackRating, 33, 81, 100, 0, 0, 2, R},
        // Fallout's actions and triggers: faster attacks as a prefix (family 3).
        {"Oiled",         true, P::AttackSpeed, 1,  10, 10, 0, 0, 3, W},
        {"Hair-Trigger",  true, P::AttackSpeed, 10, 20, 20, 0, 0, 3, R},
        {"Balanced",      true, P::AttackSpeed, 10, 20, 20, 0, 0, 3, M},
        {"Automatic",     true, P::AttackSpeed, 22, 30, 30, 0, 0, 3, R},
        // Flat damage (family 4).
        {"Heavy",         true, P::AddedDamage, 1,  1, 2, 2, 4, 4, W},
        {"Spiked",        true, P::AddedDamage, 6,  2, 4, 5, 8, 4, M},
        {"Hollow-Point",  true, P::AddedDamage, 6,  2, 4, 5, 8, 4, R},
        {"Serrated",      true, P::AddedDamage, 14, 4, 7, 9, 14, 4, M},
        {"Magnum",        true, P::AddedDamage, 14, 4, 7, 9, 14, 4, R},
        {"Savage-Edged",  true, P::AddedDamage, 26, 8, 12, 15, 24, 4, M},
        {"Hot-Loaded",    true, P::AddedDamage, 26, 8, 12, 15, 24, 4, R},
        // Energy (family 5): Fallout's mods and ammunition.
        {"Incendiary",    true, P::FireDamage, 3,  1, 3, 4, 8, 5, W},
        {"Napalm",        true, P::FireDamage, 15, 6, 10, 14, 24, 5, W},
        {"Electrified",   true, P::ElectricalDamage, 5, 1, 2, 6, 12, 5, W},
        {"Tesla",         true, P::ElectricalDamage, 18, 2, 6, 20, 36, 5, W},
        {"Plasma-Charged",true, P::PlasmaDamage, 8,  4, 6, 8, 14, 5, W},
        {"Overcharged",   true, P::PlasmaDamage, 22, 10, 16, 22, 34, 5, W},
        {"Photonic",      true, P::LaserDamage, 6,  3, 5, 6, 10, 5, W},
        {"Coherent",      true, P::LaserDamage, 20, 8, 12, 16, 26, 5, W},
        {"Pulse",         true, P::EmpDamage, 6,  10, 15, 20, 30, 5, W},
        {"Ionized",       true, P::EmpDamage, 20, 25, 35, 45, 70, 5, W},
        // Critical chance (family 6).
        {"Precise",       true, P::CriticalChance, 1,  3, 5, 0, 0, 6, W},
        {"Keen",          true, P::CriticalChance, 10, 6, 10, 0, 0, 6, W},
        {"Lethal",        true, P::CriticalChance, 22, 11, 15, 0, 0, 6, W},
        // Range, skill, and armour-piercing (families 7-9).
        {"Long-Barreled", true, P::Range, 6, 1, 2, 0, 0, 7, R},
        {"Veteran's",     true, P::WeaponSkill, 5,  5, 10, 0, 0, 8, W},
        {"Ranger's",      true, P::WeaponSkill, 15, 11, 20, 0, 0, 8, W},
        {"Elite",         true, P::WeaponSkill, 28, 21, 30, 0, 0, 8, W},
        {"Armor-Piercing",true, P::IgnoreDefense, 14, 1, 1, 0, 0, 9, R},
        {"Defense-Breaking",true,P::IgnoreDefense, 14, 1, 1, 0, 0, 9, M},

        // ---------- Weapon suffixes ----------
        // Attack speed: Diablo II's Readiness to Quickness (family 20).
        {"of Readiness",  false, P::AttackSpeed, 1,  10, 10, 0, 0, 20, W},
        {"of Alacrity",   false, P::AttackSpeed, 10, 20, 20, 0, 0, 20, W},
        {"of Swiftness",  false, P::AttackSpeed, 20, 30, 30, 0, 0, 20, W},
        {"of Quickness",  false, P::AttackSpeed, 32, 40, 40, 0, 0, 20, W},
        // Life stolen: the Leech to the Vampire, and the Ghoul (family 21).
        {"of the Leech",  false, P::LifeLeech, 4,  3, 4, 0, 0, 21, W},
        {"of the Locust", false, P::LifeLeech, 12, 5, 7, 0, 0, 21, W},
        {"of the Lamprey",false, P::LifeLeech, 22, 8, 9, 0, 0, 21, W},
        {"of the Ghoul",  false, P::LifeLeech, 22, 8, 9, 0, 0, 21, W},
        {"of the Vampire",false, P::LifeLeech, 34, 10, 12, 0, 0, 21, W},
        // Added maximum damage: Diablo II's Craftsmanship to Slaughter (family 22).
        {"of Craftsmanship", false, P::AddedDamage, 1,  1, 1, 2, 3, 22, W},
        {"of Quality",    false, P::AddedDamage, 5,  1, 2, 4, 6, 22, W},
        {"of Maiming",    false, P::AddedDamage, 10, 2, 3, 7, 10, 22, W},
        {"of Slaying",    false, P::AddedDamage, 16, 3, 4, 11, 15, 22, W},
        {"of Gore",       false, P::AddedDamage, 22, 4, 6, 16, 20, 22, W},
        {"of Carnage",    false, P::AddedDamage, 28, 6, 8, 21, 28, 22, W},
        {"of Slaughter",  false, P::AddedDamage, 36, 8, 12, 29, 40, 22, W},
        // Elements: Flame, Shock, Blight and Frost (Frost slows, as cold does) (families 23-26).
        {"of Flame",      false, P::FireDamage, 2,  1, 2, 3, 6, 23, W},
        {"of Fire",       false, P::FireDamage, 10, 3, 6, 8, 14, 23, W},
        {"of Burning",    false, P::FireDamage, 20, 8, 12, 18, 28, 23, W},
        {"of Incineration",false,P::FireDamage, 32, 15, 22, 32, 50, 23, W},
        {"of Shock",      false, P::ElectricalDamage, 2, 1, 1, 4, 8, 24, W},
        {"of Lightning",  false, P::ElectricalDamage, 12, 1, 3, 14, 24, 24, W},
        {"of Thunder",    false, P::ElectricalDamage, 22, 2, 5, 26, 40, 24, W},
        {"of Storms",     false, P::ElectricalDamage, 34, 3, 8, 45, 70, 24, W},
        {"of Blight",     false, P::PoisonDamage, 3,  4, 8, 8, 12, 25, W},
        {"of Venom",      false, P::PoisonDamage, 12, 12, 20, 24, 36, 25, W},
        {"of Pestilence", false, P::PoisonDamage, 24, 30, 45, 50, 80, 25, W},
        {"of Anthrax",    false, P::PoisonDamage, 36, 60, 90, 100, 150, 25, W},
        {"of Frost",      false, P::Slow, 4,  10, 15, 0, 0, 26, W},
        {"of Icicle",     false, P::Slow, 12, 16, 25, 0, 0, 26, W},
        {"of the Glacier",false, P::Slow, 22, 26, 35, 0, 0, 26, W},
        {"of Winter",     false, P::Slow, 34, 36, 50, 0, 0, 26, W},
        // Fallout's perks as the deadlier hits (families 27-31).
        {"of the Sniper",           false, P::DeadlyStrike, 8,  5, 10, 0, 0, 27, W},
        {"of the Mysterious Stranger", false, P::DeadlyStrike, 20, 11, 20, 0, 0, 27, W},
        {"of the Slugger",          false, P::CrushingBlow, 10, 10, 20, 0, 0, 28, M},
        {"of the Iron Fist",        false, P::CrushingBlow, 24, 21, 35, 0, 0, 28, M},
        {"of the Tank Killer",      false, P::CrushingBlow, 24, 10, 20, 0, 0, 28, R},
        {"of the Bloody Mess",      false, P::OpenWounds, 6,  10, 20, 0, 0, 29, W},
        {"of Evisceration",         false, P::OpenWounds, 18, 25, 35, 0, 0, 29, W},
        {"of Super Slam",           false, P::Knockback, 5,  15, 15, 0, 0, 30, M},
        {"of the Stonewall",        false, P::Knockback, 18, 25, 25, 0, 0, 30, W},
        {"of Intimidation",         false, P::Fear, 6,  10, 10, 0, 0, 31, W},
        {"of Terror",               false, P::Fear, 18, 25, 25, 0, 0, 31, W},
        {"of the Cannibal",         false, P::LifeAfterKill, 3,  3, 5, 0, 0, 32, W},
        {"of the Feast",            false, P::LifeAfterKill, 16, 6, 10, 0, 0, 32, W},
        // Against kinds of enemy: the Fallout perks and factions that know them (family 33).
        {"of Manhunting",           false, P::VsHumans, 6, 20, 40, 0, 0, 33, W},
        {"of the Brotherhood",      false, P::VsMutants, 6, 20, 40, 0, 0, 33, W},
        {"of the Necropolis",       false, P::VsGhouls, 6, 25, 50, 0, 0, 33, W},
        {"of Robotics Expertise",   false, P::VsRobots, 6, 25, 50, 0, 0, 33, W},
        {"of the Trapper",          false, P::VsAnimals, 4, 25, 50, 0, 0, 33, W},
        {"of Pest Control",         false, P::VsInsects, 4, 25, 50, 0, 0, 33, W},
        {"of the Zetans",           false, P::VsAliens, 20, 30, 60, 0, 0, 33, W},

        // ---------- Armour prefixes ----------
        // Enhanced defense: Diablo II's Sturdy to Godly, and Fallout's armour mods (family 40).
        {"Sturdy",        true, P::EnhancedDefense, 1,  10, 20, 0, 0, 40, A},
        {"Lined",         true, P::EnhancedDefense, 1,  10, 20, 0, 0, 40, A},
        {"Strong",        true, P::EnhancedDefense, 6,  21, 30, 0, 0, 40, A},
        {"Glorious",      true, P::EnhancedDefense, 12, 31, 40, 0, 0, 40, A},
        {"Ballistic-Weave",true,P::EnhancedDefense, 12, 31, 40, 0, 0, 40, A},
        {"Blessed",       true, P::EnhancedDefense, 18, 41, 50, 0, 0, 40, A},
        {"Saintly",       true, P::EnhancedDefense, 24, 51, 65, 0, 0, 40, A},
        {"Holy",          true, P::EnhancedDefense, 30, 66, 80, 0, 0, 40, A},
        {"Pre-War Plated",true, P::EnhancedDefense, 30, 66, 80, 0, 0, 40, A},
        {"Godly",         true, P::EnhancedDefense, 38, 81, 100, 0, 0, 40, A},
        // Armor Class and damage threshold: Fallout 4's armour mods (families 41, 42).
        {"Padded",        true, P::Defense, 1,  3, 5, 0, 0, 41, A},
        {"Plated",        true, P::Defense, 10, 6, 10, 0, 0, 41, A},
        {"Shielded",      true, P::Defense, 22, 11, 18, 0, 0, 41, A},
        {"Hardened",      true, P::DamageThreshold, 4,  1, 2, 0, 0, 42, A},
        {"Reinforced",    true, P::DamageThreshold, 14, 3, 4, 0, 0, 42, A},
        {"Dense",         true, P::DamageThreshold, 26, 5, 7, 0, 0, 42, A},
        // Single resistances: Diablo II's gems and Fallout's linings (family 43).
        {"Kevlar",        true, P::ResistNormal, 1,  5, 10, 0, 0, 43, A},
        {"Composite",     true, P::ResistNormal, 14, 11, 20, 0, 0, 43, A},
        {"Reflective",    true, P::ResistLaser, 1,  5, 10, 0, 0, 43, A},
        {"Mirrored",      true, P::ResistLaser, 14, 11, 20, 0, 0, 43, A},
        {"Garnet",        true, P::ResistFire, 1,  5, 10, 0, 0, 43, A},
        {"Ruby",          true, P::ResistFire, 14, 11, 20, 0, 0, 43, A},
        {"Jade",          true, P::ResistPlasma, 4,  5, 10, 0, 0, 43, A},
        {"Emerald",       true, P::ResistPlasma, 16, 11, 20, 0, 0, 43, A},
        {"Amber",         true, P::ResistElectrical, 1, 5, 10, 0, 0, 43, A},
        {"Coral",         true, P::ResistElectrical, 14, 11, 20, 0, 0, 43, A},
        {"Grounded",      true, P::ResistEmp, 1,  10, 20, 0, 0, 43, A},
        {"Faraday",       true, P::ResistEmp, 14, 21, 40, 0, 0, 43, A},
        {"Blast-Padded",  true, P::ResistExplosion, 1,  5, 10, 0, 0, 43, A},
        {"Bomb-Proof",    true, P::ResistExplosion, 14, 11, 20, 0, 0, 43, A},
        // Resist all: Diablo II's Shimmering to Chromatic (family 44).
        {"Shimmering",    true, P::ResistAll, 5,  3, 5, 0, 0, 44, A},
        {"Rainbow",       true, P::ResistAll, 14, 6, 8, 0, 0, 44, A},
        {"Scintillating", true, P::ResistAll, 24, 9, 12, 0, 0, 44, A},
        {"Prismatic",     true, P::ResistAll, 34, 13, 16, 0, 0, 44, A},
        {"Chromatic",     true, P::ResistAll, 42, 17, 20, 0, 0, 44, A},

        // ---------- Suffixes on anything ----------
        // Life: Diablo II's Jackal to Whale, and Fallout's wastelanders (family 60).
        {"of the Jackal",     false, P::Life, 1,  5, 10, 0, 0, 60, ANY},
        {"of the Wastes",     false, P::Life, 1,  5, 10, 0, 0, 60, ANY},
        {"of the Fox",        false, P::Life, 5,  11, 20, 0, 0, 60, ANY},
        {"of the Wolf",       false, P::Life, 10, 21, 30, 0, 0, 60, ANY},
        {"of the Survivor",   false, P::Life, 10, 21, 30, 0, 0, 60, ANY},
        {"of the Tiger",      false, P::Life, 16, 31, 40, 0, 0, 60, ANY},
        {"of the Mammoth",    false, P::Life, 22, 41, 60, 0, 0, 60, ANY},
        {"of the Lone Wanderer", false, P::Life, 22, 41, 60, 0, 0, 60, ANY},
        {"of the Colossus",   false, P::Life, 30, 61, 80, 0, 0, 60, ANY},
        {"of the Whale",      false, P::Life, 40, 81, 120, 0, 0, 60, ANY},
        // Regeneration (family 61).
        {"of Regeneration",   false, P::LifeRegen, 3,  2, 3, 0, 0, 61, ANY},
        {"of Regrowth",       false, P::LifeRegen, 14, 4, 6, 0, 0, 61, ANY},
        {"of Revivification", false, P::LifeRegen, 28, 7, 10, 0, 0, 61, ANY},
        // SPECIAL (families 62-69): Diablo II's Strength / Dexterity / Vitality names where they fit.
        {"of Strength",   false, P::Strength, 3,  1, 1, 0, 0, 62, ANY},
        {"of Might",      false, P::Strength, 14, 2, 2, 0, 0, 62, ANY},
        {"of the Ox",     false, P::Strength, 28, 3, 3, 0, 0, 62, ANY},
        {"of the Eagle",  false, P::Perception, 3,  1, 1, 0, 0, 63, ANY},
        {"of the Hawk",   false, P::Perception, 14, 2, 2, 0, 0, 63, ANY},
        {"of Vita",       false, P::Endurance, 3,  1, 1, 0, 0, 64, ANY},
        {"of Vigor",      false, P::Endurance, 14, 2, 2, 0, 0, 64, ANY},
        {"of the Titan",  false, P::Endurance, 28, 3, 3, 0, 0, 64, ANY},
        {"of Charm",      false, P::Charisma, 3,  1, 1, 0, 0, 65, ANY},
        {"of Command",    false, P::Charisma, 14, 2, 2, 0, 0, 65, ANY},
        {"of the Mind",   false, P::Intelligence, 3, 1, 1, 0, 0, 66, ANY},
        {"of the Sage",   false, P::Intelligence, 14, 2, 2, 0, 0, 66, ANY},
        {"of Dexterity",  false, P::Agility, 3,  1, 1, 0, 0, 67, ANY},
        {"of Skill",      false, P::Agility, 14, 2, 2, 0, 0, 67, ANY},
        {"of Perfection", false, P::Agility, 28, 3, 3, 0, 0, 67, ANY},
        {"of Chance",     false, P::Luck, 3,  1, 1, 0, 0, 68, ANY},
        {"of the Gambler",false, P::Luck, 14, 2, 2, 0, 0, 68, ANY},
        {"of the Vault",  false, P::AllSpecial, 20, 1, 1, 0, 0, 69, ANY},
        {"of the Overseer",false,P::AllSpecial, 36, 2, 2, 0, 0, 69, ANY},
        // Finding: Diablo II's magic and gold find (families 70, 71).
        {"of the Scavenger",  false, P::MagicFind, 5,  5, 15, 0, 0, 70, ANY},
        {"of the Prospector", false, P::MagicFind, 15, 16, 25, 0, 0, 70, ANY},
        {"of Fortune",        false, P::MagicFind, 30, 26, 40, 0, 0, 70, ANY},
        {"of Greed",          false, P::CapsFind, 1,  20, 40, 0, 0, 71, ANY},
        {"of Wealth",         false, P::CapsFind, 12, 41, 80, 0, 0, 71, ANY},
        {"of the Fortune Finder", false, P::CapsFind, 25, 81, 120, 0, 0, 71, ANY},

        // ---------- Armour suffixes ----------
        {"of Balance",        false, P::FasterHitRecovery, 3,  10, 10, 0, 0, 80, A},
        {"of Stability",      false, P::FasterHitRecovery, 14, 17, 17, 0, 0, 80, A},
        {"of Equilibrium",    false, P::FasterHitRecovery, 26, 24, 24, 0, 0, 80, A},
        {"of Pacing",         false, P::FasterRun, 3,  10, 10, 0, 0, 81, A},
        {"of Haste",          false, P::FasterRun, 14, 20, 20, 0, 0, 81, A},
        {"of Speed",          false, P::FasterRun, 26, 30, 30, 0, 0, 81, A},
        {"of Thorns",         false, P::Thorns, 1,  1, 3, 0, 0, 82, A},
        {"of Spikes",         false, P::Thorns, 8,  4, 6, 0, 0, 82, A},
        {"of Razors",         false, P::Thorns, 16, 7, 10, 0, 0, 82, A},
        {"of Swords",         false, P::Thorns, 28, 11, 20, 0, 0, 82, A},
        {"of Protection",     false, P::DamageReduced, 3,  1, 2, 0, 0, 83, A},
        {"of Deflecting",     false, P::DamageReduced, 12, 3, 4, 0, 0, 83, A},
        {"of Guarding",       false, P::DamageReduced, 22, 5, 7, 0, 0, 83, A},
        {"of Negation",       false, P::DamageReduced, 34, 8, 12, 0, 0, 83, A},
        {"of Shadows",        false, P::Sneak, 3,  5, 10, 0, 0, 84, A},
        {"of the Silent Runner", false, P::Sneak, 14, 11, 20, 0, 0, 84, A},
        {"of the Ghost",      false, P::Sneak, 26, 21, 30, 0, 0, 84, A},
        {"of Antivenom",      false, P::PoisonResist, 3,  10, 20, 0, 0, 85, A},
        {"of Immunity",       false, P::PoisonResist, 16, 21, 40, 0, 0, 85, A},
        {"of the Vault Guard",false, P::ReduceVsHumans, 10, 5, 10, 0, 0, 86, A},
        {"of the Paladin",    false, P::ReduceVsMutants, 10, 5, 10, 0, 0, 86, A},
        {"of the Rad-Proof",  false, P::ReduceVsGhouls, 10, 5, 10, 0, 0, 86, A},
        {"of the Mechanic",   false, P::ReduceVsRobots, 10, 5, 10, 0, 0, 86, A},
        {"of the Rancher",    false, P::ReduceVsAnimals, 10, 5, 10, 0, 0, 86, A},
        {"of the Bug Hunter", false, P::ReduceVsInsects, 10, 5, 10, 0, 0, 86, A},
    };
    return list;
}

const std::vector<LegendaryEffect>& legendaryList() {
    static const std::vector<LegendaryEffect> list = [] {
        struct Row { const char* name; int slots; const char* props; const char* source; };
        static const Row rows[] = {
            // Weapons.
            {"Two Shot",         R, "TwoShot:75",            "Fallout 4"},
            {"Instigating",      W, "Instigating:100",       "Fallout 4"},
            {"Explosive",        R, "Explosive:10-20",       "Fallout 4"},
            {"Executioner's",    W, "Executioners:50",       "Fallout 76"},
            {"Penetrating",      W, "Penetrating:30",        "Fallout 4"},
            {"Anti-Armor",       W, "Penetrating:50",        "Fallout 76"},
            {"Vampire's",        W, "Vampires:3",            "Fallout 4"},
            {"Bloodied",         W, "Bloodied:95",           "Fallout 4"},
            {"Berserker's",      W, "Berserkers:100",        "Fallout 4"},
            {"Furious",          W, "Furious:15",            "Fallout 4"},
            {"Lucky",            W, "LuckyCrits:1 CriticalChance:5", "Fallout 4"},
            {"Nocturnal",        W, "Nocturnal:50",          "Fallout 4"},
            {"Staggering",       W, "Staggering:25",         "Fallout 4"},
            {"Wounding",         W, "Wounding:25",           "Fallout 4"},
            {"Incendiary",       W, "Incendiary:15",         "Fallout 4"},
            {"Irradiated",       W, "Irradiated:30",         "Fallout 4"},
            {"Poisoner's",       W, "PoisonDamage:10-20",    "Fallout 4"},
            {"Violent",          W, "Violent:25",            "Fallout 4"},
            {"Powerful",         W, "EnhancedDamage:25",     "Fallout 4"},
            {"Rapid",            W, "AttackSpeed:25",        "Fallout 4"},
            {"Never-Ending",     R, "AttackSpeed:15 AttackRating:10", "Fallout 4"},
            {"Freezing",         W, "Slow:30 EmpDamage:5-10", "Fallout 4"},
            {"Kneecapper",       W, "Slow:20",               "Fallout 4"},
            {"Crippling",        W, "Slow:25 OpenWounds:10", "Fallout 4"},
            {"Plasma Infused",   W, "PlasmaDamage:5-15",     "Fallout 4"},
            {"Assassin's",       W, "VsHumans:50",           "Fallout 4"},
            {"Mutant Slayer's",  W, "VsMutants:50",          "Fallout 4"},
            {"Ghoul Slayer's",   W, "VsGhouls:50",           "Fallout 4"},
            {"Troubleshooter's", W, "VsRobots:50",           "Fallout 4"},
            {"Hunter's",         W, "VsAnimals:50",          "Fallout 4"},
            {"Exterminator's",   W, "VsInsects:50",          "Fallout 4"},
            {"Hitman's",         R, "EnhancedDamage:10 AttackRating:20", "Fallout 4"},
            {"Stalker's",        W, "AttackRating:40",       "Fallout 76"},
            {"Suppressor's",     W, "Fear:20",               "Fallout 76"},
            {"Medic's",          W, "LifeAfterKill:8",       "Fallout 76"},
            {"Junkie's",         W, "EnhancedDamage:30 Endurance:-1", "Fallout 4"},
            {"Defiant",          W, "DeadlyStrike:15",       "Fallout 4"},
            {"Relentless",       W, "CriticalChance:8 AttackSpeed:10", "Fallout 4"},
            {"Quad",             R, "AttackSpeed:20 Range:1", "Fallout 76"},
            // Armour.
            {"Assassin's",       A, "ReduceVsHumans:15",     "Fallout 4"},
            {"Mutant Slayer's",  A, "ReduceVsMutants:15",    "Fallout 4"},
            {"Ghoul Slayer's",   A, "ReduceVsGhouls:15",     "Fallout 4"},
            {"Troubleshooter's", A, "ReduceVsRobots:15",     "Fallout 4"},
            {"Hunter's",         A, "ReduceVsAnimals:15",    "Fallout 4"},
            {"Exterminator's",   A, "ReduceVsInsects:15",    "Fallout 4"},
            {"Bolstering",       A, "Bolstering:35",         "Fallout 4"},
            {"Vanguard's",       A, "Vanguards:35",          "Fallout 76"},
            {"Cavalier's",       A, "Cavaliers:15",          "Fallout 4"},
            {"Sentinel's",       A, "Sentinels:15",          "Fallout 4"},
            {"Titan's",          A, "Sentinels:15 Defense:5","Fallout 4"},
            {"Chameleon",        A, "Chameleon:30",          "Fallout 4"},
            {"Punishing",        A, "Punishing:10",          "Fallout 4"},
            {"Martyr's",         A, "Martyrs:30",            "Fallout 4"},
            {"Duelist's",        A, "Duelists:10",           "Fallout 4"},
            {"Unyielding",       A, "Unyielding:15 AllSpecial:1", "Fallout 76"},
            {"Regenerating",     A, "Regenerating:6",        "Fallout 76"},
            {"Life Saving",      A, "LifeSaving:50",         "Fallout 76"},
            {"Auto Stim",        A, "AutoStim:25",           "Fallout 76"},
            {"Nocturnal",        A, "NocturnalArmor:15",     "Fallout 76"},
            {"Cunning",          A, "Agility:1 Perception:1","Fallout 4"},
            {"Fortifying",       A, "Strength:1 Endurance:1","Fallout 4"},
            {"Sharp",            A, "Charisma:1 Intelligence:1", "Fallout 4"},
            {"Lucky",            A, "Luck:2",                "Fallout 4"},
            {"Powered",          A, "AttackSpeed:10",        "Fallout 4"},
            {"Sprinter's",       A, "FasterRun:15",          "Fallout 4"},
            {"Herbalist's",      A, "PoisonResist:25",       "Fallout 4"},
            {"Acrobat's",        A, "FasterHitRecovery:25",  "Fallout 4"},
            {"Weightless",       A, "FasterRun:10 Agility:1","Fallout 76"},
            {"Zealot's",         A, "ReduceVsAliens:15",     "Fallout 76"},
        };
        std::vector<LegendaryEffect> out;
        for (const Row& r : rows) out.push_back({r.name, r.slots, parseProps(r.props), r.source});
        return out;
    }();
    return list;
}

const std::vector<UniqueItem>& uniqueList() {
    static const std::vector<UniqueItem> list = [] {
        struct Row { const char* name; const char* base; int level; const char* props; const char* source; const char* lore; };
        static const Row rows[] = {
            // ===================== WEAPONS =====================
            // ----- Fallout and Fallout 2 -----
            {"Red Ryder LE", "Red Ryder LE BB Gun", 3, "AttackRating:50 CriticalChance:25 Luck:1", "Fallout", "the limited-edition BB gun from the Hub"},
            {"Alien Blaster", "Alien Blaster", 25, "CriticalChance:30 PlasmaDamage:10-20 LuckyCrits", "Fallout", "the Wild Wasteland's ray gun"},
            {"Solar Scorcher", "Solar Scorcher", 22, "FireDamage:10-30 EnhancedDamage:40 LifeRegen:5", "Fallout 2", "recharges in sunlight"},
            {"\"Little Jesus\"", "\"Little Jesus\"", 8, "EnhancedDamage:60 AttackSpeed:20 CriticalChance:10", "Fallout 2", "Lil' Jesus Mordino's blade"},
            {"Bridgekeeper's Cudgel", "Club", 12, "EnhancedDamage:80 Knockback:25 Intelligence:1", "Fallout 2", "what the Bridgekeeper keeps under his robes"},
            {"Holy Hand Spear", "Sharpened Spear", 6, "EnhancedDamage:50 VsMutants:40 Charisma:1", "Fallout 2", "for the Arroyo elders' rites"},
            {"Mega Power Fist of Frank Horrigan", "Mega Power Fist", 30, "EnhancedDamage:120 CrushingBlow:25 Strength:2", "Fallout 2", "the Enclave's monster's fist"},
            {"Pancor of the Den", "Pancor Jackhammer", 18, "AttackSpeed:20 OpenWounds:20 VsHumans:30", "Fallout 2", "a slaver's favourite"},
            {"Bozar of the Big Guns", "Bozar", 24, "EnhancedDamage:60 AttackSpeed:20 DeadlyStrike:10", "Fallout 2", "the ultimate refinement of the sniper's art"},
            {"Gauss Rifle of Navarro", "M72 Gauss Rifle", 28, "EnhancedDamage:50 IgnoreDefense Range:2", "Fallout 2", "taken off the Enclave at Navarro"},
            // ----- Fallout 3 -----
            {"A3-21's Plasma Rifle", "Plasma Rifle", 18, "EnhancedDamage:40 CriticalChance:15 PlasmaDamage:5-15", "Fallout 3", "Harkness's own rifle"},
            {"Blackhawk", ".44 Magnum Revolver", 15, "EnhancedDamage:70 CriticalChance:10 Strength:1", "Fallout 3", "Paradise Falls' scoped revolver"},
            {"Callahan's Magnum", ".44 Magnum Revolver", 16, "EnhancedDamage:60 CriticalChance:20 Fear:15", "Fallout 3", "do you feel lucky?"},
            {"Colonel Autumn's 10mm Pistol", "10mm Pistol", 14, "EnhancedDamage:50 AttackSpeed:15 VsHumans:20", "Fallout 3", "the Enclave colonel's sidearm"},
            {"Lincoln's Repeater", "Hunting Rifle", 10, "EnhancedDamage:45 AttackRating:25 Perception:1", "Fallout 3", "Honest Abe's rifle"},
            {"Ol' Painless", "Hunting Rifle", 12, "EnhancedDamage:55 Knockback:20 DeadlyStrike:10", "Fallout 3", "a rifle that sends them flying"},
            {"Reservist's Rifle", "Sniper Rifle", 16, "EnhancedDamage:50 CriticalChance:20 AttackRating:20", "Fallout 3", "a militia reservist's scoped rifle"},
            {"Victory Rifle", "Sniper Rifle", 20, "EnhancedDamage:80 Knockback:25 Executioners:50", "Fallout 3", "a heavy rifle that knocks them down"},
            {"Smuggler's End", "Laser Pistol", 12, "CriticalChance:25 AttackRating:30 LaserDamage:4-8", "Fallout 3", "the Talon mercenary's laser"},
            {"Protectron's Gaze", "Laser Pistol", 10, "AttackSpeed:40 ElectricalDamage:5-15", "Fallout 3", "made from a protectron's eye"},
            {"Wazer Wifle", "Laser Rifle", 14, "CriticalChance:20 AttackSpeed:15 Charisma:1", "Fallout 3", "Bryan Wilks' toy laser, all grown up"},
            {"Xuanlong Assault Rifle", "Assault Rifle", 16, "EnhancedDamage:35 AttackSpeed:20 AttackRating:20", "Fallout 3", "a Chinese assault rifle with a drum magazine"},
            {"Infiltrator", "Assault Rifle", 20, "EnhancedDamage:40 CriticalChance:15 Sneak:20", "Fallout 3", "a silenced rifle from The Pitt"},
            {"Sydney's 10mm 'Ultra' SMG", "10mm SMG", 12, "EnhancedDamage:30 AttackSpeed:25 CriticalChance:10", "Fallout 3", "the relic hunter's gun"},
            {"Vengeance", "Gatling Laser", 26, "EnhancedDamage:50 AttackSpeed:15 LaserDamage:10-20", "Fallout 3", "a Brotherhood heavy's Gatling laser"},
            {"Eugene", "Minigun", 18, "EnhancedDamage:35 AttackSpeed:25 Endurance:1", "Fallout 3", "Rex's minigun, named after a friend"},
            {"Burnmaster", "Flamer", 20, "FireDamage:15-30 Incendiary:20", "Fallout 3", "the Pitt's flamer"},
            {"Experimental MIRV", "Rocket Launcher", 34, "Explosive:30-60 EnhancedDamage:40", "Fallout 3", "a Fat Man that fires eight"},
            {"Miss Launcher", "Rocket Launcher", 22, "EnhancedDamage:40 CriticalChance:15 Explosive:10-20", "Fallout 3", "Bannon's missile launcher"},
            {"The Terrible Shotgun", "Combat Shotgun", 14, "EnhancedDamage:60 Knockback:15", "Fallout 3", "a combat shotgun that lives up to its name"},
            {"The Kneecapper", "Sawed-Off Shotgun", 10, "EnhancedDamage:40 Slow:30 Knockback:15", "Fallout 3", "Daniel Agincourt's sawed-off"},
            {"Board of Education", "Club", 6, "EnhancedDamage:60 Fear:15 Intelligence:1", "Fallout 3", "the Vault 101 nail board"},
            {"Jack", "Ripper", 16, "EnhancedDamage:50 OpenWounds:25 AttackSpeed:15", "Fallout 3", "The Pitt's slicing saw"},
            {"Jingwei's Shocksword", "Wakizashi Blade", 14, "ElectricalDamage:10-25 EnhancedDamage:40", "Fallout 3", "the general's electrified sword from Operation: Anchorage"},
            {"Highwayman's Friend", "Wrench", 8, "EnhancedDamage:50 CriticalChance:15 Intelligence:1", "Fallout 3", "a tire iron that hits like a truck"},
            {"Fisto!", "Power Fist", 12, "EnhancedDamage:50 Knockback:20 Luck:1", "Fallout 3", "the Tenpenny Tower power fist"},
            {"Kneebreaker", "Super Sledge", 20, "EnhancedDamage:70 CrushingBlow:20 Slow:20", "Fallout 3", "a super sledge that cripples"},
            {"Occam's Razor", "Combat Knife", 8, "EnhancedDamage:40 CriticalChance:20 DeadlyStrike:10", "Fallout 3", "simplest is sharpest"},
            {"Fawkes' Super Sledge", "Super Sledge", 22, "EnhancedDamage:80 Knockback:30 VsMutants:30", "Fallout 3", "a super mutant's own sledge"},
            {"Ant's Sting", "Knife", 4, "PoisonDamage:12-24 EnhancedDamage:30", "Fallout 3", "made from a giant ant's stinger"},
            {"Blade of the East", "Wakizashi Blade", 18, "EnhancedDamage:60 OpenWounds:20 AttackSpeed:10", "Fallout 3", "a Chinese officer's sword"},
            {"Butch's Toothpick", "Switchblade", 4, "EnhancedDamage:40 CriticalChance:15 Charisma:1", "Fallout 3", "Butch DeLoria's switchblade"},
            {"Lag-Bolt", "Crowbar", 6, "EnhancedDamage:40 CriticalChance:20", "Fallout 3", "a lead pipe from the Hamilton's Hideaway raider"},
            {"Stabhappy", "Combat Knife", 10, "EnhancedDamage:40 AttackSpeed:20 OpenWounds:15", "Fallout 3", "a raider's combat knife"},
            {"Vampire's Edge", "Combat Knife", 12, "LifeLeech:10 EnhancedDamage:30", "Fallout 3", "the Family's knife"},
            {"Ritual Knife", "Knife", 10, "EnhancedDamage:50 CriticalChance:15 LifeAfterKill:5", "Fallout 3", "from the Dunwich Building"},
            {"Shishkebab", "Wakizashi Blade", 10, "FireDamage:10-20 Incendiary:15", "Fallout 3", "a lawnmower blade set on fire"},
            {"The Mauler", "Spiked Knuckles", 10, "EnhancedDamage:50 OpenWounds:20 CriticalChance:10", "Fallout 3", "Tunnel snake spiked knuckles"},
            {"The Shocker", "Power Fist", 14, "ElectricalDamage:10-25 Knockback:20", "Fallout 3", "a power fist wired to shock"},
            {"Man Opener", "Ripper", 20, "EnhancedDamage:70 OpenWounds:30", "Fallout 3", "The Pitt's auto axe"},
            {"Backwater Rifle", "Hunting Rifle", 14, "EnhancedDamage:50 CriticalChance:15 VsAnimals:30", "Fallout 3", "Point Lookout's lever-action"},
            {"Captain's Sidearm", "YK32 Pulse Pistol", 30, "EnhancedDamage:50 EmpDamage:20-40 CriticalChance:15", "Fallout 3", "the alien captain's own pistol"},
            {"Destabilizer", "Phazer", 26, "EnhancedDamage:50 PlasmaDamage:10-20 CriticalChance:15", "Fallout 3", "an alien atomizer from Mothership Zeta"},
            {"Drone Cannon Ex-B", "Turbo Plasma Rifle", 32, "EnhancedDamage:60 Explosive:15-30", "Fallout 3", "a drone cannon from Mothership Zeta"},
            {"Atomic Pulverizer", "Super Sledge", 30, "EnhancedDamage:90 ElectricalDamage:15-30 Knockback:25", "Fallout 3", "the alien power hammer"},
            {"The Break", "Brass Knuckles", 6, "EnhancedDamage:60 CriticalChance:20 Strength:1", "Fallout 3", "brass knuckles with a crushing punch"},
            {"Gauss Rifle of Anchorage", "M72 Gauss Rifle", 30, "EnhancedDamage:60 Knockback:30 IgnoreDefense", "Fallout 3", "the prize of Operation: Anchorage"},
            {"Wild Bill's Sidearm", "9mm Mauser", 9, "EnhancedDamage:40 CriticalChance:12 AttackSpeed:10", "Fallout 3", "a .32 revolver from the Shack at Megaton"},
            // ----- Fallout: New Vegas -----
            {"Abilene Kid LE BB Gun", "Red Ryder BB Gun", 4, "CriticalChance:30 AttackRating:40 DeadlyStrike:10", "New Vegas", "the Abilene Kid's own BB gun"},
            {"AER14 Prototype", "Laser Rifle", 18, "EnhancedDamage:60 CriticalChance:15 LaserDamage:5-10", "New Vegas", "a prototype laser rifle from Vault 3"},
            {"All-American", "XL70E3", 20, "EnhancedDamage:40 AttackRating:30 Charisma:1", "New Vegas", "a marksman carbine with an engraved stock"},
            {"Annabelle", ".44 Magnum Revolver", 18, "EnhancedDamage:80 CriticalChance:15 Knockback:15", "New Vegas", "the Hunting Revolver from Bitter Springs"},
            {"Big Boomer", "Sawed-Off Shotgun", 14, "EnhancedDamage:80 Knockback:30", "New Vegas", "Tough Bob's sawed-off"},
            {"Chance's Knife", "Combat Knife", 12, "EnhancedDamage:50 CriticalChance:20 DeadlyStrike:10", "New Vegas", "found at Chance's grave"},
            {"Chopper", "Knife", 6, "EnhancedDamage:60 OpenWounds:15", "New Vegas", "a cleaver from the White Glove kitchens"},
            {"Cram Opener", "Spiked Knuckles", 8, "EnhancedDamage:40 VsHumans:25 CriticalChance:10", "New Vegas", "a spiked gauntlet with a can opener"},
            {"CZ57 Avenger", "Avenger Minigun", 24, "EnhancedDamage:50 AttackSpeed:25 VsRobots:30", "New Vegas", "the Gun Runners' prototype minigun"},
            {"Dinner Bell", "Combat Shotgun", 16, "EnhancedDamage:50 AttackSpeed:20", "New Vegas", "a hunting shotgun rung in Freeside"},
            {"Gobi Campaign Scout Rifle", "Scoped Hunting Rifle", 14, "EnhancedDamage:40 CriticalChance:20 AttackRating:30", "New Vegas", "a scout rifle from the Gobi campaign"},
            {"Golden Gloves", "Spiked Knuckles", 10, "EnhancedDamage:60 Knockback:25 Fear:10", "New Vegas", "the boxing champion's gloves"},
            {"Knock Knock", "Sledgehammer", 12, "EnhancedDamage:60 CriticalChance:15 Fear:15", "New Vegas", "the Legion's fire axe"},
            {"La Longue Carabine", "Hunting Rifle", 16, "EnhancedDamage:50 CriticalChance:20 AttackSpeed:15", "New Vegas", "a cowboy repeater with a long barrel"},
            {"Liberator", "Wakizashi Blade", 12, "EnhancedDamage:50 VsHumans:30 OpenWounds:15", "New Vegas", "a machete freed from the Legion"},
            {"Love and Hate", "Spiked Knuckles", 16, "EnhancedDamage:70 CriticalChance:20 OpenWounds:20", "New Vegas", "spiked knuckles inscribed LOVE and HATE"},
            {"Lucky", ".44 Magnum Revolver", 8, "CriticalChance:20 Luck:2 MagicFind:25", "New Vegas", "a .357 revolver with a lucky streak"},
            {"Maria", "9mm Mauser", 5, "EnhancedDamage:60 AttackSpeed:20 CriticalChance:10", "New Vegas", "Benny's engraved 9mm"},
            {"Mercy", "Rocket Launcher", 26, "Explosive:15-30 AttackSpeed:20", "New Vegas", "a grenade machine gun"},
            {"Mysterious Magnum", ".44 Magnum (Speed Load)", 22, "EnhancedDamage:60 CriticalChance:25 DeadlyStrike:15 Luck:1", "New Vegas", "the Mysterious Stranger's own"},
            {"Oh, Baby!", "Super Sledge", 20, "EnhancedDamage:100 Strength:2 Knockback:25", "New Vegas", "a super sledge that sends them to the moon"},
            {"Paladin Toaster", "Super Cattle Prod", 18, "ElectricalDamage:20-40 VsRobots:40", "New Vegas", "a Brotherhood zap glove"},
            {"Pew Pew", "Laser Pistol", 14, "AttackSpeed:30 EnhancedDamage:50", "New Vegas", "a laser pistol that fires fast and hot"},
            {"Pulse Gun", "YK42B Pulse Rifle", 28, "EmpDamage:40-80 VsRobots:60", "New Vegas", "an EMP rifle for robots"},
            {"Pushy", "Power Fist", 14, "EnhancedDamage:40 Knockback:40", "New Vegas", "a power fist that sends them flying"},
            {"Q-35 Matter Modulator", "Turbo Plasma Rifle", 30, "EnhancedDamage:50 AttackSpeed:20 PlasmaDamage:10-20", "New Vegas", "a prototype plasma rifle from REPCONN"},
            {"Ratslayer", "Hunting Rifle", 4, "AttackRating:40 EnhancedDamage:30 Agility:1 VsAnimals:30", "New Vegas", "a varmint rifle for rats"},
            {"Recompense of the Fallen", "Spiked Knuckles", 22, "EnhancedDamage:80 CriticalChance:15 LifeAfterKill:5", "New Vegas", "a fist of NCR dogtags"},
            {"Tesla-Beaton Prototype", "Gatling Laser", 30, "ElectricalDamage:30-60 VsRobots:40", "New Vegas", "a Tesla cannon prototype"},
            {"That Gun", ".223 Pistol", 6, "EnhancedDamage:50 CriticalChance:15", "New Vegas", "a .223 pistol from Novac"},
            {"Thump-Thump", "Rocket Launcher", 18, "Explosive:10-25 EnhancedDamage:30 AttackSpeed:15", "New Vegas", "a grenade launcher from the Powder Gangers"},
            {"This Machine", "FN FAL", 18, "EnhancedDamage:45 AttackRating:30 Penetrating:30", "New Vegas", "a battle rifle that kills fascists"},
            {"Vance's 9mm Submachine Gun", "M3A1 \"Grease Gun\" SMG", 12, "EnhancedDamage:40 CriticalChance:15 AttackSpeed:15", "New Vegas", "Vance's gun, from the Vance shrine"},
            {"YCS/186", "M72 Gauss Rifle", 32, "EnhancedDamage:60 ElectricalDamage:20-40 IgnoreDefense", "New Vegas", "a gauss rifle from the Brotherhood"},
            {"Paciencia", "Hunting Rifle", 14, "EnhancedDamage:60 CriticalChance:15 Perception:1", "New Vegas", "a cowboy repeater named patience"},
            {"Medicine Stick", "Scoped Hunting Rifle", 16, "EnhancedDamage:50 Life:30 Vampires:3", "New Vegas", "Ulysses' hunting rifle"},
            {"A Light Shining in Darkness", "Desert Eagle .44", 20, "EnhancedDamage:60 CriticalChance:20 Charisma:1", "New Vegas", "Joshua Graham's .45 pistol"},
            {"Ranger Sequoia", ".44 Magnum (Speed Load)", 24, "EnhancedDamage:80 CriticalChance:15 Knockback:15", "New Vegas", "the Desert Rangers' revolver"},
            {"Christine's CoS Silencer Rifle", "Sniper Rifle", 24, "EnhancedDamage:50 CriticalChance:25 Sneak:15", "New Vegas", "Christine's silenced sniper rifle"},
            {"Gehenna", "Wakizashi Blade", 22, "FireDamage:20-40 Incendiary:25 EnhancedDamage:30", "New Vegas", "a Shishkebab from Zion"},
            {"Elijah's Advanced LAER", "Laser Rifle (Ext. Cap.)", 30, "EnhancedDamage:70 LaserDamage:10-20 CriticalChance:15", "New Vegas", "Father Elijah's laser rifle"},
            {"Elijah's Jury-Rigged Tesla Cannon", "Gatling Laser", 34, "ElectricalDamage:40-80 EnhancedDamage:40", "New Vegas", "Father Elijah's Tesla cannon"},
            {"Sprtel-Wood 9700", "Minigun", 26, "EnhancedDamage:50 AttackSpeed:20 Explosive:5-10", "New Vegas", "a minigun from the Divide"},
            {"Esther", "Rocket Launcher", 36, "Explosive:40-80 EnhancedDamage:60", "New Vegas", "a Fat Man that fires nine"},
            {"Old Glory", "Sledgehammer", 16, "EnhancedDamage:60 Charisma:2 Fear:15", "New Vegas", "a flag pole with a wrench on the end"},
            {"Nephi's Golf Driver", "Louisville Slugger", 10, "EnhancedDamage:50 CriticalChance:20 Knockback:20", "New Vegas", "the Fiend's golf club"},
            {"Fertilizer Shovel", "Crowbar", 6, "EnhancedDamage:40 Knockback:15 VsAnimals:30", "New Vegas", "a shovel from the farm"},
            {"Blade of the West", "Wakizashi Blade", 20, "EnhancedDamage:70 AttackSpeed:15 CriticalChance:10", "New Vegas", "the Courier's machete gladius"},
            {"The Humble Cudgel", "Club", 4, "EnhancedDamage:40 CriticalChance:25", "New Vegas", "a humble cudgel from the Big Empty"},
            {"Figaro", "Switchblade", 8, "EnhancedDamage:40 OpenWounds:20 AttackSpeed:15", "New Vegas", "a straight razor with a tune"},
            {"Two-Step Goodbye", "Power Fist", 20, "EnhancedDamage:60 Knockback:30 Explosive:10-20", "New Vegas", "a ballistic fist from the Divide"},
            {"Fist of Rawr", "Spiked Knuckles", 14, "EnhancedDamage:60 CriticalChance:20 VsAnimals:30", "New Vegas", "a deathclaw gauntlet"},
            {"Embrace of the Mantis King!", "Spiked Knuckles", 6, "EnhancedDamage:40 VsInsects:40 AttackSpeed:15", "New Vegas", "a mantis gauntlet"},
            {"Zhu-Rong v418 Chinese Pistol", "9mm Mauser", 10, "FireDamage:5-15 Incendiary:15", "New Vegas", "an incendiary Chinese pistol"},
            {"Lil' Devil", "Desert Eagle .44", 12, "EnhancedDamage:40 CriticalChance:15 AttackSpeed:15", "New Vegas", "a Gun Runners' .45 auto"},
            // ----- Fallout 4 -----
            {"December's Child", "Assault Rifle", 18, "AttackSpeed:25 EnhancedDamage:30 Agility:1", "Fallout 4", "a combat rifle from the Atom Cats"},
            {"Deliverer", "10mm Pistol", 14, "AttackRating:40 CriticalChance:15 Sneak:15", "Fallout 4", "the Railroad's silenced pistol"},
            {"Eddie's Peace", ".44 Magnum Revolver", 16, "EnhancedDamage:50 Slow:25", "Fallout 4", "Eddie Winter's .44"},
            {"The Gainer", ".44 Magnum Revolver", 14, "FireDamage:10-20 Incendiary:15", "Fallout 4", "a .44 that sets them alight"},
            {"Justice", "Combat Shotgun", 16, "EnhancedDamage:40 Staggering:25", "Fallout 4", "the Brotherhood's combat shotgun"},
            {"Kellogg's Pistol", ".44 Magnum Revolver", 12, "EnhancedDamage:40 CriticalChance:15 AttackSpeed:15", "Fallout 4", "the mercenary Kellogg's revolver"},
            {"Kiloton Radium Rifle", "Assault Rifle", 26, "Explosive:15-30 Irradiated:20", "Fallout 4", "a radium rifle that explodes"},
            {"The Last Minute", "M72 Gauss Rifle", 30, "EnhancedDamage:60 Slow:25 CriticalChance:15", "Fallout 4", "a gauss rifle from the Minutemen armoury"},
            {"Le Fusil Terribles", "Combat Shotgun", 20, "EnhancedDamage:50 Violent:25", "Fallout 4", "a terrible shotgun of the Commonwealth"},
            {"Lucky Eddy", "Hunting Rifle", 12, "Luck:2 CriticalChance:15 EnhancedDamage:30", "Fallout 4", "a lever-action rifle with Eddy's luck"},
            {"Old Reliable", "Hunting Rifle", 18, "TwoShot:75 EnhancedDamage:30", "Fallout 4", "a lever-action rifle from Far Harbor"},
            {"Overseer's Guardian", "Assault Rifle", 14, "TwoShot:75 EnhancedDamage:25", "Fallout 4", "the Vault 81 overseer's combat rifle"},
            {"The Problem Solver", "FN FAL", 18, "Furious:15 AttackSpeed:15", "Fallout 4", "a handmade rifle that solves problems"},
            {"Radical Conversion", "Assault Rifle", 22, "Penetrating:30 Irradiated:15", "Fallout 4", "a radium rifle from Far Harbor"},
            {"Reba", "Hunting Rifle", 8, "EnhancedDamage:40 AttackRating:30", "Fallout 4", "Bobby's hunting rifle"},
            {"Reba II", "Hunting Rifle", 12, "EnhancedDamage:40 VsInsects:50", "Fallout 4", "Reba's sequel"},
            {"Silver Submachine Gun", "Tommy Gun", 14, "EnhancedDamage:40 CriticalChance:15 Charisma:1", "Fallout 4", "the Silver Shroud's Tommy gun"},
            {"Splattercannon", "FN FAL", 20, "Furious:15 Explosive:5-15", "Fallout 4", "a handmade rifle from Nuka-World"},
            {"Spray n' Pray", "Tommy Gun", 10, "Explosive:8-20 AttackSpeed:15", "Fallout 4", "a submachine gun with explosive bullets"},
            {"Tinker Tom Special", "Scoped Hunting Rifle", 14, "AttackRating:40 EnhancedDamage:30", "Fallout 4", "the Railroad's tinkerer's rifle"},
            {"Wastelander's Friend", "10mm Pistol", 8, "Slow:25 EnhancedDamage:30", "Fallout 4", "a 10mm pistol for the wasteland"},
            {"Experiment 18-A", "Plasma Rifle", 22, "AttackSpeed:25 PlasmaDamage:10-20", "Fallout 4", "an Institute plasma rifle"},
            {"Good Intentions", "Laser Rifle", 16, "Fear:25 EnhancedDamage:30", "Fallout 4", "a laser rifle that drives them mad"},
            {"Hub's Alien Blaster", "Alien Blaster", 28, "LuckyCrits CriticalChance:25 PlasmaDamage:15-25", "Fallout 4", "the Hub's alien blaster"},
            {"Lorenzo's Artifact", "Phazer", 26, "Fear:30 Irradiated:30", "Fallout 4", "Lorenzo Cabot's gamma gun"},
            {"Old Faithful", "Laser Pistol", 12, "Instigating:100 LaserDamage:5-10", "Fallout 4", "an old laser musket"},
            {"Prototype UP77 'Limitless Potential'", "Laser Rifle (Ext. Cap.)", 22, "AttackSpeed:30 EnhancedDamage:30", "Fallout 4", "an Institute laser with limitless potential"},
            {"Righteous Authority", "Laser Rifle", 18, "EnhancedDamage:50 CriticalChance:20 LuckyCrits", "Fallout 4", "Paladin Danse's laser rifle"},
            {"Sentinel's Plasmacaster", "Plasma Rifle", 28, "Instigating:100 PlasmaDamage:15-25", "Fallout 4", "a plasma gun from the Prydwen"},
            {"Survivor's Special", "Laser Rifle", 16, "Bloodied:95 EnhancedDamage:20", "Fallout 4", "a laser rifle for the last stand"},
            {"Virgil's Rifle", "Laser Rifle", 20, "VsMutants:50 EnhancedDamage:30", "Fallout 4", "Virgil's Institute rifle"},
            {"Aeternus", "Gatling Laser", 30, "AttackSpeed:30 LaserDamage:10-20", "Fallout 4", "a Gatling laser that never runs dry"},
            {"Ashmaker", "Minigun", 22, "FireDamage:10-20 Incendiary:20", "Fallout 4", "a minigun that burns"},
            {"Big Boy", "Rocket Launcher", 32, "TwoShot:100 Explosive:20-40", "Fallout 4", "a Fat Man that fires two"},
            {"Death From Above", "Rocket Launcher", 26, "EnhancedDamage:40 FasterRun:15 Explosive:10-20", "Fallout 4", "a missile launcher for the mobile"},
            {"Final Judgment", "Gatling Laser", 32, "AttackSpeed:25 EnhancedDamage:40", "Fallout 4", "Elder Maxson's Gatling laser"},
            {"Partystarter", "Rocket Launcher", 24, "VsHumans:50 Explosive:10-20", "Fallout 4", "a missile launcher to start the party"},
            {"Sergeant Ash", "Improved Flamer", 26, "FireDamage:20-40 Slow:20", "Fallout 4", "a flamer that cripples"},
            {"2076 World Series Baseball Bat", "Louisville Slugger", 14, "Knockback:40 EnhancedDamage:40", "Fallout 4", "the World Series bat"},
            {"Atom's Judgement", "Super Sledge", 26, "Irradiated:40 EnhancedDamage:50", "Fallout 4", "the Children of Atom's sledge"},
            {"Big Jim", "Wrench", 10, "Slow:25 EnhancedDamage:40", "Fallout 4", "a pipe wrench that cripples"},
            {"Bloodletter", "Sharpened Spear", 14, "Wounding:30 OpenWounds:25", "Fallout 4", "a pole hook that bleeds them"},
            {"Cito's Shiny Slugger", "Louisville Slugger", 16, "CriticalChance:20 EnhancedDamage:40", "Fallout 4", "Cito's baseball bat"},
            {"Fencebuster", "Louisville Slugger", 18, "Penetrating:30 EnhancedDamage:50", "Fallout 4", "a baseball bat through a fence"},
            {"General Chao's Revenge", "Wakizashi Blade", 18, "VsRobots:50 ElectricalDamage:5-15", "Fallout 4", "General Chao's sword"},
            {"Grognak's Axe", "Sledgehammer", 14, "EnhancedDamage:60 Strength:2 CrushingBlow:15", "Fallout 4", "the barbarian's axe from the comics"},
            {"Kremvh's Tooth", "Combat Knife", 12, "EnhancedDamage:80 PoisonDamage:10-20 LifeLeech:5", "Fallout 4", "a sacrificial blade"},
            {"Pickman's Blade", "Combat Knife", 14, "Wounding:25 DeadlyStrike:15 Sneak:20", "Fallout 4", "the painter's knife"},
            {"Reckoning", "Ripper", 18, "EnhancedDamage:50 Sentinels:15", "Fallout 4", "a ripper for the patient"},
            {"Rockville Slugger", "Louisville Slugger", 12, "AttackSpeed:25 EnhancedDamage:30", "Fallout 4", "a swatter from the Rockville bowl"},
            {"Shem Drowne Sword", "Wakizashi Blade", 16, "Irradiated:25 EnhancedDamage:40", "Fallout 4", "a revolutionary sword"},
            {"Sword of Wonders", "Wakizashi Blade", 22, "Penetrating:30 EnhancedDamage:50", "Fallout 4", "the sword of wonders"},
            {"The Harvester", "Ripper", 20, "Staggering:30 EnhancedDamage:50", "Fallout 4", "a ripper that harvests"},
            {"Throatslicer", "Switchblade", 16, "Wounding:30 AttackSpeed:20", "Fallout 4", "the Disciples' blade"},
            {"Zao's Sword", "Wakizashi Blade", 14, "EnhancedDamage:50 CriticalChance:15", "Fallout 4", "Captain Zao's sword"},
            {"Butcher's Hook", "Shiv", 10, "CriticalChance:20 LifeAfterKill:5", "Fallout 4", "a meat hook from Nuka-World"},
            {"Furious Power Fist", "Power Fist", 18, "Furious:15 EnhancedDamage:30", "Fallout 4", "a power fist that gets angrier"},
            // ----- Fallout 76 -----
            {"All Rise", "Super Sledge", 32, "EnhancedDamage:90 Executioners:50 CrushingBlow:20", "Fallout 76", "a super sledge that passes sentence"},
            {"Perfect Storm", "Gatling Laser", 36, "ElectricalDamage:30-60 LaserDamage:20-40 AttackSpeed:20", "Fallout 76", "a Gatling plasma with a storm inside"},
            {"The Fixer", "Assault Rifle", 28, "VsHumans:30 EnhancedDamage:40 Sneak:20", "Fallout 76", "a combat rifle for fixing problems"},
            {"Holy Fire", "Improved Flamer", 30, "FireDamage:30-50 VsGhouls:50", "Fallout 76", "a flamer that burns the Scorched"},
            {"The Dragon", "Hunting Rifle", 26, "EnhancedDamage:120 AttackSpeed:-20", "Fallout 76", "a black powder rifle with a dragon's roar"},
            {"Cold Shoulder", "Minigun", 28, "Slow:40 EmpDamage:10-20 EnhancedDamage:30", "Fallout 76", "a Gatling gun with a chill"},
            {"Grognak's Axe of the Ash Heap", "Super Sledge", 24, "EnhancedDamage:70 Strength:2 Bloodied:50", "Fallout 76", "Grognak's axe, Appalachian edition"},
            {"Ra-Ra", "Hunting Rifle", 20, "TwoShot:75 PoisonDamage:10-20", "Fallout 76", "a compound bow in Appalachia, a rifle here"},
            {"Bloody Mess Fist", "Power Fist", 22, "OpenWounds:30 Bloodied:50", "Fallout 76", "a fist that leaves a mess"},

            // ===================== ARMOUR =====================
            // ----- Fallout and Fallout 2 -----
            {"Bridgekeeper's Robes", "Bridgekeeper's Robes", 24, "ResistAll:15 Intelligence:2 LifeRegen:5 MagicFind:20", "Fallout 2", "what the Bridgekeeper wore"},
            {"Robes of the Children of the Cathedral", "Robes", 8, "Charisma:2 ResistLaser:15 Sneak:15", "Fallout", "the Cathedral's robes"},
            {"Lieutenant's Hardened Power Armor", "Hardened Power Armor", 34, "EnhancedDefense:50 Strength:2 Life:60", "Fallout", "the Master's lieutenant's suit"},
            {"Enclave Patrol Armor", "Advanced Power Armor", 36, "EnhancedDefense:60 ResistAll:15 Strength:2 Life:80", "Fallout 2", "the Enclave's power armour"},
            {"Frank Horrigan's Armor", "Adv. Power Armor MKII", 42, "EnhancedDefense:80 ResistAll:20 Thorns:15 Life:120", "Fallout 2", "the Secret Service agent's armour"},
            {"Navarro Tesla Armor", "Tesla Armor", 20, "ResistLaser:20 ResistElectrical:30 ResistPlasma:15", "Fallout 2", "Tesla armour from the Navarro base"},
            {"Vault City Combat Armor", "Combat Armor", 18, "EnhancedDefense:40 Life:30 PoisonResist:30", "Fallout 2", "Vault City's guard armour"},
            {"Shi Brotherhood Armor", "Brotherhood Armor", 22, "EnhancedDefense:40 ResistAll:10 Agility:1", "Fallout 2", "Brotherhood armour from San Francisco"},
            {"Cassidy's Combat Leather Jacket", "Combat Leather Jacket", 10, "EnhancedDefense:30 Life:20 Luck:1", "Fallout 2", "the old gunfighter's jacket"},
            {"Myron's Lab Coat", "Robes", 10, "Intelligence:3 ResistPlasma:10 Charisma:-1", "Fallout 2", "the boy genius's coat"},
            // ----- Fallout 3 -----
            {"Ashur's Power Armor", "Hardened Power Armor", 30, "EnhancedDefense:50 Charisma:2 Life:40 ReduceVsHumans:10", "Fallout 3", "the Pitt's lord's power armour"},
            {"Linden's Outcast Power Armor", "Power Armor", 26, "EnhancedDefense:40 ResistAll:10 Life:40", "Fallout 3", "the Outcast commander's armour"},
            {"Prototype Medic Power Armor", "Hardened Power Armor", 32, "LifeRegen:10 PoisonResist:40 EnhancedDefense:40", "Fallout 3", "power armour that doses its wearer"},
            {"T-51b Power Armor", "Advanced Power Armor", 34, "EnhancedDefense:50 ResistAll:15 PoisonResist:50", "Fallout 3", "the finest pre-war power armour"},
            {"Winterized T-51b Power Armor", "Advanced Power Armor", 36, "EnhancedDefense:60 ResistAll:15 ResistEmp:30 LifeRegen:5", "Fallout 3", "Operation: Anchorage's prize armour"},
            {"Enclave Hellfire Armor", "Adv. Power Armor MKII", 38, "EnhancedDefense:60 ResistFire:40 Thorns:10", "Fallout 3", "the Enclave's Hellfire troopers' armour"},
            {"Tribal Power Armor", "Power Armor", 24, "Life:40 Strength:1 Charisma:1", "Fallout 3", "power armour painted by the Tribals"},
            {"Chinese Stealth Armor", "Combat Leather Jacket", 22, "Sneak:30 Chameleon:30 CriticalChance:5", "Fallout 3", "a Chinese stealth suit"},
            {"Mysterious Stranger Outfit", "Leather Jacket", 16, "Luck:2 DeadlyStrike:10 CriticalChance:5", "Fallout 3", "the stranger's long coat"},
            {"Regulator Duster", "Leather Jacket", 12, "CriticalChance:5 Charisma:1 ReduceVsHumans:10", "Fallout 3", "the Regulators' duster"},
            {"Paulson's Outfit", "Leather Jacket", 8, "Agility:1 Perception:1 CriticalChance:5", "Fallout 3", "the cowboy's outfit"},
            {"Eulogy Jones' Suit", "Robes", 12, "Charisma:3 CapsFind:50", "Fallout 3", "Paradise Falls' slaver king's suit"},
            {"Lesko's Lab Coat", "Robes", 10, "Intelligence:2 ReduceVsInsects:20", "Fallout 3", "the ant scientist's lab coat"},
            {"Lucky Shades Coat", "Leather Jacket", 6, "Luck:2 Perception:1 MagicFind:15", "Fallout 3", "worn with the lucky shades"},
            {"Armored Vault 101 Jumpsuit", "Leather Armor", 4, "Life:15 ResistNormal:10 Luck:1", "Fallout 3", "the Vault 101 security jumpsuit"},
            {"Ranger Battle Armor", "Combat Armor Mark II", 22, "EnhancedDefense:40 ResistAll:10 Perception:1", "Fallout 3", "Reilly's Rangers' armour"},
            {"Talon Combat Armor", "Combat Armor", 16, "EnhancedDefense:30 ReduceVsHumans:10 Life:20", "Fallout 3", "the mercenaries' armour"},
            {"Pre-War Spacesuit", "Metal Armor", 18, "ResistAll:20 PoisonResist:40 FasterRun:-10", "Fallout 3", "a spacesuit from the museum"},
            {"Samurai Armor", "Metal Armor", 14, "EnhancedDefense:40 Strength:1 Thorns:5", "Fallout 3", "Toshiro Kago's armour"},
            {"Colonel Autumn's Uniform", "Combat Leather Jacket", 20, "Intelligence:1 Charisma:1 ResistLaser:15 ReduceVsHumans:10", "Fallout 3", "the Enclave colonel's coat"},
            {"Elder Lyons' Robe", "Robes", 18, "Charisma:2 Intelligence:1 ResistAll:10", "Fallout 3", "the Brotherhood elder's robe"},
            {"Boogeyman's Hood Robe", "Robes", 14, "Sneak:25 Charisma:-2 ReduceVsHumans:10", "Fallout 3", "the Boogeyman's hood and robe"},
            {"Ghoul Mask Duster", "Leather Jacket", 10, "ReduceVsGhouls:25 PoisonResist:20", "Fallout 3", "the ghoul mask"},
            {"Wasteland Surgeon Armor", "Leather Armor Mark II", 12, "LifeRegen:5 Intelligence:1", "Fallout 3", "Point Lookout's wasteland surgeon"},
            // ----- Fallout: New Vegas -----
            {"Armor of the 87th Tribe", "Leather Armor Mark II", 22, "EnhancedDefense:50 Life:40 ResistFire:20", "New Vegas", "the Legion's 87th Tribe armour"},
            {"Elite Riot Gear", "Combat Armor Mark II", 30, "EnhancedDefense:60 CriticalChance:5 ReduceVsHumans:15", "New Vegas", "the NCR Rangers' elite riot gear"},
            {"Joshua Graham's Armor", "Leather Armor", 20, "EnhancedDefense:40 Life:30 ResistFire:20 Charisma:1", "New Vegas", "the Burned Man's armour"},
            {"Ulysses' Duster", "Combat Leather Jacket", 26, "EnhancedDefense:40 ResistAll:10 CriticalChance:5 Perception:1", "New Vegas", "the courier's duster"},
            {"Courier Duster", "Leather Jacket", 18, "CriticalChance:5 Life:20 Luck:1", "New Vegas", "the Courier's own duster"},
            {"Legate's Armor", "Metal Armor Mark II", 34, "EnhancedDefense:60 Strength:2 Thorns:10 Life:50", "New Vegas", "Legate Lanius's armour"},
            {"Remnants Power Armor", "Advanced Power Armor", 34, "EnhancedDefense:50 ResistAll:15 ReduceVsMutants:15", "New Vegas", "the Enclave Remnants' armour"},
            {"Gannon Family Tesla Armor", "Tesla Armor", 30, "ResistLaser:30 ResistElectrical:40 ResistPlasma:20 EnhancedDefense:40", "New Vegas", "Tesla armour from the Gannons"},
            {"Benny's Suit", "Leather Jacket", 10, "Charisma:2 Luck:1 CapsFind:40", "New Vegas", "Benny's checkered suit"},
            {"Stealth Suit Mk II", "Combat Leather Jacket", 24, "Sneak:30 Chameleon:30 AutoStim:25", "New Vegas", "the talking stealth suit from the Big MT"},
            {"Assassin Suit", "Combat Leather Jacket", 20, "Sneak:20 CriticalChance:10 Agility:1", "New Vegas", "the Gomorrah assassin's suit"},
            {"Desert Ranger Combat Armor", "Combat Armor Mark II", 26, "EnhancedDefense:50 Life:40 Perception:1", "New Vegas", "the Desert Rangers' armour"},
            {"Vault 34 Security Armor", "Metal Armor", 14, "EnhancedDefense:30 PoisonResist:30 ResistNormal:10", "New Vegas", "Vault 34's security armour"},
            {"Ranger Patrol Armor", "Combat Armor", 20, "EnhancedDefense:40 Life:30 FasterRun:10", "New Vegas", "the NCR Rangers' armour"},
            {"Sierra Madre Armor, Reinforced", "Metal Armor Mark II", 28, "EnhancedDefense:50 ResistPlasma:20 ResistLaser:20", "New Vegas", "the Sierra Madre security armour"},
            {"Lonesome Road Riot Gear", "Combat Armor Mark II", 32, "EnhancedDefense:60 ResistAll:10 LifeRegen:5", "New Vegas", "riot gear from the Divide"},
            // ----- Fallout 4 -----
            {"Apocalypse Armor", "Combat Armor", 22, "Martyrs:30 Bolstering:35", "Fallout 4", "the Apocalypse set"},
            {"Champion Armor", "Metal Armor Mark II", 24, "ReduceVsRobots:15 Strength:1 Endurance:1 Agility:1 Perception:1", "Fallout 4", "the Champion's pieces"},
            {"Destroyer's Armor", "Metal Armor", 20, "ReduceVsHumans:15 Cavaliers:15 FasterRun:10 Charisma:1 Intelligence:1", "Fallout 4", "the Destroyer's set"},
            {"Devastator's Armor", "Combat Armor Mark II", 26, "Punishing:10 Martyrs:30", "Fallout 4", "the Devastator's set"},
            {"Mantis Armor", "Leather Armor", 12, "Duelists:10 Agility:1 Perception:1", "Fallout 4", "the Mantis costume"},
            {"Mark 2 Synth Armor", "Combat Armor", 16, "Chameleon:30 Agility:1 Perception:1", "Fallout 4", "an Institute synth's armour"},
            {"Mark 3 Synth Armor", "Combat Armor", 22, "Bolstering:35 AttackSpeed:10", "Fallout 4", "a newer synth's armour"},
            {"Mark 4 Synth Armor", "Combat Armor Mark II", 26, "Chameleon:30 Luck:2", "Fallout 4", "the newest synth's armour"},
            {"Overseer's Armor", "Combat Armor", 18, "Sentinels:15 AttackRating:10", "Fallout 4", "the Vault 81 overseer's armguards"},
            {"Protector's Armor", "Leather Armor Mark II", 14, "ReduceVsMutants:15 Life:20", "Fallout 4", "the Protector's set"},
            {"Silver Shroud Armor", "Leather Jacket", 12, "Agility:1 Perception:1 CriticalChance:10", "Fallout 4", "the Silver Shroud's costume"},
            {"Steadfast BOS Combat Armor", "Brotherhood Armor", 24, "Bolstering:35 Life:30", "Fallout 4", "a Brotherhood knight's combat armour"},
            {"Wastelander's Armor", "Leather Armor", 10, "Agility:1 Perception:1 ReduceVsMutants:15", "Fallout 4", "the wastelander's set"},
            {"Exemplar's T-60c Power Armor", "Power Armor", 30, "EnhancedDefense:50 AttackSpeed:10 Life:40", "Fallout 4", "a T-60c torso for the exemplary"},
            {"Visionary's T-60c Power Armor", "Power Armor", 30, "EnhancedDefense:50 AttackSpeed:10 Intelligence:2", "Fallout 4", "a T-60c helm for the visionary"},
            {"Piezonucleic Power Armor", "Hardened Power Armor", 32, "AttackSpeed:15 PoisonResist:50 LifeRegen:5", "Fallout 4", "power armour that feeds on radiation"},
            {"Freefall Armor", "Metal Armor", 16, "FasterHitRecovery:30 FasterRun:15", "Fallout 4", "legs that never fall"},
            {"Zeke's Jacket and Jeans", "Combat Leather Jacket", 8, "Charisma:1 Thorns:4 Life:15", "Fallout 4", "Zeke's outfit"},
            {"Reginald's Suit", "Leather Jacket", 6, "Charisma:3 CapsFind:30", "Fallout 4", "a nice suit"},
            {"Agatha's Dress", "Robes", 8, "Charisma:3 LifeRegen:3", "Fallout 4", "the violinist's dress"},
            {"Grognak Costume", "Leather Armor", 10, "Strength:2 Thorns:5", "Fallout 4", "the barbarian's costume"},
            {"Legend of Vault 88", "Leather Armor", 12, "ReduceVsGhouls:15 Life:20", "Fallout 4", "Vault 88's legend"},
            {"Minutemen General's Uniform", "Leather Jacket", 12, "Charisma:2 ReduceVsHumans:10", "Fallout 4", "the general's uniform"},
            {"Commando Armor", "Combat Armor", 18, "AttackSpeed:10 Agility:1", "Fallout 4", "the Commando chest piece"},
            {"Black Ops Armor", "Combat Armor Mark II", 22, "Strength:1 Endurance:1 Sneak:15", "Fallout 4", "black ops chest piece"},
            {"Danse's Power Armor", "Power Armor", 28, "EnhancedDefense:50 ReduceVsMutants:15 Life:40", "Fallout 4", "Paladin Danse's T-60"},
            {"Tessa's Leather", "Leather Armor Mark II", 14, "AttackSpeed:10 Strength:1", "Fallout 4", "Tessa's boxing gear"},
            // ----- Fallout 76 -----
            {"Secret Service Armor", "Combat Armor Mark II", 36, "EnhancedDefense:70 ResistAll:15 Life:60", "Fallout 76", "the presidential guard's armour"},
            {"Brotherhood Recon Armor", "Brotherhood Armor", 30, "EnhancedDefense:50 Perception:2 Sneak:15", "Fallout 76", "the Brotherhood recon kit"},
            {"Ultracite Power Armor", "Adv. Power Armor MKII", 40, "EnhancedDefense:70 ResistAll:20 Strength:2 Thorns:10", "Fallout 76", "power armour of ultracite"},
            {"Hellcat Power Armor", "Hardened Power Armor", 32, "EnhancedDefense:50 ReduceVsHumans:15 Life:50", "Fallout 76", "the Hellcats' power armour"},
            {"Union Power Armor", "Power Armor", 30, "EnhancedDefense:50 Strength:1 Charisma:1 Life:40", "Fallout 76", "the miners' union power armour"},
            {"Strangler Heart Power Armor", "Advanced Power Armor", 38, "PoisonResist:60 Thorns:15 EnhancedDefense:50", "Fallout 76", "power armour grown from a strangler heart"},
            {"Solar Armor", "Tesla Armor", 32, "LifeRegen:10 ResistLaser:30 ResistElectrical:30", "Fallout 76", "armour that charges in the sun"},
            {"Thorn Armor", "Leather Armor Mark II", 20, "Thorns:12 Sneak:20", "Fallout 76", "armour of the Thorn"},
            {"Covert Scout Armor", "Combat Leather Jacket", 26, "Sneak:30 Chameleon:30 Perception:1", "Fallout 76", "the covert scout's armour"},
            {"Marine Armor", "Combat Armor", 28, "EnhancedDefense:50 ResistAll:10 PoisonResist:30", "Fallout 76", "the Marines' armour"},
            {"Raider Power Armor", "Metal Armor Mark II", 20, "EnhancedDefense:40 Thorns:8 Strength:1", "Fallout 76", "raiders' welded power armour"},
            {"Excavator Power Armor", "Power Armor", 26, "EnhancedDefense:40 CapsFind:40 MagicFind:15", "Fallout 76", "the mining power armour"},
        };
        std::vector<UniqueItem> out;
        for (const Row& r : rows) {
            UniqueItem u{r.name, r.base, r.level, {}, r.source, r.lore};
            for (const ItemProperty& p : parseProps(r.props))
                if (p.min != 0 || p.max != 0) u.properties.push_back(p);
            out.push_back(u);
        }
        return out;
    }();
    return list;
}
// clang-format on

}  // namespace canaveral
