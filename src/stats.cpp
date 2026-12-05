#include "stats.h"

#include <algorithm>

namespace canaveral {

const char* statName(Stat s) {
    static const char* const names[] = {"Strength", "Perception", "Endurance", "Charisma",
                                        "Intelligence", "Agility", "Luck"};
    return int(s) >= 0 && int(s) < kStatCount ? names[int(s)] : "?";
}

const char* skillName(Skill s) {
    static const char* const names[] = {"Small Guns", "Big Guns", "Energy Weapons", "Unarmed",  "Melee Weapons",
                                        "Throwing",   "First Aid", "Doctor",        "Sneak",    "Lockpick",
                                        "Steal",      "Traps",     "Science",       "Repair",   "Speech",
                                        "Barter",     "Gambling",  "Outdoorsman"};
    return int(s) >= 0 && int(s) < kSkillCount ? names[int(s)] : "?";
}

int Special::total() const {
    int t = 0;
    for (int v : values) t += v;
    return t;
}

bool Special::valid() const {
    for (int v : values)
        if (v < kStatMin || v > kStatMax) return false;
    return true;
}

Derived derive(const Special& s) {
    using S = Stat;
    Derived d;
    d.hitPoints = 15 + s[S::Strength] + 2 * s[S::Endurance];
    d.actionPoints = 5 + s[S::Agility] / 2;
    d.armorClass = s[S::Agility];
    d.carryWeight = 25 + 25 * s[S::Strength];
    d.meleeDamage = std::max(1, s[S::Strength] - 5);
    d.poisonResist = 5 * s[S::Endurance];
    d.radiationResist = 2 * s[S::Endurance];
    d.sequence = 2 * s[S::Perception];
    d.healingRate = std::max(1, s[S::Endurance] / 3);
    d.criticalChance = s[S::Luck];
    return d;
}

int baseSkill(Skill skill, const Special& s) {
    using S = Stat;
    const int st = s[S::Strength], pe = s[S::Perception], en = s[S::Endurance], ch = s[S::Charisma],
              in = s[S::Intelligence], ag = s[S::Agility], lk = s[S::Luck];
    switch (skill) {
        case Skill::SmallGuns: return 5 + 4 * ag;
        case Skill::BigGuns: return 2 * ag;
        case Skill::EnergyWeapons: return 2 * ag;
        case Skill::Unarmed: return 30 + 2 * (ag + st);
        case Skill::Melee: return 20 + 2 * (ag + st);
        case Skill::Throwing: return 4 * ag;
        case Skill::FirstAid: return 2 * (pe + in);
        case Skill::Doctor: return 5 + pe + in;
        case Skill::Sneak: return 5 + 3 * ag;
        case Skill::Lockpick: return 10 + pe + ag;
        case Skill::Steal: return 3 * ag;
        case Skill::Traps: return 10 + pe + ag;
        case Skill::Science: return 4 * in;
        case Skill::Repair: return 3 * in;
        case Skill::Speech: return 5 * ch;
        case Skill::Barter: return 4 * ch;
        case Skill::Gambling: return 5 * lk;
        case Skill::Outdoorsman: return 2 * (en + in);
        case Skill::Count: break;
    }
    return 0;
}

int hitPointsPerLevel(const Special& s) { return 2 + s[Stat::Endurance] / 2; }
int skillPointsPerLevel(const Special& s) { return 5 + 2 * s[Stat::Intelligence]; }

int experienceForLevel(int level) {
    if (level <= 1) return 0;
    return 1000 * level * (level - 1) / 2;
}

int levelForExperience(int experience) {
    int level = 1;
    while (experienceForLevel(level + 1) <= experience) ++level;
    return level;
}

int Progress::addExperience(int xp, const Special& s, int perkEvery) {
    experience += std::max(0, xp);
    int gained = 0;
    while (experience >= experienceForLevel(level + 1)) {
        ++level;
        ++gained;
        skillPoints += skillPointsPerLevel(s);
        hitPointsGained += hitPointsPerLevel(s);
        if (perkEvery > 0 && level % perkEvery == 0) ++perksAvailable;
    }
    return gained;
}

int Skills::tagCount() const {
    int n = 0;
    for (bool t : tags_) n += t;
    return n;
}

int Skills::value(Skill skill) const {
    const int i = int(skill);
    const int v = baseSkill(skill, special_) + (tags_[i] ? kTagBonus + 2 * spent_[i] : spent_[i]);
    return std::min(v, kSkillMax);
}

int Skills::costToRaise(Skill skill) const {
    const int v = value(skill);
    if (v <= 100) return 1;
    if (v <= 125) return 2;
    if (v <= 150) return 3;
    if (v <= 175) return 4;
    if (v <= 200) return 5;
    return 6;
}

bool Skills::raise(Skill skill, int* points) {
    if (value(skill) >= kSkillMax) return false;
    const int cost = costToRaise(skill);
    if (!points || *points < cost) return false;
    *points -= cost;
    ++spent_[int(skill)];
    return true;
}

}  // namespace canaveral
