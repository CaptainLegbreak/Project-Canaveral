// Fallout's NPCs as Diablo II monsters (monsters.h): kinds from prototypes, stats by level, nothing carried.
#include "../src/balance.h"
#include "../src/monsters.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #c); \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

static CritterProto proto(const char* name, int killType, int body, int xp) {
    CritterProto p;
    p.name = name;
    p.killType = killType;
    p.bodyType = body;
    p.experience = xp;
    p.special = {5, 5, 5, 5, 5, 5, 5};
    p.maxHitPoints = 999;  // the prototype's own numbers don't count any more
    return p;
}

int main() {
    const CritterProto raider = proto("Raider", 0, 0, 100), mutant = proto("Super Mutant", 3, 0, 400),
                       robot = proto("Robobrain", 10, 2, 500), dog = proto("Wild Dog", 11, 1, 25),
                       scorpion = proto("Radscorpion", 6, 1, 110), ghoul = proto("Ghoul", 4, 0, 100);
    CHECK(monsterClassFor(raider, 7) == MonsterClass::Gunner);
    CHECK(monsterClassFor(raider, 1) == MonsterClass::Brawler && monsterClassFor(raider) == MonsterClass::Brawler);
    CHECK(monsterClassFor(mutant) == MonsterClass::Mutant && monsterClassFor(robot) == MonsterClass::Robot);
    CHECK(monsterClassFor(dog) == MonsterClass::Beast && monsterClassFor(scorpion) == MonsterClass::Insect);
    CHECK(monsterClassFor(ghoul) == MonsterClass::Ghoul);

    std::mt19937 rng(3);
    const Critter g = makeMonster(raider, MonsterClass::Gunner, rng);
    CHECK(g.weapon.ranged && g.weapon.range == 8 && g.weaponArt == 7 && g.inventory.empty());
    CHECK(g.maxHitPoints < 200);  // its kind's life, not the prototype's 999
    const Critter b = makeMonster(raider, MonsterClass::Brawler, rng);
    CHECK(!b.weapon.ranged && b.inventory.empty() && b.stimpaks == 0 && b.grenades == 0);
    // Higher levels: more life and damage, better defense (Diablo II's monster levels).
    const Critter low = makeMonster(proto("Raider", 0, 0, 20), MonsterClass::Gunner, rng);
    const Critter high = makeMonster(proto("Raider", 0, 0, 5000), MonsterClass::Gunner, rng);
    CHECK(high.level > low.level && high.maxHitPoints > low.maxHitPoints * 2);
    CHECK(high.weapon.maxDamage > low.weapon.maxDamage && high.armorClass > low.armorClass);
    // Resistances by kind: a robot laughs at fire and lasers but shorts out to EMP; a ghoul won't be poisoned.
    const Critter r = makeMonster(robot, MonsterClass::Robot, rng);
    CHECK(r.resistance[size_t(DamageType::Fire)] >= 50 && r.resistance[size_t(DamageType::Emp)] < 0);
    CHECK(r.weapon.damageType == DamageType::Laser);
    const Critter gh = makeMonster(ghoul, MonsterClass::Ghoul, rng);
    CHECK(gh.gear[Property::PoisonResist] == 100 && gh.resistance[size_t(DamageType::Fire)] < 0);
    CHECK(makeMonster(proto("Spore Plant", 14, 1, 10), MonsterClass::Plant, rng).secondsPerHex > 10);
    CHECK(makeMonster(scorpion, MonsterClass::Insect, rng).weapon.loot.has(Property::PoisonDamage));
    CHECK(!g.weapon.loot.has(Property::PoisonDamage));
    CHECK(makeMonster(dog, MonsterClass::Beast, rng).weapon.loot.has(Property::OpenWounds));
    CHECK(makeMonster(mutant, MonsterClass::Mutant, rng).weapon.loot.has(Property::TwoShot));
    CHECK(makeMonster(proto("Deathclaw", 13, 1, 1000), MonsterClass::Deathclaw, rng).weapon.loot.has(Property::Knockback));
    // Area level: a rat in a level-20 area is a level-20 rat.
    const Critter rat = makeMonster(proto("Rat", 7, 1, 5), MonsterClass::Beast, rng, 20);
    CHECK(rat.level == 20 && rat.maxHitPoints > 30 && rat.experience > 5);
    // Diablo II's spread of area levels from Fallout 2's narrow one: the start low, the end near 40, rising.
    CHECK(stretchAreaLevel(3.0) == 1 && stretchAreaLevel(10.0) == 40 && stretchAreaLevel(12.0) == 40);
    CHECK(stretchAreaLevel(5.0) < stretchAreaLevel(7.0) && stretchAreaLevel(7.0) < stretchAreaLevel(9.0));
    CHECK(stretchAreaLevel(5.0) <= 10);
    // Diablo II's experience by level difference.
    CHECK(experienceFactor(10, 10) == 1.0f && experienceFactor(10, 15) == 1.0f && experienceFactor(10, 5) == 1.0f);
    CHECK(experienceFactor(10, 3) < 1.0f && experienceFactor(30, 1) == 0.05f && experienceFactor(5, 25) == 0.25f);
    if (failures) return 1;
    std::printf("monsters: ok\n");
    return 0;
}
