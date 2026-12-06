// Elite monsters: champions, unique bosses and legendary enemies, and what their modifiers do in a fight.
#include "../src/elites.h"
#include "../src/loot.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(x)                                                              \
    do {                                                                      \
        if (!(x)) {                                                           \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #x); \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

static Critter raider(const char* name, int tile, int faction) {
    Critter c;
    c.name = name;
    c.tile = tile;
    c.faction = faction;
    c.maxHitPoints = c.hitPoints = 40;
    c.level = 4;
    c.experience = 80;
    c.weapon = {"10mm pistol", 5, 12, 12, true, 1.2f, Skill::SmallGuns};
    c.training[size_t(Skill::SmallGuns)] = 60;
    c.packet.fleeAtHealthPercent = 0;
    c.packet.fleesWhenOutmatched = false;
    return c;
}

static bool logHas(const Skirmish& s, const char* text) {
    for (const auto& e : s.log())
        if (e.text.find(text) != std::string::npos) return true;
    return false;
}

int main() {
    std::mt19937 rng(4);
    HexGrid g;
    LevelElevation le;
    le.present = true;
    le.block.assign(size_t(g.tileCount()), 0);
    Factions f = Factions::canaveralDefaults();
    const int raiders = f.find("Raiders"), player = f.find("Player");

    // Ranks: life, level, experience, names.
    {
        Critter c = raider("Raider", 0, raiders);
        makeElite(c, EliteRank::Champion, {EliteMod::ExtraStrong, EliteMod::StoneSkin}, rng);
        CHECK(c.maxHitPoints == 120 && c.hitPoints == 120 && c.level == 6 && c.experience == 240 && c.elite == 1);
        CHECK(c.weapon.loot[Property::EnhancedDamage] == 100 && c.armorClass == 25 && c.resistance[0] == 25);
        Critter u = raider("Raider", 0, raiders);
        makeElite(u, EliteRank::Unique, rollEliteMods(3, true, rng), rng);
        CHECK(u.maxHitPoints == 160 && u.level == 7 && u.name != "Raider" && u.name.find(' ') != std::string::npos);
        Critter l = raider("Raider", 0, raiders);
        makeElite(l, EliteRank::Legendary, {}, rng);
        CHECK(l.name == "Legendary Raider" && l.canMutate);
        // Multiple Shots only on a ranged attacker; no repeats.
        for (int k = 0; k < 200; ++k) {
            const auto m = rollEliteMods(3, false, rng);
            CHECK(m.size() == 3 && m[0] != m[1] && m[1] != m[2] && m[0] != m[2]);
            for (EliteMod x : m) CHECK(x != EliteMod::MultipleShots);
        }
    }
    // Glowing: standing next to it hurts, with nobody attacking.
    {
        Skirmish s(le, f, 3);
        Critter glow = raider("Glowing One", g.tileOf({50, 50}), raiders);
        glow.weapon.range = 0;
        glow.weapon.maxDamage = glow.weapon.minDamage = 0;
        makeElite(glow, EliteRank::Champion, {EliteMod::Glowing}, rng);
        Critter hero = raider("Hero", g.tileOf({50, 51}), player);
        hero.character = true;
        hero.weapon.range = 0;
        hero.maxHitPoints = hero.hitPoints = 200;
        s.add(glow);
        s.add(hero);
        for (int t = 0; t < 25 * 5; ++t) s.step();
        CHECK(s.critters()[1].hitPoints < 200 && s.critters()[1].hitPoints > 150);
    }
    // A legendary enemy mutates once (heals to full), then can die; a fire-enchanted one bursts when it dies.
    {
        Skirmish s(le, f, 5);
        Critter leg = raider("Raider", g.tileOf({50, 50}), raiders);
        leg.weapon.range = 0;
        makeElite(leg, EliteRank::Legendary, {EliteMod::FireEnchanted}, rng);
        Critter hero = raider("Hero", g.tileOf({50, 51}), player);
        hero.character = true;
        hero.level = 20;
        hero.maxHitPoints = hero.hitPoints = 5000;
        hero.weapon.minDamage = 20;
        hero.weapon.maxDamage = 30;
        s.add(leg);
        s.add(hero);
        s.run(120.0f);
        CHECK(logHas(s, "mutates!") && !s.critters()[0].alive());
        CHECK(logHas(s, "bursts into flame"));
        int mutations = 0;
        for (const auto& e : s.log()) mutations += e.text.find("mutates!") != std::string::npos;
        CHECK(mutations == 1);
    }
    // Resistances: enchanted elites resist their element, Shielded resists energy, and from level 20 an elite is
    // immune to one kind of damage.
    {
        std::mt19937 r2(5);
        Critter fe;
        fe.level = 5;
        makeElite(fe, EliteRank::Champion, {EliteMod::FireEnchanted, EliteMod::LightningEnchanted, EliteMod::Shielded}, r2);
        CHECK(fe.resistance[size_t(DamageType::Fire)] >= 75 && fe.resistance[size_t(DamageType::Electrical)] >= 75);
        CHECK(fe.resistance[size_t(DamageType::Laser)] >= 40 && fe.immunity == -1);
        Critter hell;
        hell.level = 22;
        makeElite(hell, EliteRank::Champion, {}, r2);
        CHECK(hell.immunity >= 0 && hell.resistance[size_t(hell.immunity)] == 100);
    }
    // A unique's minions share its enchantment, not its life or level.
    {
        std::mt19937 r3(2);
        Critter m;
        m.name = "Raider";
        m.level = 4;
        m.maxHitPoints = m.hitPoints = 30;
        const EliteMod got = makeMinion(m, "Rotgut", {EliteMod::StoneSkin, EliteMod::FireEnchanted}, r3);
        CHECK(got == EliteMod::FireEnchanted && m.weapon.loot.has(Property::FireDamage) && m.maxHitPoints == 30 && m.level == 4);
        CHECK(m.elite == 0 && m.name == "Rotgut's Raider" && m.resistance[size_t(DamageType::Fire)] >= 75);
    }
    // Super uniques: Fallout 2's named fights with fixed modifiers and names.
    {
        std::mt19937 r4(3);
        CHECK(superUniqueFor("Metzger") && !superUniqueFor("Raider") && superUniqueList().size() >= 15);
        Critter metz;
        metz.name = "Metzger";
        metz.maxHitPoints = metz.hitPoints = 50;
        makeSuperUnique(metz, *superUniqueFor("Metzger"), r4);
        CHECK(metz.name == "Metzger the Slaver" && metz.elite == int(EliteRank::Unique) && metz.maxHitPoints == 200);
        CHECK(metz.weapon.loot.has(Property::Slow));  // Cursed
    }
    // The Uber tier: Frank Horrigan.
    {
        std::mt19937 r5(4);
        Critter frank;
        frank.name = "Frank Horrigan";
        frank.level = 20;
        frank.maxHitPoints = frank.hitPoints = 300;
        const SuperUnique* su = superUniqueFor("Frank Horrigan");
        CHECK(su && su->rank == EliteRank::Uber);
        if (su) makeSuperUnique(frank, *su, r5);
        CHECK(frank.elite == int(EliteRank::Uber) && frank.level >= 99 && frank.maxHitPoints == 3000);
        CHECK(frank.resistance[size_t(DamageType::Normal)] >= 50 && frank.packet.fleeAtHealthPercent == 0);
        CHECK(eliteDrops(EliteRank::Uber).dropPercent > eliteDrops(EliteRank::Unique).dropPercent);
    }
    // Drops: elites drop more and better.
    CHECK(eliteDrops(EliteRank::Normal).dropPercent < eliteDrops(EliteRank::Champion).dropPercent &&
          eliteDrops(EliteRank::Unique).dropPercent >= 200 && eliteDrops(EliteRank::Legendary).minimumQuality == int(Quality::Legendary));
    if (failures) return 1;
    std::printf("elites: ok\n");
    return 0;
}
