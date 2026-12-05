#include "loot.h"

#include <algorithm>
#include <cstring>

#include "loadout.h"

namespace canaveral {
namespace {

using P = Property;

const char* kRareFirst[] = {"Rust", "Ash", "Glow", "Dust", "Rad", "Bone", "Iron", "Scrap", "Storm", "Grave", "Ghoul",
                            "Vault", "Mojave", "Sand", "Bloat", "Cinder", "Brahmin", "Atom", "Neon", "Doom", "Blight",
                            "Gecko", "Raider", "Cazador", "Mire", "Pip", "Nuka", "Fission"};
const char* kRareRanged[] = {"Spitter", "Thunder", "Whisper", "Kiss", "Bark", "Song", "Howl", "Barker", "Cough", "Roar",
                             "Bolt", "Shot", "Repeater", "Sermon", "Verdict", "Cannon"};
const char* kRareMelee[] = {"Fang", "Bite", "Edge", "Sting", "Hammer", "Tooth", "Claw", "Mauler", "Splitter",
                            "Knuckle", "Cleaver", "Breaker", "Spike", "Rend"};
const char* kRareTrinket[] = {"Charm", "Eye", "Band", "Token", "Knot", "Mark", "Sigil", "Loop", "Chain", "Tag",
                              "Ward", "Keepsake", "Grip", "Coil", "Spiral", "Hoop"};
const char* kRareArmor[] = {"Hide", "Shell", "Coat", "Carapace", "Shroud", "Plate", "Mantle", "Skin", "Ward", "Husk",
                            "Wrap", "Bulwark", "Cuirass", "Duster"};

// Bases only a unique is built on, and things that aren't loot.
bool lootable(const ItemProto& p) {
    if (p.hidden()) return false;
    if (const int acc = LootTable::accessorySlot(p)) {
        // The named ones (Blondie's Dog Tags, Anna's Gold Locket, Cornelius' Gold Watch) only come as uniques.
        static const char* kPlain[] = {"Mirrored Shades", "Spectacles", "Dog Tags", "Gold Locket", "Necklace",
                                       "Boxing Gloves", "Plated Boxing Gloves", "Rubber Boots", "Sheriff's Badge",
                                       "COC Badge", "Talisman", "Ranger Pin", "Key Ring", "Brotherhood Bracelet",
                                       "Night Vision Goggles"};
        for (const char* n : kPlain)
            if (p.name == n) return acc != 0;
        return false;
    }
    if (p.kind == ItemKind::Armor) return p.name != "Bridgekeeper's Robes";
    if (p.kind != ItemKind::Weapon) return false;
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

int baseLevel(const ItemProto& p) {
    if (LootTable::accessorySlot(p)) return 1;  // trinkets drop at every level; their affixes carry the level
    if (p.kind == ItemKind::Armor)
        return std::clamp((p.armor.armorClass + 2 * p.armor.threshold[0] + p.armor.resistance[0] / 5) / 5, 1, 40);
    return std::clamp((p.weapon.minDamage + p.weapon.maxDamage) / 6, 1, 40);
}

int slotOf(const ItemProto& p) {
    if (const int acc = LootTable::accessorySlot(p)) return acc;
    if (p.kind == ItemKind::Armor) return kArmor;
    return p.weapon.range1 > 2 ? kRanged : kMelee;
}

int rollRange(int lo, int hi, std::mt19937& rng) {
    return std::uniform_int_distribution<int>(std::min(lo, hi), std::max(lo, hi))(rng);
}

template <class T>
const T& pick(const T* arr, size_t n, std::mt19937& rng) {
    return arr[std::uniform_int_distribution<size_t>(0, n - 1)(rng)];
}

std::string pct(int v) { return std::to_string(v) + "%"; }

std::string line(const ItemProperty& p) {
    const std::string a = std::to_string(p.min), b = std::to_string(p.max);
    const std::string range = a + "-" + b;
    auto sign = [&](int v) { return (v >= 0 ? "+" : "") + std::to_string(v); };
    switch (p.property) {
        case P::EnhancedDamage: return sign(p.min) + "% Enhanced Damage";
        case P::AddedDamage: return "Adds " + range + " Damage";
        case P::AttackRating: return sign(p.min) + "% Attack Rating";
        case P::AttackSpeed: return sign(p.min) + "% Attack Speed";
        case P::CriticalChance: return sign(p.min) + "% Critical Chance";
        case P::DeadlyStrike: return pct(p.min) + " Deadly Strike (double damage)";
        case P::CrushingBlow: return pct(p.min) + " Chance of Crushing Blow";
        case P::OpenWounds: return pct(p.min) + " Chance of Open Wounds";
        case P::LifeLeech: return pct(p.min) + " Life Stolen per Hit";
        case P::LifeAfterKill: return "+" + a + " Life after each Kill";
        case P::Knockback: return pct(p.min) + " Chance to Knock Back";
        case P::Slow: return pct(p.min) + " Chance to Slow Target";
        case P::Fear: return pct(p.min) + " Chance the Target Flees";
        case P::IgnoreDefense: return "Ignores Target's Defense";
        case P::FireDamage: return "Adds " + range + " Fire Damage";
        case P::ElectricalDamage: return "Adds " + range + " Electrical Damage";
        case P::PlasmaDamage: return "Adds " + range + " Plasma Damage";
        case P::LaserDamage: return "Adds " + range + " Laser Damage";
        case P::EmpDamage: return "Adds " + range + " EMP Damage (robots only)";
        case P::PoisonDamage: return "Adds " + range + " Poison Damage over 4 Seconds";
        case P::VsHumans: return sign(p.min) + "% Damage to Humans";
        case P::VsMutants: return sign(p.min) + "% Damage to Mutants";
        case P::VsGhouls: return sign(p.min) + "% Damage to Ghouls";
        case P::VsRobots: return sign(p.min) + "% Damage to Robots";
        case P::VsAnimals: return sign(p.min) + "% Damage to Animals";
        case P::VsInsects: return sign(p.min) + "% Damage to Insects";
        case P::VsAliens: return sign(p.min) + "% Damage to Aliens";
        case P::Range: return sign(p.min) + " Range";
        case P::WeaponSkill: return sign(p.min) + "% to Weapon Skill";
        case P::Strength: return sign(p.min) + " to Strength";
        case P::Perception: return sign(p.min) + " to Perception";
        case P::Endurance: return sign(p.min) + " to Endurance";
        case P::Charisma: return sign(p.min) + " to Charisma";
        case P::Intelligence: return sign(p.min) + " to Intelligence";
        case P::Agility: return sign(p.min) + " to Agility";
        case P::Luck: return sign(p.min) + " to Luck";
        case P::AllSpecial: return sign(p.min) + " to all S.P.E.C.I.A.L.";
        case P::Life: return sign(p.min) + " to Life";
        case P::LifeRegen: return "Replenish Life +" + a + " per 5 Seconds";
        case P::MagicFind: return pct(p.min) + " Better Chance of Getting Magic Items";
        case P::CapsFind: return pct(p.min) + " Extra Caps from Monsters";
        case P::EnhancedDefense: return sign(p.min) + "% Enhanced Defense";
        case P::Defense: return sign(p.min) + " Armor Class";
        case P::DamageThreshold: return sign(p.min) + " Damage Threshold";
        case P::ResistNormal: return "Normal Resist " + sign(p.min) + "%";
        case P::ResistLaser: return "Laser Resist " + sign(p.min) + "%";
        case P::ResistFire: return "Fire Resist " + sign(p.min) + "%";
        case P::ResistPlasma: return "Plasma Resist " + sign(p.min) + "%";
        case P::ResistElectrical: return "Electrical Resist " + sign(p.min) + "%";
        case P::ResistEmp: return "EMP Resist " + sign(p.min) + "%";
        case P::ResistExplosion: return "Explosion Resist " + sign(p.min) + "%";
        case P::ResistAll: return "All Resistances " + sign(p.min) + "%";
        case P::DamageReduced: return "Damage Reduced by " + a;
        case P::FasterRun: return sign(p.min) + "% Faster Run/Walk";
        case P::FasterHitRecovery: return sign(p.min) + "% Faster Hit Recovery";
        case P::Thorns: return "Attacker Takes Damage of " + a;
        case P::Sneak: return sign(p.min) + "% to Sneak";
        case P::PoisonResist: return "Poison Resist " + sign(p.min) + "%";
        case P::ReduceVsHumans: return pct(p.min) + " Less Damage from Humans";
        case P::ReduceVsMutants: return pct(p.min) + " Less Damage from Mutants";
        case P::ReduceVsGhouls: return pct(p.min) + " Less Damage from Ghouls";
        case P::ReduceVsRobots: return pct(p.min) + " Less Damage from Robots";
        case P::ReduceVsAnimals: return pct(p.min) + " Less Damage from Animals";
        case P::ReduceVsInsects: return pct(p.min) + " Less Damage from Insects";
        case P::ReduceVsAliens: return pct(p.min) + " Less Damage from Aliens";
        case P::TwoShot: return "Two Shot: fires an extra projectile (" + pct(p.min) + ")";
        case P::Instigating: return "Instigating: double damage on targets at full health";
        case P::Explosive: return "Explosive: hits burst for " + range + " in a hex";
        case P::Executioners: return "Executioner's: +" + pct(p.min) + " damage on targets below a third of their life";
        case P::Penetrating: return "Penetrating: ignores " + pct(p.min) + " of damage resistance";
        case P::Vampires: return "Vampire's: heals " + pct(p.min) + " of damage dealt";
        case P::Bloodied: return "Bloodied: up to +" + pct(p.min) + " damage the lower your life";
        case P::Berserkers: return "Berserker's: +" + pct(p.min) + " damage while unarmoured";
        case P::Furious: return "Furious: +" + pct(p.min) + " damage per consecutive hit on a target";
        case P::LuckyCrits: return "Lucky: critical hits do double damage";
        case P::Nocturnal: return "Nocturnal: up to +" + pct(p.min) + " damage in the dark";
        case P::Staggering: return "Staggering: " + pct(p.min) + " chance to stagger";
        case P::Wounding: return "Wounding: the target bleeds for " + a + " over 5 seconds";
        case P::Incendiary: return "Incendiary: the target burns for " + a + " over 3 seconds";
        case P::Irradiated: return "Irradiated: " + a + " radiation damage over 5 seconds";
        case P::Violent: return "Violent: +" + pct(p.min) + " damage, -25% attack rating";
        case P::Bolstering: return "Bolstering: up to +" + pct(p.min) + " resistance the lower your life";
        case P::Vanguards: return "Vanguard's: up to +" + pct(p.min) + " resistance the higher your life";
        case P::Cavaliers: return "Cavalier's: " + pct(p.min) + " less damage while moving";
        case P::Sentinels: return "Sentinel's: " + pct(p.min) + " less damage while standing still";
        case P::Chameleon: return "Chameleon: +" + pct(p.min) + " Sneak while standing still";
        case P::Punishing: return "Punishing: reflects " + pct(p.min) + " of melee damage";
        case P::Martyrs: return "Martyr's: " + pct(p.min) + " less damage at a fifth of your life or less";
        case P::Duelists: return "Duelist's: " + pct(p.min) + " chance to stagger a melee attacker";
        case P::Unyielding: return "Unyielding: +" + a + " Armor Class at a fifth of your life or less";
        case P::Regenerating: return "Regenerating: +" + a + " life every 5 seconds";
        case P::LifeSaving: return "Life Saving: once a fight, a killing blow leaves you on " + pct(p.min) + " life";
        case P::AutoStim: return "Auto Stim: once a fight, heals " + pct(p.min) + " when your life runs low";
        case P::NocturnalArmor: return "Nocturnal: " + pct(p.min) + " less damage in the dark";
        case P::Count: break;
    }
    return "";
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

}  // namespace

int LootTable::accessorySlot(const ItemProto& p) {
    const std::string& n = p.name;
    // Fallout 2's boxing gloves are weapons; their icons serve as wearable gloves.
    if (p.kind == ItemKind::Weapon) return (n == "Boxing Gloves" || n == "Plated Boxing Gloves") ? kHand : 0;
    if (p.kind == ItemKind::Armor) return 0;
    auto has = [&](const char* k) { return n.find(k) != std::string::npos; };
    if (has("Shades") || has("Glasses") || has("Spectacles") || has("Goggles") || has("Hat") || has("Helmet")) return kHead;
    if (has("Bracelet")) return kHand;
    if (has("Dog Tags") || has("Locket") || has("Necklace")) return kNeck;
    if (n == "Cornelius' Gold Watch" || n == "Pip Boy Lingual Enhancer" || n == "Pip Boy Medical Enhancer") return kHand;
    if (has("Boots")) return kFeet;
    if (n == "Key Ring") return kRing;
    if (n == "Talisman" || n == "Ranger Pin") return kCharm;
    if (has("Badge")) return n == "Stables ID Badge" ? 0 : kCharm;
    return 0;
}

const char* slotName(int slot) {
    switch (slot) {
        case kMelee: return "Melee";
        case kRanged: return "Ranged";
        case kArmor: return "Armour";
        case kHead: return "Head";
        case kNeck: return "Neck";
        case kHand: return "Hand";
        case kRing: return "Ring";
        case kFeet: return "Feet";
        case kCharm: return "Charm";
    }
    return "";
}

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
        const std::string l = line(p);
        if (!l.empty()) out.push_back(l);
    }
    return out;
}

LootStats LootItem::stats() const {
    LootStats s;
    for (const ItemProperty& p : properties) s.add(p.property, p.min, p.max);
    return s;
}

void LootTable::load(const ItemLibrary& items) {
    items_ = &items;
    weapons_.clear();
    armors_.clear();
    accessories_.clear();
    for (const ItemProto& p : items.items()) {
        if (!lootable(p)) continue;
        if (accessorySlot(p)) accessories_.push_back(&p);
        else (p.kind == ItemKind::Armor ? armors_ : weapons_).push_back(&p);
    }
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
    it.armor = base.kind == ItemKind::Armor;
    it.base = base.name;
    const int slot = slotOf(base);
    it.slot = slot;
    // Trinkets are Magic, Rare or Unique, as Diablo II's jewellery is: a legendary roll becomes a rare.
    if (quality == Quality::Legendary && (slot & kAccessory)) quality = Quality::Rare;
    if (quality == Quality::Normal && (slot & kAccessory)) quality = Quality::Magic;  // never a plain trinket
    it.quality = quality;
    it.itemLevel = std::max(1, itemLevel);
    // The name a piece shows: the Key Ring stands in for a ring, so it shows as one.
    const std::string shown = base.name == "Key Ring" ? "Ring" : base.name;
    it.name = shown;
    std::vector<int> families;
    auto add = [&](bool prefix) -> const Affix* {
        std::vector<const Affix*> c;
        std::vector<int> w;
        for (const Affix& a : affixList())
            if (a.prefix == prefix && a.level <= it.itemLevel && (a.slots & slot) &&
                std::find(families.begin(), families.end(), a.family) == families.end()) {
                c.push_back(&a);
                w.push_back(1 + a.level);  // the deeper tiers the level allows come more often
            }
        if (c.empty()) return nullptr;
        const Affix* a = c[std::discrete_distribution<size_t>(w.begin(), w.end())(rng)];
        families.push_back(a->family);
        it.properties.push_back(rolled(*a, rng));
        if (a->second != Property::Count) {
            ItemProperty p2;
            p2.property = a->second;
            p2.min = p2.max = rollRange(a->lo2, a->hi2, rng);
            it.properties.push_back(p2);
        }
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
            it.name = std::string(pre ? std::string(pre->name) + " " : "") + shown + (suf ? " " + std::string(suf->name) : "");
            break;
        }
        case Quality::Rare: {
            const int n = std::uniform_int_distribution<int>(3, 6)(rng);
            int prefixes = 0, suffixes = 0;
            for (int k = 0; k < n; ++k) {
                const bool pre = (prefixes < 3 && (suffixes >= 3 || std::uniform_int_distribution<int>(0, 1)(rng)));
                if (add(pre)) (pre ? prefixes : suffixes)++;
            }
            const char* first = pick(kRareFirst, std::size(kRareFirst), rng);
            const char* second = (slot & kAccessory) ? pick(kRareTrinket, std::size(kRareTrinket), rng)
                                 : slot == kArmor   ? pick(kRareArmor, std::size(kRareArmor), rng)
                                 : slot == kRanged ? pick(kRareRanged, std::size(kRareRanged), rng)
                                                   : pick(kRareMelee, std::size(kRareMelee), rng);
            it.name = std::string(first) + " " + second;
            break;
        }
        case Quality::Legendary: {
            std::vector<const LegendaryEffect*> fx;
            for (const LegendaryEffect& e : legendaryList())
                if (e.slots & slot) fx.push_back(&e);
            const LegendaryEffect* e = fx[std::uniform_int_distribution<size_t>(0, fx.size() - 1)(rng)];
            for (ItemProperty p : e->properties) {
                if (p.property == P::Explosive) {  // bursts grow with the item level
                    p.min += it.itemLevel / 2;
                    p.max += it.itemLevel;
                }
                it.properties.push_back(p);
            }
            const int n = std::uniform_int_distribution<int>(1, 3)(rng);
            for (int k = 0; k < n; ++k) add(std::uniform_int_distribution<int>(0, 1)(rng) == 0);
            it.name = std::string(e->name) + " " + shown;
            break;
        }
    }
    return it;
}

LootItem LootTable::unique(const std::string& name) const {
    for (const UniqueItem& u : uniqueList())
        if (u.name == name && items_)
            if (const ItemProto* base = items_->byName(u.base)) {
                LootItem it;
                it.pid = base->pid;
                it.armor = base->kind == ItemKind::Armor;
                it.slot = slotOf(*base);
                it.base = base->name;
                it.quality = Quality::Unique;
                it.itemLevel = u.level;
                it.name = u.name;
                it.properties = u.properties;
                return it;
            }
    return LootItem{};
}

LootItem LootTable::roll(int itemLevel, int magicFind, std::mt19937& rng, int32_t pid, int armorPercent,
                         int accessoryPercent) const {
    const int lvl = std::max(1, itemLevel);
    Quality q = rollQuality(lvl, magicFind, rng);
    const ItemProto* forced = pid >= 0 && items_ ? items_->byPid(pid) : nullptr;
    // Weapon, armour or accessory.
    int kind = 0;  // 0 weapon, 1 armour, 2 accessory
    if (forced) {
        kind = accessorySlot(*forced) ? 2 : forced->kind == ItemKind::Armor ? 1 : 0;
    } else {
        const int r = std::uniform_int_distribution<int>(1, 100)(rng);
        if (r <= accessoryPercent && !accessories_.empty()) kind = 2;
        else if (r <= accessoryPercent + armorPercent && !armors_.empty()) kind = 1;
    }
    const bool armor = kind == 1;
    if (q == Quality::Unique && items_) {
        // A unique this level can drop, of the kind rolled (and of the forced base, if any).
        std::vector<const UniqueItem*> can;
        for (const UniqueItem& u : uniqueList()) {
            if (u.level > lvl) continue;
            const ItemProto* b = items_->byName(u.base);
            if (!b || (forced && b != forced)) continue;
            const int bk = accessorySlot(*b) ? 2 : b->kind == ItemKind::Armor ? 1 : 0;
            if (bk != kind) continue;
            can.push_back(&u);
        }
        if (!can.empty()) return unique(can[std::uniform_int_distribution<size_t>(0, can.size() - 1)(rng)]->name);
        q = Quality::Rare;  // none yet at this level: a rare instead
    }
    const ItemProto* base = forced;
    if (!base) {
        // Pieces up to a little above the level, the ones near it more often.
        const auto& pool = kind == 2 ? accessories_ : armor ? armors_ : weapons_;
        std::vector<const ItemProto*> can;
        std::vector<int> w;
        for (const ItemProto* p : pool) {
            const int bl = baseLevel(*p);
            if (bl > lvl + 1) continue;
            can.push_back(p);
            w.push_back(1 + std::max(0, 10 - (lvl - bl)));
        }
        if (can.empty()) return LootItem{};
        base = can[std::discrete_distribution<size_t>(w.begin(), w.end())(rng)];
    }
    return make(*base, q, lvl, rng);
}

LootItem LootTable::rollAtLeast(int itemLevel, int magicFind, Quality minimum, std::mt19937& rng) const {
    LootItem it = roll(itemLevel, magicFind, rng);
    if (it.pid < 0 || int(it.quality) >= int(minimum) || !items_) return it;
    if (const ItemProto* base = items_->byPid(it.pid)) {
        Quality q = minimum;
        if (q == Quality::Legendary && (it.slot & kAccessory)) q = Quality::Rare;  // trinkets have no stars
        if (q == Quality::Unique) q = Quality::Legendary;
        return make(*base, q, itemLevel, rng);
    }
    return it;
}

void applyLoot(const LootItem& item, Weapon* w) {
    if (item.quality != Quality::Normal) w->quality = qualityName(item.quality);
    for (const ItemProperty& p : item.properties) w->loot.add(p.property, p.min, p.max);
    const int speed = w->loot[P::AttackSpeed];
    if (speed != 0) w->secondsPerAttack /= std::max(0.25f, 1.0f + speed / 100.0f);
    if (w->ranged) w->range += w->loot[P::Range];
    w->name = item.name;
}

namespace {
void addSpecial(Critter* c, const LootItem& item) {
    const int all = item.value(P::AllSpecial);
    const P stats[] = {P::Strength, P::Perception, P::Endurance, P::Charisma, P::Intelligence, P::Agility, P::Luck};
    for (int k = 0; k < kStatCount; ++k)
        c->special.values[size_t(k)] = std::clamp(c->special.values[size_t(k)] + item.value(stats[k]) + all, kStatMin, kStatMax);
    const int life = item.value(P::Life);
    c->maxHitPoints = std::max(1, c->maxHitPoints + life);
    c->hitPoints = std::max(1, c->hitPoints + life);
}

// Properties that belong to the wearer, wherever they are carried: life, SPECIAL, regeneration, finding, defenses.
bool wearerProperty(P p) { return p >= P::Strength && p != P::Count && !(p >= P::TwoShot && p <= P::Violent); }
}  // namespace

void applyLootToWielder(const LootItem& item, Critter* c) {
    for (const ItemProperty& p : item.properties)
        if (wearerProperty(p.property)) c->gear.add(p.property, p.min, p.max);
    addSpecial(c, item);
    const int run = item.value(P::FasterRun);
    if (run != 0) c->secondsPerHex /= std::max(0.25f, 1.0f + run / 100.0f);
    c->sneakBonus += item.value(P::Sneak);
}

void applyArmorLoot(const LootItem& item, int baseArmorClass, Critter* c) {
    // Everything an armour piece carries is its wearer's, weapon-side affixes included (Powered's speed).
    for (const ItemProperty& p : item.properties) c->gear.add(p.property, p.min, p.max);
    addSpecial(c, item);
    c->armorClass += baseArmorClass * item.value(P::EnhancedDefense) / 100 + item.value(P::Defense);
    const int dt = item.value(P::DamageThreshold), all = item.value(P::ResistAll);
    const P resist[kDamageTypes] = {P::ResistNormal, P::ResistLaser, P::ResistFire, P::ResistPlasma,
                                    P::ResistElectrical, P::ResistEmp, P::ResistExplosion};
    for (int k = 0; k < kDamageTypes; ++k) {
        c->threshold[size_t(k)] += dt;
        c->resistance[size_t(k)] += item.value(resist[k]) + all;
    }
    const int run = item.value(P::FasterRun);
    if (run != 0) c->secondsPerHex /= std::max(0.25f, 1.0f + run / 100.0f);
    c->sneakBonus += item.value(P::Sneak);
}

void applyAccessoryLoot(const LootItem& item, Critter* c) {
    LootItem wearer = item;
    wearer.properties.clear();
    for (const ItemProperty& p : item.properties) {
        switch (p.property) {
            case P::AttackRating: case P::AddedDamage: case P::LifeLeech: case P::CriticalChance: case P::FireDamage:
            case P::ElectricalDamage: case P::PlasmaDamage: case P::LaserDamage: case P::EmpDamage: case P::PoisonDamage:
            case P::Slow: case P::DeadlyStrike: case P::Fear: case P::EnhancedDamage: case P::WeaponSkill:
            case P::VsHumans: case P::VsMutants: case P::VsGhouls: case P::VsRobots: case P::VsAnimals: case P::VsInsects:
            case P::VsAliens:
                c->weapon.loot.add(p.property, p.min, p.max);
                break;
            case P::AttackSpeed:
                c->weapon.secondsPerAttack /= std::max(0.25f, 1.0f + p.min / 100.0f);
                break;
            default: wearer.properties.push_back(p); break;
        }
    }
    applyArmorLoot(wearer, 0, c);
}

int magicFindFromLuck(int luck) { return std::max(0, luck - 5) * 5; }

}  // namespace canaveral
