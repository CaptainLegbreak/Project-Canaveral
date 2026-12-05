#include "loot.h"

#include <algorithm>
#include <cstring>

#include "loadout.h"

namespace canaveral {
namespace {

using P = Property;

// An affix: its name, the property it gives, the item level it needs, and its roll. A weapon takes at most one affix
// per group (one damage prefix, one life suffix, ...).
struct Affix {
    const char* name;
    bool prefix;
    P property;
    int level;
    int lo, hi;           // the value's range (one-number properties)
    int dlo = 0, dhi = 0; // damage ranges: the minimum rolls lo..hi, the maximum dlo..dhi
    int group;
    bool rangedOnly = false;
};

// clang-format off
const std::vector<Affix>& affixes() {
    static const std::vector<Affix> list = {
        // Prefixes: damage, accuracy, speed, added damage, energy.
        {"Sturdy",          true,  P::EnhancedDamage, 1,  10, 20, 0, 0, 1},
        {"Hardened",        true,  P::EnhancedDamage, 6,  21, 35, 0, 0, 1},
        {"Reinforced",      true,  P::EnhancedDamage, 12, 36, 50, 0, 0, 1},
        {"Masterwork",      true,  P::EnhancedDamage, 20, 60, 80, 0, 0, 1},
        {"Pre-War",         true,  P::EnhancedDamage, 30, 81, 100, 0, 0, 1},
        {"Calibrated",      true,  P::AttackRating,   1,  10, 20, 0, 0, 2},
        {"Scoped",          true,  P::AttackRating,   8,  21, 35, 0, 0, 2, true},
        {"Precision",       true,  P::AttackRating,   16, 36, 50, 0, 0, 2},
        {"Oiled",           true,  P::AttackSpeed,    1,  10, 10, 0, 0, 3},
        {"Rapid",           true,  P::AttackSpeed,    10, 20, 20, 0, 0, 3},
        {"Hair-Trigger",    true,  P::AttackSpeed,    20, 30, 30, 0, 0, 3},
        {"Heavy",           true,  P::AddedDamage,    1,  1, 2, 2, 4, 4},
        {"Brutal",          true,  P::AddedDamage,    10, 3, 5, 6, 10, 4},
        {"Savage",          true,  P::AddedDamage,    20, 6, 9, 12, 18, 4},
        {"Incendiary",      true,  P::FireDamage,     3,  1, 3, 4, 8, 5},
        {"Napalm",          true,  P::FireDamage,     15, 6, 10, 14, 24, 5},
        {"Electrified",     true,  P::ElectricalDamage, 5, 1, 2, 6, 12, 5},
        {"Tesla",           true,  P::ElectricalDamage, 18, 2, 6, 20, 36, 5},
        {"Plasma-charged",  true,  P::PlasmaDamage,   8,  4, 6, 8, 14, 5},
        {"Overcharged",     true,  P::PlasmaDamage,   22, 10, 16, 22, 34, 5},
        // Suffixes: life, leech, criticals, SPECIAL, reach, finding.
        {"of the Wastes",       false, P::Life,           1,  5, 15, 0, 0, 10},
        {"of the Survivor",     false, P::Life,           10, 16, 30, 0, 0, 10},
        {"of the Lone Wanderer",false, P::Life,           20, 31, 50, 0, 0, 10},
        {"of Leeching",         false, P::LifeLeech,      6,  3, 5, 0, 0, 11},
        {"of the Ghoul",        false, P::LifeLeech,      16, 6, 9, 0, 0, 11},
        {"of Luck",             false, P::CriticalChance, 1,  3, 5, 0, 0, 12},
        {"of Fortune",          false, P::CriticalChance, 12, 6, 10, 0, 0, 12},
        {"of Strength",         false, P::Strength,       4,  1, 1, 0, 0, 13},
        {"of the Brahmin",      false, P::Strength,       18, 2, 2, 0, 0, 13},
        {"of Agility",          false, P::Agility,        4,  1, 1, 0, 0, 14},
        {"of the Gecko",        false, P::Agility,        18, 2, 2, 0, 0, 14},
        {"of the Eagle",        false, P::Perception,     4,  1, 1, 0, 0, 15, true},
        {"of the Gambler",      false, P::Luck,           8,  1, 1, 0, 0, 16},
        {"of Reach",            false, P::Range,          6,  1, 2, 0, 0, 17, true},
        {"of the Scavenger",    false, P::MagicFind,      5,  5, 15, 0, 0, 18},
        {"of the Prospector",   false, P::MagicFind,      18, 16, 30, 0, 0, 18},
    };
    return list;
}

struct LegendaryEffect {
    const char* name;
    P property;
    int lo, hi;
    bool rangedOnly;
};
const std::vector<LegendaryEffect>& legendaryEffects() {
    static const std::vector<LegendaryEffect> list = {
        {"Two Shot", P::TwoShot, 75, 75, true},
        {"Instigating", P::Instigating, 100, 100, false},
        {"Explosive", P::Explosive, 5, 15, true},
        {"Executioner's", P::Executioners, 50, 50, false},
        {"Penetrating", P::Penetrating, 30, 30, false},
        {"Vampire's", P::Vampires, 3, 3, false},
    };
    return list;
}

const char* kRareFirst[] = {"Rust", "Ash", "Glow", "Dust", "Rad", "Bone", "Iron", "Scrap", "Storm", "Grave", "Ghoul",
                            "Vault", "Mojave", "Sand", "Bloat", "Cinder"};
const char* kRareRanged[] = {"Spitter", "Thunder", "Whisper", "Kiss", "Bark", "Song", "Howl", "Barker", "Cough", "Roar"};
const char* kRareMelee[] = {"Fang", "Bite", "Edge", "Sting", "Hammer", "Tooth", "Claw", "Mauler", "Splitter", "Knuckle"};
// clang-format on

bool rangedBase(const ItemProto& p) { return p.weapon.range1 > 2; }

int baseLevel(const ItemProto& p) {
    return std::clamp((p.weapon.minDamage + p.weapon.maxDamage) / 6, 1, 40);
}

bool lootable(const ItemProto& p) {
    if (p.kind != ItemKind::Weapon || p.hidden()) return false;
    if (p.weapon.ammoCapacity == 0 && p.weapon.range1 > 2) return false;  // thrown: grenades, rocks, flares, molotovs
    static const char* kNot[] = {"Rock",           "Flare",          "Gold Nugget",      "Uranium Ore",
                                 "Refined Uranium Ore", "Special Boxer Weapon", "End Boss",   "Holy Hand Grenade",
                                 "Plant Spike",    "Jonny's BB Gun", "Dual Plasma Cannon", "Dual Minigun",
                                 "Heavy Dual Minigun", "Alien Blaster", "Solar Scorcher", "Red Ryder LE BB Gun",
                                 "\"Little Jesus\"", "Boxing Gloves", "Plated Boxing Gloves"};
    for (const char* n : kNot)
        if (p.name.compare(0, std::strlen(n), n) == 0) return false;
    return true;
}

int rollRange(int lo, int hi, std::mt19937& rng) {
    return std::uniform_int_distribution<int>(std::min(lo, hi), std::max(lo, hi))(rng);
}

ItemProperty rolled(const Affix& a, std::mt19937& rng) {
    ItemProperty p;
    p.property = a.property;
    if (a.dhi > 0) {  // a damage range: the minimum and the maximum each roll
        p.min = rollRange(a.lo, a.hi, rng);
        p.max = std::max(p.min, rollRange(a.dlo, a.dhi, rng));
    } else {
        p.min = p.max = rollRange(a.lo, a.hi, rng);
    }
    return p;
}

// Affixes a weapon of `level` can take, of the wanted kind, not in a group it already has.
std::vector<const Affix*> candidates(int level, bool prefix, bool ranged, const std::vector<int>& groups) {
    std::vector<const Affix*> out;
    for (const Affix& a : affixes())
        if (a.prefix == prefix && a.level <= level && (!a.rangedOnly || ranged) &&
            std::find(groups.begin(), groups.end(), a.group) == groups.end())
            out.push_back(&a);
    return out;
}

}  // namespace

const char* qualityName(Quality q) {
    switch (q) {
        case Quality::Normal: return "Normal";
        case Quality::Magic: return "Magic";
        case Quality::Rare: return "Rare";
        case Quality::Legendary: return "Legendary";
        case Quality::Unique: return "Unique";
    }
    return "";
}

int LootItem::value(Property p) const {
    int v = 0;
    for (const ItemProperty& ip : properties)
        if (ip.property == p) v += ip.min;
    return v;
}

bool LootItem::has(Property p) const {
    for (const ItemProperty& ip : properties)
        if (ip.property == p) return true;
    return false;
}

std::vector<std::string> LootItem::describe() const {
    std::vector<std::string> out;
    for (const ItemProperty& p : properties) {
        const std::string a = std::to_string(p.min), b = std::to_string(p.max);
        switch (p.property) {
            case P::EnhancedDamage: out.push_back("+" + a + "% Enhanced Damage"); break;
            case P::AddedDamage: out.push_back("Adds " + a + "-" + b + " Damage"); break;
            case P::AttackRating: out.push_back("+" + a + "% Attack Rating"); break;
            case P::AttackSpeed: out.push_back("+" + a + "% Attack Speed"); break;
            case P::CriticalChance: out.push_back("+" + a + "% Critical Chance"); break;
            case P::LifeLeech: out.push_back(a + "% of Damage Leeched as Life"); break;
            case P::FireDamage: out.push_back("Adds " + a + "-" + b + " Fire Damage"); break;
            case P::ElectricalDamage: out.push_back("Adds " + a + "-" + b + " Electrical Damage"); break;
            case P::PlasmaDamage: out.push_back("Adds " + a + "-" + b + " Plasma Damage"); break;
            case P::Range: out.push_back("+" + a + " Range"); break;
            case P::Strength: out.push_back("+" + a + " to Strength"); break;
            case P::Agility: out.push_back("+" + a + " to Agility"); break;
            case P::Perception: out.push_back("+" + a + " to Perception"); break;
            case P::Luck: out.push_back("+" + a + " to Luck"); break;
            case P::Life: out.push_back("+" + a + " to Life"); break;
            case P::MagicFind: out.push_back(a + "% Better Chance of Getting Magic Items"); break;
            case P::TwoShot: out.push_back("Two Shot: fires an extra projectile"); break;
            case P::Instigating: out.push_back("Instigating: double damage on targets at full health"); break;
            case P::Explosive: out.push_back("Explosive: bullets burst for " + a + "-" + b + " in a hex"); break;
            case P::Executioners: out.push_back("Executioner's: +50% damage on targets below a third of their life"); break;
            case P::Penetrating: out.push_back("Penetrating: ignores " + a + "% of damage resistance"); break;
            case P::Vampires: out.push_back("Vampire's: heals " + a + "% of damage dealt"); break;
            case P::Count: break;
        }
    }
    return out;
}

// clang-format off
const std::vector<UniqueWeapon>& uniqueWeapons() {
    using IP = ItemProperty;
    static const std::vector<UniqueWeapon> list = {
        {"Red Ryder LE",          "Red Ryder LE BB Gun", 3,  {IP{P::AttackRating, 50, 50}, IP{P::CriticalChance, 25, 25}}},
        {"Ratslayer",             "Hunting Rifle",       4,  {IP{P::AttackRating, 40, 40}, IP{P::EnhancedDamage, 30, 30}, IP{P::Agility, 1, 1}}},
        {"Maria",                 "9mm Mauser",          5,  {IP{P::EnhancedDamage, 60, 60}, IP{P::AttackSpeed, 20, 20}}},
        {"That Gun",              ".223 Pistol",         6,  {IP{P::EnhancedDamage, 50, 50}, IP{P::CriticalChance, 15, 15}}},
        {"\"Little Jesus\"",      "\"Little Jesus\"",    8,  {IP{P::EnhancedDamage, 60, 60}, IP{P::AttackSpeed, 20, 20}, IP{P::CriticalChance, 10, 10}}},
        {"Lucky",                 ".44 Magnum Revolver", 8,  {IP{P::CriticalChance, 20, 20}, IP{P::Luck, 2, 2}, IP{P::MagicFind, 25, 25}}},
        {"Wild Bill's Sidearm",   "Desert Eagle .44",    9,  {IP{P::EnhancedDamage, 40, 40}, IP{P::CriticalChance, 12, 12}, IP{P::AttackSpeed, 10, 10}}},
        {"Lincoln's Repeater",    "Hunting Rifle",       10, {IP{P::EnhancedDamage, 45, 45}, IP{P::AttackRating, 25, 25}, IP{P::Perception, 1, 1}}},
        {"Spray n' Pray",         "10mm SMG",            10, {IP{P::Explosive, 8, 20}, IP{P::AttackSpeed, 15, 15}}},
        {"Protectron's Gaze",     "Laser Pistol",        10, {IP{P::AttackSpeed, 40, 40}, IP{P::ElectricalDamage, 5, 15}}},
        {"Kellogg's Pistol",      "10mm Pistol",         12, {IP{P::Instigating, 100, 100}, IP{P::EnhancedDamage, 40, 40}, IP{P::AttackSpeed, 25, 25}}},
        {"Smuggler's End",        "Laser Pistol",        12, {IP{P::CriticalChance, 25, 25}, IP{P::AttackRating, 30, 30}}},
        {"Kremvh's Tooth",        "Combat Knife",        12, {IP{P::EnhancedDamage, 80, 80}, IP{P::LifeLeech, 8, 8}}},
        {"Overseer's Guardian",   "Assault Rifle",       14, {IP{P::TwoShot, 75, 75}, IP{P::EnhancedDamage, 25, 25}}},
        {"Jingwei's Shocksword",  "Wakizashi Blade",     14, {IP{P::ElectricalDamage, 10, 25}, IP{P::EnhancedDamage, 40, 40}}},
        {"Paciencia",             "Sniper Rifle",        14, {IP{P::EnhancedDamage, 60, 60}, IP{P::CriticalChance, 15, 15}, IP{P::Perception, 1, 1}}},
        {"Blackhawk",             ".44 Magnum Revolver", 15, {IP{P::EnhancedDamage, 70, 70}, IP{P::Strength, 1, 1}}},
        {"Xuanlong Assault Rifle","Assault Rifle",       16, {IP{P::EnhancedDamage, 35, 35}, IP{P::AttackSpeed, 20, 20}}},
        {"Medicine Stick",        "Scoped Hunting Rifle",16, {IP{P::EnhancedDamage, 50, 50}, IP{P::Life, 30, 30}, IP{P::Vampires, 3, 3}}},
        {"Righteous Authority",   "Laser Rifle",         18, {IP{P::EnhancedDamage, 50, 50}, IP{P::CriticalChance, 20, 20}, IP{P::AttackSpeed, 15, 15}}},
        {"This Machine",          "FN FAL",              18, {IP{P::EnhancedDamage, 45, 45}, IP{P::AttackRating, 30, 30}, IP{P::Penetrating, 30, 30}}},
        {"Victory Rifle",         "Sniper Rifle",        20, {IP{P::EnhancedDamage, 80, 80}, IP{P::Executioners, 50, 50}}},
        {"Oh, Baby!",             "Super Sledge",        20, {IP{P::EnhancedDamage, 100, 100}, IP{P::Strength, 2, 2}}},
        {"Pew Pew",               "Laser Rifle",         20, {IP{P::AttackSpeed, 30, 30}, IP{P::EnhancedDamage, 60, 60}}},
        {"Solar Scorcher",        "Solar Scorcher",      22, {IP{P::FireDamage, 10, 30}, IP{P::EnhancedDamage, 40, 40}}},
        {"Alien Blaster",         "Alien Blaster",       25, {IP{P::CriticalChance, 30, 30}, IP{P::PlasmaDamage, 10, 20}}},
    };
    return list;
}
// clang-format on

void LootTable::load(const ItemLibrary& items) {
    items_ = &items;
    bases_.clear();
    for (const ItemProto& p : items.items())
        if (lootable(p)) bases_.push_back(&p);
}

Quality LootTable::rollQuality(int itemLevel, int magicFind, std::mt19937& rng) {
    // Out of 1000, as Diablo II's quality checks go best first. Magic find helps less the more there is of it for the
    // best qualities (Diablo II's diminishing returns), and deeper levels drop better things.
    const int mf = std::max(0, magicFind);
    const int mfBest = mf * 250 / (mf + 250), mfRare = mf * 600 / (mf + 600);
    const int lvl = std::max(1, itemLevel);
    const int unique = (6 + lvl / 4) * (100 + mfBest) / 100;
    const int legendary = (14 + lvl / 3) * (100 + mfBest) / 100;
    const int rare = (60 + lvl) * (100 + mfRare) / 100;
    const int magic = (280 + 2 * lvl) * (100 + mf) / 100;
    int r = std::uniform_int_distribution<int>(0, 999)(rng);
    if ((r -= unique) < 0) return Quality::Unique;
    if ((r -= legendary) < 0) return Quality::Legendary;
    if ((r -= rare) < 0) return Quality::Rare;
    if ((r -= magic) < 0) return Quality::Magic;
    return Quality::Normal;
}

LootItem LootTable::make(const ItemProto& base, Quality quality, int itemLevel, std::mt19937& rng) const {
    LootItem it;
    it.pid = base.pid;
    it.base = base.name;
    it.quality = quality;
    it.itemLevel = std::max(1, itemLevel);
    it.name = base.name;
    const bool ranged = rangedBase(base);
    std::vector<int> groups;
    auto add = [&](bool prefix) -> const Affix* {
        const auto c = candidates(it.itemLevel, prefix, ranged, groups);
        if (c.empty()) return nullptr;
        // Higher tiers of a group replace lower ones: prefer the best tier the level allows, as Diablo II's item level
        // makes the better affixes possible (not certain): pick among the candidates weighted toward higher levels.
        std::vector<int> w;
        for (const Affix* a : c) w.push_back(1 + a->level);
        const Affix* a = c[std::discrete_distribution<size_t>(w.begin(), w.end())(rng)];
        groups.push_back(a->group);
        it.properties.push_back(rolled(*a, rng));
        return a;
    };
    switch (quality) {
        case Quality::Normal:
        case Quality::Unique: break;
        case Quality::Magic: {
            // A prefix, a suffix, or both.
            const int kind = std::uniform_int_distribution<int>(0, 2)(rng);
            const Affix* pre = kind != 1 ? add(true) : nullptr;
            const Affix* suf = kind != 0 ? add(false) : nullptr;
            it.name = std::string(pre ? std::string(pre->name) + " " : "") + base.name + (suf ? " " + std::string(suf->name) : "");
            break;
        }
        case Quality::Rare: {
            const int n = std::uniform_int_distribution<int>(3, 6)(rng);
            int prefixes = 0, suffixes = 0;
            for (int k = 0; k < n; ++k) {
                const bool pre = (prefixes < 3 && (suffixes >= 3 || std::uniform_int_distribution<int>(0, 1)(rng)));
                if (add(pre)) (pre ? prefixes : suffixes)++;
            }
            const char* first = kRareFirst[std::uniform_int_distribution<size_t>(0, std::size(kRareFirst) - 1)(rng)];
            const char* second = ranged ? kRareRanged[std::uniform_int_distribution<size_t>(0, std::size(kRareRanged) - 1)(rng)]
                                        : kRareMelee[std::uniform_int_distribution<size_t>(0, std::size(kRareMelee) - 1)(rng)];
            it.name = std::string(first) + " " + second;
            break;
        }
        case Quality::Legendary: {
            std::vector<const LegendaryEffect*> fx;
            for (const LegendaryEffect& e : legendaryEffects())
                if (!e.rangedOnly || ranged) fx.push_back(&e);
            const LegendaryEffect* e = fx[std::uniform_int_distribution<size_t>(0, fx.size() - 1)(rng)];
            ItemProperty p;
            p.property = e->property;
            p.min = rollRange(e->lo, e->hi, rng) + (e->property == P::Explosive ? it.itemLevel / 2 : 0);
            p.max = e->property == P::Explosive ? p.min * 2 : p.min;
            it.properties.push_back(p);
            const int n = std::uniform_int_distribution<int>(1, 3)(rng);
            for (int k = 0; k < n; ++k) add(std::uniform_int_distribution<int>(0, 1)(rng) == 0);
            it.name = std::string(e->name) + " " + base.name;
            break;
        }
    }
    return it;
}

LootItem LootTable::roll(int itemLevel, int magicFind, std::mt19937& rng, int32_t pid) const {
    const int lvl = std::max(1, itemLevel);
    Quality q = rollQuality(lvl, magicFind, rng);
    if (q == Quality::Unique && pid < 0 && items_) {
        // A unique this level can drop, on its own base.
        std::vector<const UniqueWeapon*> can;
        for (const UniqueWeapon& u : uniqueWeapons())
            if (u.level <= lvl && items_->byName(u.base)) can.push_back(&u);
        if (!can.empty()) {
            const UniqueWeapon* u = can[std::uniform_int_distribution<size_t>(0, can.size() - 1)(rng)];
            const ItemProto* base = items_->byName(u->base);
            LootItem it = make(*base, Quality::Unique, lvl, rng);
            it.name = u->name;
            it.properties = u->properties;
            return it;
        }
        q = Quality::Rare;  // none yet at this level: a rare instead
    }
    const ItemProto* base = nullptr;
    if (pid >= 0 && items_) base = items_->byPid(pid);
    if (!base) {
        // Weapons up to a little above the level, the ones near it more often.
        std::vector<const ItemProto*> can;
        std::vector<int> w;
        for (const ItemProto* p : bases_) {
            const int bl = baseLevel(*p);
            if (bl > lvl + 1) continue;
            can.push_back(p);
            w.push_back(1 + std::max(0, 10 - (lvl - bl)));
        }
        if (can.empty()) return LootItem{};
        base = can[std::discrete_distribution<size_t>(w.begin(), w.end())(rng)];
    }
    if (q == Quality::Unique) q = Quality::Rare;
    return make(*base, q, lvl, rng);
}

void applyLoot(const LootItem& item, Weapon* w) {
    if (item.quality != Quality::Normal) w->quality = qualityName(item.quality);
    for (const ItemProperty& p : item.properties) {
        switch (p.property) {
            case P::EnhancedDamage: w->enhancedDamage += p.min; break;
            case P::AddedDamage: w->addedMin += p.min; w->addedMax += p.max; break;
            case P::AttackRating: w->attackRatingPercent += p.min; break;
            case P::AttackSpeed: w->secondsPerAttack /= 1.0f + p.min / 100.0f; break;
            case P::CriticalChance: w->criticalChance += p.min; break;
            case P::LifeLeech: w->lifeLeech += p.min; break;
            case P::FireDamage:
            case P::ElectricalDamage:
            case P::PlasmaDamage:
                w->energyType = p.property == P::FireDamage ? DamageType::Fire
                                : p.property == P::ElectricalDamage ? DamageType::Electrical
                                                                    : DamageType::Plasma;
                w->energyMin += p.min;
                w->energyMax += p.max;
                break;
            case P::Range: if (w->ranged) w->range += p.min; break;
            case P::TwoShot:
            case P::Instigating:
            case P::Explosive:
            case P::Executioners:
            case P::Penetrating:
            case P::Vampires:
                w->legendary = int(p.property);
                w->legendaryMin = p.min;
                w->legendaryMax = p.max;
                break;
            default: break;
        }
    }
    w->name = item.name;
}

void applyLootToWielder(const LootItem& item, Critter* c) {
    c->special[Stat::Strength] = std::min(kStatMax, c->special[Stat::Strength] + item.value(P::Strength));
    c->special[Stat::Agility] = std::min(kStatMax, c->special[Stat::Agility] + item.value(P::Agility));
    c->special[Stat::Perception] = std::min(kStatMax, c->special[Stat::Perception] + item.value(P::Perception));
    c->special[Stat::Luck] = std::min(kStatMax, c->special[Stat::Luck] + item.value(P::Luck));
    const int life = item.value(P::Life);
    c->maxHitPoints += life;
    c->hitPoints += life;
}

int magicFindFromLuck(int luck) { return std::max(0, luck - 5) * 5; }

}  // namespace canaveral
