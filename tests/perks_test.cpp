// Checks perk requirements and ranks, and what traits and perks change.
#include "../src/lighting.h"
#include "../src/perks.h"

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
    Special s;
    s[Stat::Perception] = 7;
    s[Stat::Agility] = 7;
    s[Stat::Intelligence] = 6;
    Skills k(s);
    PerkRanks pr;
    CHECK(!canTakePerk(Perk::BonusRateOfFire, pr, 12, s, k));  // level 15
    CHECK(canTakePerk(Perk::BonusRateOfFire, pr, 15, s, k));
    CHECK(canTakePerk(Perk::NightVision, pr, 3, s, k));
    pr.add(Perk::NightVision);
    pr.add(Perk::NightVision);
    CHECK(!canTakePerk(Perk::NightVision, pr, 30, s, k));  // two ranks at most
    CHECK(!canTakePerk(Perk::SilentRunning, pr, 6, s, k));  // Sneak 26 < 50
    int pts = 100;
    for (int i = 0; i < 30; ++i) k.raise(Skill::Sneak, &pts);
    CHECK(canTakePerk(Perk::SilentRunning, pr, 6, s, k));

    pr.add(Perk::Toughness);
    pr.add(Perk::BonusRateOfFire);
    pr.add(Perk::BetterCriticals);
    Modifiers m = modifiersFor({Trait::Finesse, Trait::Skilled}, pr);
    CHECK(m.ambientLight == 2 * (kLightMax / 5));
    CHECK(m.resistance[0] == 10 && m.rangedAttackSeconds == -0.25f && m.criticalMultiplierHalves == 1);
    CHECK(m.criticalChance == 10 && m.damagePercent == 70 && m.perkEvery == 4 && m.skillPointsPerLevel == 5);
    // Only two traits count.
    Modifiers g = modifiersFor({Trait::Gifted, Trait::Bruiser, Trait::SmallFrame}, PerkRanks{});
    CHECK(g.special[0] == 3 && g.special[5] == 1 && g.actionPoints == -2 && g.allSkills == -10);
    CHECK(std::string(perkName(Perk::Sniper)) == "Sniper" && std::string(traitName(Trait::Gifted)) == "Gifted");

    if (failures) return 1;
    std::printf("perks: ok\n");
    return 0;
}
