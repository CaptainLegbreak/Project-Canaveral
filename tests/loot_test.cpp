// Diablo II style drops: qualities, affix families and tiers by item level, the legendary effects, the uniques, and
// what every kind of property does in a fight.
#include "../src/balance.h"
#include "../src/loadout.h"
#include "../src/canaveralitems.h"
#include "../src/itemart.h"
#include "../src/itemlook.h"
#include "../src/loot.h"
#include "../src/treasure.h"

#include <cstdio>
#include <map>

using namespace canaveral;

static int failures = 0;
#define CHECK(x)                                                              \
    do {                                                                      \
        if (!(x)) {                                                           \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #x); \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

static ItemProto gun(int pid, const char* name, int lo, int hi, int range) {
    ItemProto p;
    p.pid = pid;
    p.name = name;
    p.kind = ItemKind::Weapon;
    p.weapon.minDamage = lo;
    p.weapon.maxDamage = hi;
    p.weapon.range1 = range;
    p.weapon.apCost1 = 5;
    p.weapon.animation = range > 2 ? 7 : 1;
    p.weapon.ammoCapacity = range > 2 ? 10 : 0;
    return p;
}

static ItemProto suit(int pid, const char* name, int ac, int dt, int dr) {
    ItemProto p;
    p.pid = pid;
    p.name = name;
    p.kind = ItemKind::Armor;
    p.armor.armorClass = ac;
    p.armor.threshold[0] = dt;
    p.armor.resistance[0] = dr;
    return p;
}

// A duel on open ground between a level-10 hero with `heroLoot` (and `heroArmor` worn) and a dummy with `life` that
// hits back with `dummyDamage` in melee when it can. Returns the seconds until the dummy falls (or 120).
struct Duel {
    float seconds = 0;
    int heroLife = 0;
    int dummyLifeLeft = 0;
    std::vector<std::string> log;
};
static Duel duel(const ItemProto& weaponProto, const LootItem* heroLoot, const LootItem* armorLoot, int life,
                 int dummyDamage, CreatureKind kind, int heroStart = 50, unsigned seed = 9, bool melee = false) {
    LevelElevation le;
    le.present = true;
    HexGrid g;
    le.block.assign(size_t(g.tileCount()), 0);
    Factions f = Factions::canaveralDefaults();
    Skirmish s(le, f, seed);
    Critter a;
    a.name = "Hero";
    a.character = true;
    a.level = 10;
    a.faction = f.find("Player");
    a.tile = g.tileOf({50, 50});
    a.weapon = weaponFrom(weaponProto);
    if (heroLoot) applyLoot(*heroLoot, &a.weapon);
    if (armorLoot) applyArmorLoot(*armorLoot, 15, &a);
    a.training[size_t(Skill::SmallGuns)] = 80;
    a.training[size_t(Skill::Melee)] = 80;
    a.maxHitPoints = 100;
    a.hitPoints = heroStart;
    a.packet.fleeAtHealthPercent = 0;
    a.packet.stimpakAtHealthPercent = 0;
    a.packet.fleesWhenOutmatched = false;
    Critter b;
    b.name = "Dummy";
    b.kind = kind;
    b.level = 10;
    b.faction = f.find("Raiders");
    b.tile = g.tileOf({50, melee ? 51 : 54});
    b.maxHitPoints = b.hitPoints = life;
    b.weapon.range = dummyDamage > 0 ? 1 : 0;
    b.weapon.minDamage = b.weapon.maxDamage = dummyDamage;
    b.training[size_t(Skill::Unarmed)] = 200;
    b.packet.fleeAtHealthPercent = 0;
    b.packet.fleesWhenOutmatched = false;
    b.packet.preferredRange = 1;
    s.add(a);
    s.add(b);
    Duel d;
    while (s.critters()[1].alive() && s.critters()[0].alive() && d.seconds < 120) {
        s.step();
        d.seconds += Skirmish::kTick;
    }
    d.heroLife = s.critters()[0].hitPoints;
    d.dummyLifeLeft = s.critters()[1].hitPoints;
    for (const auto& e : s.log()) d.log.push_back(e.text);
    return d;
}

static bool logHas(const Duel& d, const char* text) {
    for (const std::string& l : d.log)
        if (l.find(text) != std::string::npos) return true;
    return false;
}

static ItemProto trinket(int pid, const char* name) {
    ItemProto p;
    p.pid = pid;
    p.name = name;
    p.kind = ItemKind::Misc;
    return p;
}

static LootItem with(std::vector<ItemProperty> props, bool armor = false) {
    LootItem it;
    it.quality = Quality::Magic;
    it.armor = armor;
    it.name = armor ? "Test Armor" : "Test Gun";
    it.properties = std::move(props);
    return it;
}

int main() {
    ItemProto rock = gun(19, "Rock", 1, 4, 10);
    rock.weapon.ammoCapacity = 0;  // thrown: never a drop
    ItemProto robot = gun(290, "Robo Melee Weapon 1", 5, 10, 1);
    robot.extendedFlags = 0x08000000u;  // hidden
    const ItemProto pistol = gun(8, "10mm Pistol", 5, 12, 25);
    const ItemProto knife = gun(4, "Knife", 1, 6, 1);
    const ItemLibrary items = ItemLibrary::fromList(
        {knife, pistol, gun(10, "Hunting Rifle", 8, 20, 40), gun(241, ".223 Pistol", 20, 30, 30),
         gun(397, "YK42B Pulse Rifle", 54, 78, 30), rock, robot, suit(1, "Leather Armor", 15, 2, 25),
         suit(3, "Power Armor", 25, 12, 40), trinket(433, "Mirrored Shades"), trinket(56, "Dog Tags"),
         trinket(54, "Pip Boy Medical Enhancer"), trinket(262, "Rubber Boots"), trinket(445, "Sheriff's Badge"), trinket(83, "Key Ring"),
         trinket(441, "Blondie's Dog Tags"), trinket(413, "Stables ID Badge")});
    LootTable table;
    table.load(items);
    CHECK(table.weaponBaseCount() == 5 && table.armorBaseCount() == 2 && table.accessoryBaseCount() == 5);
    std::mt19937 rng(42);

    // ---- Canaveral's own items (canaveralitems.h): built on their donors, with Tactics pictures ----
    {
        ItemLibrary more = ItemLibrary::fromList({gun(5, "Assault Rifle", 20, 30, 45), trinket(433, "Mirrored Shades"),
                                                  trinket(56, "Dog Tags")});
        CHECK(addCanaveralItems(more) == 3);  // the AK-47, the bracelet and the goggles (the other donors are missing)
        CHECK(addCanaveralItems(more) == 0);  // once only
        const ItemProto* ak = more.byName("AK-47");
        CHECK(ak && ak->pid >= kCanaveralItemPids && ak->weapon.maxDamage == 30 && ak->inventoryFid == -1 &&
              ak->picture.find("AK-47") != std::string::npos);
        LootTable t;
        t.load(more);
        CHECK(LootTable::accessorySlot(*more.byName("Brotherhood Bracelet")) == kHand &&
              LootTable::accessorySlot(*more.byName("Night Vision Goggles")) == kHead && t.accessoryBaseCount() == 4);
    }

    // ---- Treasure classes (treasure.h): what monsters drop, only from the pool ----
    {
        ItemProto capsP = trinket(41, "Bottle Caps"), stimP = trinket(40, "Stimpak"), ammoP = trinket(29, "10mm JHP");
        capsP.kind = stimP.kind = ammoP.kind = ItemKind::Misc;
        std::vector<ItemProto> list = {knife, pistol, suit(1, "Leather Armor", 15, 2, 25), capsP, stimP, ammoP};
        const ItemLibrary lib = ItemLibrary::fromList(list);
        LootTable lt;
        lt.load(lib);
        TreasurePool pool;
        pool.load(lib, &lt);
        CHECK(pool.capsPid() == 41);
        std::mt19937 r(9);
        int normalEmpty = 0, uniqueEquipment = 0, capsLow = 0, capsHigh = 0;
        for (int k = 0; k < 1000; ++k) {
            const auto d = pool.roll(3, EliteRank::Normal, 0, r);
            normalEmpty += d.empty();
            const auto u = pool.roll(3, EliteRank::Unique, 0, r);
            bool eq = false;
            for (const TreasureDrop& t : u) eq |= t.equipment && t.item.quality >= Quality::Magic;
            uniqueEquipment += eq;
            for (const TreasureDrop& t : pool.roll(2, EliteRank::Champion, 0, r)) if (t.pid == 41) capsLow += t.count;
            for (const TreasureDrop& t : pool.roll(30, EliteRank::Champion, 0, r)) if (t.pid == 41) capsHigh += t.count;
        }
        std::printf("treasure: a normal monster drops nothing %d times in 1000; a unique always drops magic or better: %d\n",
                    normalEmpty, uniqueEquipment);
        CHECK(normalEmpty > 500 && normalEmpty < 700);
        CHECK(uniqueEquipment == 1000);
        CHECK(capsHigh > capsLow * 5);
    }

    // ---- The tables ----
    {
        int weapons = 0, armours = 0, trinkets = 0;
        std::map<std::string, int> games;
        for (const UniqueItem& u : uniqueList()) {
            CHECK(!u.properties.empty() && !u.lore.empty());
            const bool armourBase = u.base.find("Armor") != std::string::npos || u.base.find("Robe") != std::string::npos ||
                                    u.base.find("Jacket") != std::string::npos;
            const bool trinketBase = u.base.find("Shades") != std::string::npos || u.base.find("Tags") != std::string::npos ||
                                     u.base.find("Locket") != std::string::npos || u.base.find("Necklace") != std::string::npos ||
                                     u.base.find("Pip Boy") != std::string::npos || u.base.find("Boots") != std::string::npos ||
                                     u.base.find("Badge") != std::string::npos || u.base.find("Ring") != std::string::npos ||
                                     u.base.find("Watch") != std::string::npos || u.base.find("Gloves") != std::string::npos ||
                                     u.base.find("Talisman") != std::string::npos || u.base.find("Pin") != std::string::npos;
            (trinketBase ? trinkets : armourBase ? armours : weapons)++;
            ++games[u.source];
        }
        std::printf("%d unique weapons, %d unique armours, %d unique accessories from %zu games; %zu affixes; %zu legendary "
                    "effects\n", weapons, armours, trinkets, games.size(), affixList().size(), legendaryList().size());
        CHECK(weapons >= 170 && armours >= 60 && trinkets >= 50 && games.size() >= 6 && affixList().size() >= 200 &&
              legendaryList().size() >= 60);
        for (int k = 0; k < kPropertyCount; ++k) {
            LootItem one;
            one.properties = {{Property(k), 5, 10}};
            CHECK(one.describe().size() == 1);
            CHECK(propertyName(Property(k))[0] != 0);
        }
        std::map<std::string, int> names;
        for (const Affix& a : affixList())
            ++names[std::string(a.prefix ? "p:" : "s:") + a.name + ((a.slots & kArmor) ? "A" : "") + ((a.slots & kWeapon) ? "W" : "")];
        for (auto& [n, count] : names) {
            if (count != 1) std::printf("affix %s %d times\n", n.c_str(), count);
            CHECK(count == 1);
        }
        for (const LegendaryEffect& e : legendaryList()) CHECK(!e.properties.empty());
        std::map<std::string, int> uniques;
        for (const UniqueItem& u : uniqueList()) ++uniques[u.name];
        for (auto& [n, count] : uniques) CHECK(count == 1);
    }

    // ---- Qualities ----
    auto count = [&](int level, int mf) {
        std::map<Quality, int> n;
        for (int k = 0; k < 20000; ++k) ++n[LootTable::rollQuality(level, mf, rng)];
        return n;
    };
    auto low = count(1, 0), mf = count(1, 300), deep = count(30, 0);
    CHECK(low[Quality::Normal] > low[Quality::Magic] && low[Quality::Magic] > low[Quality::Rare] &&
          low[Quality::Rare] > low[Quality::Legendary] && low[Quality::Legendary] > low[Quality::Unique] &&
          low[Quality::Unique] > 0);
    CHECK(mf[Quality::Unique] > low[Quality::Unique] && mf[Quality::Magic] > low[Quality::Magic]);
    CHECK(deep[Quality::Rare] > low[Quality::Rare]);

    // ---- Item level gates affixes and bases ----
    bool sawTop = false, sawPulse = false;
    for (int k = 0; k < 3000; ++k) {
        const LootItem it = table.roll(1, 0, rng, -1, 0, 0);
        sawPulse |= it.pid == 397;
        for (const ItemProperty& p : it.properties) sawTop |= p.property == Property::EnhancedDamage && p.min >= 41;
    }
    CHECK(!sawPulse && !sawTop);
    bool deepTop = false;
    for (int k = 0; k < 3000; ++k)
        for (const ItemProperty& p : table.roll(30, 0, rng, -1, 0, 0).properties)
            deepTop |= p.property == Property::EnhancedDamage && p.min >= 60;
    CHECK(deepTop);

    // ---- Each quality's shape; weapons and armour keep to their own affixes ----
    for (int k = 0; k < 200; ++k) {
        const LootItem m = table.make(pistol, Quality::Magic, 10, rng);
        CHECK(!m.properties.empty() && m.properties.size() <= 4 && m.name.find("10mm Pistol") != std::string::npos);
        const LootItem r = table.make(pistol, Quality::Rare, 20, rng);
        CHECK(r.properties.size() >= 2 && r.name.find("10mm") == std::string::npos);
        const LootItem l = table.make(pistol, Quality::Legendary, 10, rng);
        CHECK(l.name.find("10mm Pistol") != std::string::npos && l.name != "10mm Pistol");
        const LootItem a = table.make(*items.byPid(1), Quality::Rare, 30, rng);
        CHECK(a.armor);
        for (const ItemProperty& p : a.properties)
            CHECK(p.property != Property::LifeLeech && p.property != Property::DeadlyStrike);
        for (const ItemProperty& p : r.properties) CHECK(p.property != Property::EnhancedDefense && p.property != Property::Thorns);
    }
    for (int k = 0; k < 300; ++k) {
        const LootItem l = table.make(knife, Quality::Legendary, 30, rng);
        CHECK(!l.has(Property::TwoShot) && !l.has(Property::Explosive) && !l.has(Property::Range));
    }
    // Armour drops come at the armour share.
    int armourDrops = 0;
    for (int k = 0; k < 2000; ++k) armourDrops += table.roll(10, 0, rng).armor;
    CHECK(armourDrops > 450 && armourDrops < 750);  // 30% by default

    // ---- Accessories: their slots, Magic / Rare / Unique only, jewellery affixes only ----
    {
        std::map<int, int> slots;
        bool runOnBoots = false, runOnHead = false;
        for (int k = 0; k < 4000; ++k) {
            const LootItem a = table.roll(20, 100, rng, -1, 0, 100);
            ++slots[a.slot];
            CHECK(a.quality != Quality::Legendary && a.quality != Quality::Normal && (a.slot & kAccessory));
            for (const ItemProperty& p : a.properties) {
                CHECK(p.property != Property::EnhancedDefense && p.property != Property::Thorns && p.property != Property::OpenWounds);
                if (p.property == Property::FasterRun && a.quality != Quality::Unique) (a.slot == kFeet ? runOnBoots : runOnHead) = true;
            }
        }
        CHECK(slots.size() == 6 && slots.count(kRing) && slots.count(kHand) && runOnBoots && !runOnHead);
        CHECK(table.unique("Blondie's Dog Tags").slot == kNeck && table.unique("Lucky Shades").slot == kHead);
        // On a fighter: attack rating joins the weapon's, life is the wearer's.
        Critter c;
        c.weapon = weaponFrom(pistol);
        c.maxHitPoints = c.hitPoints = 100;
        applyAccessoryLoot(with({{Property::AttackRating, 30, 30}, {Property::Life, 25, 25}, {Property::ResistAll, 10, 10}}), &c);
        CHECK(c.weapon.loot[Property::AttackRating] == 30 && c.maxHitPoints == 125 && c.resistance[0] == 10);
    }

    // ---- Uniques ----
    bool sawThatGun = false;
    for (int k = 0; k < 40000 && !sawThatGun; ++k) {
        const LootItem it = table.roll(8, 500, rng, -1, 0, 0);
        if (it.quality == Quality::Unique && it.name == "That Gun") {
            sawThatGun = true;
            CHECK(it.pid == 241 && it.value(Property::EnhancedDamage) == 50 && it.value(Property::CriticalChance) == 15);
        }
        if (it.quality == Quality::Unique) CHECK(it.name != "Victory Rifle");  // level 20: not yet
    }
    CHECK(sawThatGun);
    CHECK(table.unique("Danse's Power Armor").armor && table.unique("Danse's Power Armor").pid == 3);

    // ---- On the weapon, the wielder and the wearer ----
    {
        const LootItem it = with({{Property::EnhancedDamage, 50, 50}, {Property::AttackSpeed, 25, 25},
                                  {Property::FireDamage, 2, 8}, {Property::Life, 20, 20}, {Property::Strength, 2, 2},
                                  {Property::TwoShot, 75, 75}});
        Weapon w = weaponFrom(pistol);
        const float before = w.secondsPerAttack;
        applyLoot(it, &w);
        CHECK(w.loot[Property::EnhancedDamage] == 50 && w.secondsPerAttack < before &&
              w.loot.hi[size_t(Property::FireDamage)] == 8 && w.loot[Property::TwoShot] == 75 && w.quality == "Magic");
        Critter c;
        c.maxHitPoints = c.hitPoints = 100;
        applyLootToWielder(it, &c);
        CHECK(c.maxHitPoints == 120 && c.special[Stat::Strength] == 7);
        const LootItem armour = with({{Property::EnhancedDefense, 40, 40}, {Property::ResistAll, 10, 10},
                                      {Property::DamageThreshold, 2, 2}, {Property::FasterRun, 20, 20},
                                      {Property::Thorns, 5, 5}},
                                     true);
        Critter wearer;
        const int ac = wearer.armorClass;
        const float pace = wearer.secondsPerHex;
        applyArmorLoot(armour, 15, &wearer);
        CHECK(wearer.armorClass == ac + 6 && wearer.resistance[2] == 10 && wearer.threshold[0] == 2 &&
              wearer.secondsPerHex < pace && wearer.gear[Property::Thorns] == 5);
    }

    // ---- In a fight ----
    {
        const Duel plain = duel(pistol, nullptr, nullptr, 400, 0, CreatureKind::Human);
        const LootItem cruel = with({{Property::EnhancedDamage, 100, 100}});
        const Duel better = duel(pistol, &cruel, nullptr, 400, 0, CreatureKind::Human);
        const LootItem vsRobots = with({{Property::VsRobots, 100, 100}});
        const Duel onRobot = duel(pistol, &vsRobots, nullptr, 400, 0, CreatureKind::Robot);
        const Duel onHuman = duel(pistol, &vsRobots, nullptr, 400, 0, CreatureKind::Human);
        std::printf("dummy down in %.1f s plain, %.1f s with +100%% damage; +100%% vs robots: %.1f s on a robot, %.1f s on a man\n",
                    plain.seconds, better.seconds, onRobot.seconds, onHuman.seconds);
        CHECK(better.seconds < plain.seconds * 0.75f);
        CHECK(onRobot.seconds < onHuman.seconds * 0.75f);
        // EMP harms robots only.
        const LootItem emp = with({{Property::EmpDamage, 40, 40}});
        CHECK(duel(pistol, &emp, nullptr, 400, 0, CreatureKind::Robot).seconds < duel(pistol, &emp, nullptr, 400, 0, CreatureKind::Human).seconds * 0.6f);
        // Crushing blow takes big bites out of a big monster.
        const LootItem crush = with({{Property::CrushingBlow, 50, 50}});
        const Duel crushed = duel(pistol, &crush, nullptr, 2000, 0, CreatureKind::Animal);
        CHECK(logHas(crushed, "a crushing blow") && crushed.seconds < duel(pistol, nullptr, nullptr, 2000, 0, CreatureKind::Animal).seconds * 0.5f);
        // Open wounds bleed; poison and burning keep hurting.
        const LootItem bleed = with({{Property::OpenWounds, 100, 100}, {Property::Incendiary, 30, 30}});
        CHECK(duel(pistol, &bleed, nullptr, 400, 0, CreatureKind::Human).seconds < plain.seconds * 0.85f);
        // Leech and Vampire's heal the wielder.
        const LootItem vamp = with({{Property::Vampires, 3, 3}, {Property::LifeLeech, 5, 5}});
        CHECK(duel(pistol, &vamp, nullptr, 400, 0, CreatureKind::Human).heroLife > 50);
        // Slow, fear and knockback show in the log.
        const LootItem control = with({{Property::Knockback, 100, 100}});
        CHECK(logHas(duel(knife, &control, nullptr, 200, 1, CreatureKind::Human, 100, 9, true), "is knocked back"));
        // Thorns hurt a melee attacker; Life Saving keeps the wearer up once.
        const LootItem thorny = with({{Property::Thorns, 20, 20}}, true);
        CHECK(logHas(duel(pistol, nullptr, &thorny, 400, 5, CreatureKind::Human, 100, 9, true), "from Hero's armour"));
        const LootItem saver = with({{Property::LifeSaving, 50, 50}}, true);
        const Duel saved = duel(pistol, nullptr, &saver, 3000, 30, CreatureKind::Human, 20, 9, true);
        CHECK(logHas(saved, "armour saves a life"));
        // Damage reduced and "less from" a kind make the wearer last longer.
        const LootItem warded = with({{Property::ReduceVsHumans, 50, 50}, {Property::DamageReduced, 5, 5}}, true);
        const Duel bare = duel(knife, nullptr, nullptr, 100000, 20, CreatureKind::Human, 100, 9, true);
        const Duel guarded = duel(knife, nullptr, &warded, 100000, 20, CreatureKind::Human, 100, 9, true);
        std::printf("hero lasts %.1f s bare, %.1f s with 50%% less from humans and 5 damage reduced\n", bare.seconds, guarded.seconds);
        CHECK(guarded.seconds > bare.seconds * 1.5f);
    }
    CHECK(magicFindFromLuck(5) == 0 && magicFindFromLuck(10) == 25 && magicFindFromLuck(2) == 0);

    // ---- How uniques look (itemlook.h) ----
    {
        LootItem plain;
        plain.quality = Quality::Rare;
        plain.name = "Gold Thing";
        CHECK(finishFor(plain) == Finish::None);
        LootItem u;
        u.quality = Quality::Unique;
        u.name = "Golden Gun";
        u.base = "10mm Pistol";
        CHECK(finishFor(u) == Finish::Gold);
        u.name = "Hothead";
        u.properties = {{Property::FireDamage, 10, 20}};
        CHECK(finishFor(u) == Finish::Ember);
        u.properties = {{Property::PlasmaDamage, 5, 15}};
        CHECK(finishFor(u) == Finish::Toxic);
        u.properties.clear();
        const Finish once = finishFor(u);
        CHECK(once != Finish::None && finishFor(u) == once);  // fixed for its name
        u.base = "Blondie's Dog Tags";  // its own picture
        CHECK(finishFor(u) == Finish::None);
        // A made-up palette: greys, a red ramp and animated colours at the end.
        std::array<Rgb, 256> pal{};
        for (int i = 0; i < 256; ++i)
            pal[size_t(i)] = i < 128 ? Rgb{uint8_t(i * 2), uint8_t(i * 2), uint8_t(i * 2)} : Rgb{uint8_t(i), uint8_t(i / 3), 0};
        for (int f = 0; f < int(Finish::Count); ++f) {
            const auto remap = finishRemap(Finish(f), pal);
            CHECK(remap[0] == 0);
            for (int i = 229; i <= 254; ++i) CHECK(remap[size_t(i)] == i);
            for (int i = 1; i < 256; ++i)
                if (i < 229 || i > 254) CHECK(remap[size_t(i)] != 0 && (remap[size_t(i)] < 229 || remap[size_t(i)] > 254));
        }
        const auto none = finishRemap(Finish::None, pal);
        for (int i = 0; i < 256; ++i) CHECK(none[size_t(i)] == i);
        // Ember turns a grey toward the reds.
        CHECK(finishRemap(Finish::Ember, pal)[100] >= 128);
        // A finish that barely shows on the art gives way to one that does.
        FrmFrame darkArt;
        darkArt.width = 2, darkArt.height = 1;
        darkArt.pixels = {10, 0};  // a dark grey, which gunmetal leaves as it is in this palette
        CHECK(visibleFinish(Finish::Gunmetal, darkArt, pal) == Finish::Chrome);
        CHECK(visibleFinish(Finish::Gold, darkArt, pal) == Finish::Gold);
        CHECK(visibleFinish(Finish::None, darkArt, pal) == Finish::None);
        // A Tactics picture into Fallout art (itemart.h): a 200x100 half-transparent-edged white bar on nothing comes
        // out at most 90x60, aspect kept, opaque where covered, never transparent-index nor animated inside.
        RgbaImage bar;
        bar.width = 200, bar.height = 100;
        bar.pixels.assign(size_t(bar.width) * bar.height, Rgba{});
        for (int y = 20; y < 80; ++y)
            for (int x = 10; x < 190; ++x) bar.pixels[size_t(y) * 200 + x] = Rgba{250, 250, 250, uint8_t(y == 20 ? 100 : 255)};
        const FrmFrame art = toFalloutArt(bar, pal, 90, 60);
        CHECK(art.width == 90 && art.height == 30);
        int filled = 0;
        for (uint8_t i : art.pixels) {
            CHECK(i < 229 || i > 254);
            filled += i != 0;
        }
        CHECK(filled >= 90 * 29);
        CHECK(toFalloutArt(RgbaImage{}, pal, 90, 60).width == 0);
    }
    if (failures) return 1;
    std::printf("loot: ok\n");
    return 0;
}
