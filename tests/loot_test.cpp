// Diablo II style weapon drops: qualities, affixes by item level, legendary effects, uniques, and what they do in a
// fight.
#include "../src/balance.h"
#include "../src/loadout.h"
#include "../src/loot.h"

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

int main() {
    ItemProto rock = gun(19, "Rock", 1, 4, 10);
    rock.weapon.ammoCapacity = 0;  // thrown: never a drop
    ItemProto robot = gun(290, "Robo Melee Weapon 1", 5, 10, 1);
    robot.extendedFlags = 0x08000000u;  // hidden
    const ItemLibrary items = ItemLibrary::fromList({gun(4, "Knife", 1, 6, 1), gun(8, "10mm Pistol", 5, 12, 25),
                                                     gun(10, "Hunting Rifle", 8, 20, 40), gun(241, ".223 Pistol", 20, 30, 30),
                                                     gun(397, "YK42B Pulse Rifle", 54, 78, 30), rock, robot});
    LootTable table;
    table.load(items);
    CHECK(table.baseCount() == 5);
    std::mt19937 rng(42);

    // Qualities: mostly normal and magic; rares, legendaries and uniques rarer; magic find and depth help.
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

    // Item level gates affixes and bases: a level-1 drop is never a pulse rifle and never "Masterwork".
    bool sawMasterwork = false, sawPulse = false;
    for (int k = 0; k < 3000; ++k) {
        const LootItem it = table.roll(1, 0, rng);
        sawPulse |= it.pid == 397;
        for (const ItemProperty& p : it.properties) sawMasterwork |= p.property == Property::EnhancedDamage && p.min >= 60;
    }
    CHECK(!sawPulse && !sawMasterwork);
    bool deepMasterwork = false;
    for (int k = 0; k < 3000; ++k)
        for (const ItemProperty& p : table.roll(25, 0, rng).properties)
            deepMasterwork |= p.property == Property::EnhancedDamage && p.min >= 60;
    CHECK(deepMasterwork);

    // Each quality's shape.
    const ItemProto& pistol = *items.byPid(8);
    for (int k = 0; k < 200; ++k) {
        const LootItem m = table.make(pistol, Quality::Magic, 10, rng);
        CHECK(!m.properties.empty() && m.properties.size() <= 2 && m.name.find("10mm Pistol") != std::string::npos);
        const LootItem r = table.make(pistol, Quality::Rare, 10, rng);
        CHECK(r.properties.size() >= 2 && r.properties.size() <= 6 && r.name.find("10mm") == std::string::npos);
        const LootItem l = table.make(pistol, Quality::Legendary, 10, rng);
        CHECK(int(l.properties[0].property) >= int(Property::TwoShot) && l.name.find("10mm Pistol") != std::string::npos);
        // No two affixes of one kind (one damage prefix, one life suffix).
        std::map<Property, int> kinds;
        for (const ItemProperty& p : r.properties) ++kinds[p.property];
        for (auto& [kind, n] : kinds) CHECK(n == 1);
    }
    // Melee weapons never get ranged-only effects.
    for (int k = 0; k < 300; ++k) {
        const LootItem l = table.make(*items.byPid(4), Quality::Legendary, 30, rng);
        CHECK(!l.has(Property::TwoShot) && !l.has(Property::Explosive) && !l.has(Property::Range));
    }
    // Uniques: on their own base, with their fixed powers, only from their level.
    bool sawThatGun = false;
    for (int k = 0; k < 20000 && !sawThatGun; ++k) {
        const LootItem it = table.roll(8, 500, rng);
        if (it.quality == Quality::Unique && it.name == "That Gun") {
            sawThatGun = true;
            CHECK(it.pid == 241 && it.value(Property::EnhancedDamage) == 50 && it.value(Property::CriticalChance) == 15);
        }
        if (it.quality == Quality::Unique) CHECK(it.name != "Victory Rifle");  // level 20: not yet
    }
    CHECK(sawThatGun);
    CHECK(uniqueWeapons().size() >= 20);

    // In a fight: the weapon's numbers and its wielder's.
    {
        LootItem it;
        it.quality = Quality::Rare;
        it.name = "Rust Spitter";
        it.properties = {{Property::EnhancedDamage, 50, 50}, {Property::AttackSpeed, 25, 25}, {Property::FireDamage, 2, 8},
                         {Property::Life, 20, 20}, {Property::Strength, 2, 2}, {Property::TwoShot, 75, 75}};
        Weapon w = weaponFrom(pistol);
        const float before = w.secondsPerAttack;
        applyLoot(it, &w);
        CHECK(w.enhancedDamage == 50 && w.secondsPerAttack < before && w.energyType == DamageType::Fire &&
              w.energyMax == 8 && w.legendary == int(Property::TwoShot) && w.quality == "Rare" && w.name == "Rust Spitter");
        Critter c;
        c.maxHitPoints = c.hitPoints = 100;
        applyLootToWielder(it, &c);
        CHECK(c.maxHitPoints == 120 && c.special[Stat::Strength] == 7);
    }
    // A Masterwork pistol kills a dummy faster than a plain one; Vampire's heals its wielder.
    {
        LevelElevation le;
        le.present = true;
        HexGrid g;
        le.block.assign(size_t(g.tileCount()), 0);
        auto duel = [&](const LootItem* it, int* healed) {
            Factions f = Factions::canaveralDefaults();
            Skirmish s(le, f, 9);
            Critter a;
            a.name = "Hero";
            a.character = true;
            a.level = 10;
            a.faction = f.find("Player");
            a.tile = g.tileOf({50, 50});
            a.weapon = weaponFrom(pistol);
            if (it) applyLoot(*it, &a.weapon);
            a.training[size_t(Skill::SmallGuns)] = 80;
            a.maxHitPoints = 100;
            a.hitPoints = 50;
            a.packet.fleeAtHealthPercent = 0;
            a.packet.stimpakAtHealthPercent = 0;
            Critter b;
            b.name = "Dummy";
            b.faction = f.find("Raiders");
            b.tile = g.tileOf({50, 54});
            b.maxHitPoints = b.hitPoints = 400;
            b.weapon.range = 0;
            b.packet.fleeAtHealthPercent = 0;
            s.add(a);
            s.add(b);
            float t = 0;
            while (s.critters()[1].alive() && t < 120) {
                s.step();
                t += Skirmish::kTick;
            }
            if (healed) *healed = s.critters()[0].hitPoints - 50;
            return t;
        };
        LootItem master;
        master.quality = Quality::Magic;
        master.name = "Masterwork 10mm Pistol";
        master.properties = {{Property::EnhancedDamage, 80, 80}};
        LootItem vamp;
        vamp.quality = Quality::Legendary;
        vamp.name = "Vampire's 10mm Pistol";
        vamp.properties = {{Property::Vampires, 3, 3}};
        const float plain = duel(nullptr, nullptr), better = duel(&master, nullptr);
        int healed = 0;
        duel(&vamp, &healed);
        std::printf("dummy killed in %.1f s plain, %.1f s with +80%% damage; Vampire's healed %d\n", plain, better, healed);
        CHECK(better < plain * 0.8f);
        CHECK(healed > 0);
    }
    // Luck as magic find.
    CHECK(magicFindFromLuck(5) == 0 && magicFindFromLuck(10) == 25 && magicFindFromLuck(2) == 0);
    if (failures) return 1;
    std::printf("loot: ok\n");
    return 0;
}
