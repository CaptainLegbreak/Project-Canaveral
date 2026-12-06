// Checks the chance to hit (range, armour, aiming, darkness, Strength, blockers, caps), damage against threshold and
// resistance, criticals, staggering, and that rolls stay in bounds.
#include "../src/combat.h"
#include "../src/lighting.h"

#include <algorithm>
#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c);     \
            ++failures;                                             \
        }                                                           \
    } while (0)

int main() {
    AttackInput a;
    a.skill = 75;
    a.perception = 6;  // covers 8 hexes
    a.distance = 8;
    a.targetArmorClass = 15;
    CHECK(chanceToHit(a) == 60);
    a.distance = 13;
    CHECK(chanceToHit(a) == 40);
    a.longRange = true;  // covers 16
    CHECK(chanceToHit(a) == 60);
    a.aim = BodyPart::Eyes;
    CHECK(chanceToHit(a) == 5);  // floor
    a.aim = BodyPart::LeftLeg;
    CHECK(chanceToHit(a) == 40);
    a.aim = BodyPart::Uncalled;
    a.blockersInLine = 1;
    a.strengthShortfall = 1;
    CHECK(chanceToHit(a) == 30);
    a.blockersInLine = a.strengthShortfall = 0;
    a.light = kLightMin;  // night
    CHECK(chanceToHit(a) == 20);
    a.light = kLightMax;
    a.skill = 200;
    CHECK(chanceToHit(a) == 95);  // cap
    // Melee ignores range.
    AttackInput m;
    m.ranged = false;
    m.skill = 60;
    m.distance = 1;
    m.targetArmorClass = 5;
    CHECK(chanceToHit(m) == 55);

    // 10mm pistol (5-12) against leather armour (threshold 2, resistance 25%).
    DamageInput d;
    d.minDamage = 5;
    d.maxDamage = 12;
    d.threshold = 2;
    d.resistance = 25;
    CHECK(damageFromRoll(d, 10) == 6);   // (10 - 2) * 0.75
    CHECK(damageFromRoll(d, 2) == 0);    // soaked
    d.criticalMultiplier = 4;
    CHECK(damageFromRoll(d, 10) == 13);  // (20 - 2) * 0.75
    d.criticalMultiplier = 2;
    d.ammoMultiplier = 1;
    d.ammoDivisor = 2;                   // armour-piercing (10mm AP: x1/2, resistance -25): halved, armour counts less
    d.ammoResistanceModifier = -25;
    CHECK(damageFromRoll(d, 10) == 3);   // 10 / 2 - 2, no resistance
    d = DamageInput{};
    d.threshold = 10;
    d.resistance = 50;
    d.bypassArmor = true;                // threshold 2, resistance 10
    CHECK(damageFromRoll(d, 12) == 9);
    d.resistance = 95;                   // resistance caps at 90 (100 and over is a monster's immunity, below)
    d.bypassArmor = false;
    CHECK(damageFromRoll(d, 110) == 10);

    CHECK(criticalChance(5, BodyPart::Eyes) == 35 && criticalChance(5, BodyPart::Uncalled) == 5);
    CHECK(criticalChance(90, BodyPart::Eyes) == 95);

    CombatTuning t;
    CHECK(staggers(t, 6, 50) && !staggers(t, 5, 50));

    std::mt19937 rng(1234);
    DamageInput r;
    r.minDamage = 5;
    r.maxDamage = 12;
    int lo = 100, hi = -1, hits = 0;
    for (int i = 0; i < 10000; ++i) {
        const int v = rollDamage(r, rng);
        lo = std::min(lo, v);
        hi = std::max(hi, v);
        hits += rollPercent(60, rng);
    }
    CHECK(lo == 5 && hi == 12);
    CHECK(hits > 5800 && hits < 6200);

    // Diablo II's monsters: 100% resistance is immunity; a weakness adds damage (up to double).
    {
        DamageInput d;
        d.resistance = 100;
        CHECK(damageFromRoll(d, 20) == 0);
        d.resistance = -50;
        const int weak = damageFromRoll(d, 20);
        d.resistance = 0;
        const int plain = damageFromRoll(d, 20);
        CHECK(weak > plain && weak <= plain * 2);
    }

    if (failures) return 1;
    std::printf("combat: ok\n");
    return 0;
}
