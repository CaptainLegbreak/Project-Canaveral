// Checks SPECIAL, derived statistics, skills, tags, skill costs and levels against Fallout 2's numbers.
#include "../src/stats.h"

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
    // An all-fives character.
    Special s;
    CHECK(s.valid() && s.total() == 35);
    Derived d = derive(s);
    CHECK(d.hitPoints == 30 && d.actionPoints == 7 && d.armorClass == 5 && d.carryWeight == 150);
    CHECK(d.meleeDamage == 1 && d.poisonResist == 25 && d.radiationResist == 10 && d.sequence == 10);
    CHECK(d.healingRate == 1 && d.criticalChance == 5);
    CHECK(baseSkill(Skill::SmallGuns, s) == 25 && baseSkill(Skill::Unarmed, s) == 50 && baseSkill(Skill::Melee, s) == 40);
    CHECK(baseSkill(Skill::Sneak, s) == 20 && baseSkill(Skill::Speech, s) == 25 && baseSkill(Skill::Outdoorsman, s) == 20);

    // A strong, tough brawler.
    Special b;
    b[Stat::Strength] = 9;
    b[Stat::Endurance] = 8;
    b[Stat::Agility] = 6;
    b[Stat::Intelligence] = 3;
    d = derive(b);
    CHECK(d.hitPoints == 15 + 9 + 16 && d.actionPoints == 8 && d.meleeDamage == 4 && d.healingRate == 2);
    CHECK(hitPointsPerLevel(b) == 6 && skillPointsPerLevel(b) == 11);
    b[Stat::Luck] = 0;
    CHECK(!b.valid());

    // Tags and spending: 1 point a step to 100, then dearer; tagged skills move two per step.
    Skills k(s);
    k.setTag(Skill::SmallGuns, true);
    CHECK(k.tagCount() == 1 && k.value(Skill::SmallGuns) == 45);
    int points = 10;
    for (int i = 0; i < 10; ++i) CHECK(k.raise(Skill::SmallGuns, &points));
    CHECK(points == 0 && k.value(Skill::SmallGuns) == 65);
    CHECK(!k.raise(Skill::SmallGuns, &points));
    points = 1000;
    while (k.value(Skill::Sneak) < 100) k.raise(Skill::Sneak, &points);
    CHECK(k.value(Skill::Sneak) == 100 && points == 920);
    CHECK(k.costToRaise(Skill::Sneak) == 1);
    k.raise(Skill::Sneak, &points);
    CHECK(k.costToRaise(Skill::Sneak) == 2);
    points = 5000;
    while (k.raise(Skill::Sneak, &points)) {
    }
    CHECK(k.value(Skill::Sneak) == kSkillMax);

    // Levels.
    CHECK(experienceForLevel(1) == 0 && experienceForLevel(2) == 1000 && experienceForLevel(3) == 3000);
    CHECK(experienceForLevel(10) == 45000);
    CHECK(levelForExperience(0) == 1 && levelForExperience(2999) == 2 && levelForExperience(3000) == 3);

    // Progress: 3000 XP is level 3 with a perk; skill and hit points per level from SPECIAL.
    Progress pr;
    CHECK(pr.addExperience(999, s) == 0 && pr.level == 1);
    CHECK(pr.addExperience(2001, s) == 2 && pr.level == 3);
    CHECK(pr.skillPoints == 2 * 15 && pr.hitPointsGained == 2 * 4 && pr.perksAvailable == 1);
    CHECK(pr.addExperience(3000, s, 4) == 1 && pr.level == 4 && pr.perksAvailable == 2);  // Skilled: every fourth

    if (failures) return 1;
    std::printf("stats: ok\n");
    return 0;
}
