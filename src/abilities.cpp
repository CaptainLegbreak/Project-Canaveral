#include "abilities.h"

#include <algorithm>

namespace canaveral {

const char* skillLineName(SkillLine l) {
    static const char* kNames[] = {"Guns",     "Heavy Weapons", "Energy Weapons", "Demolitions",
                                   "Melee",    "Unarmed",       "Medicine",       "Infiltration",
                                   "Science",  "Engineering",   "Leadership",     "Survival"};
    return l < SkillLine::Count ? kNames[int(l)] : "?";
}

int skillLinePercent(SkillLine l, const std::array<int, kSkillCount>& s) {
    auto at = [&](Skill k) { return s[size_t(k)]; };
    switch (l) {
        case SkillLine::Guns: return at(Skill::SmallGuns);
        case SkillLine::HeavyWeapons: return at(Skill::BigGuns);
        case SkillLine::EnergyWeapons: return at(Skill::EnergyWeapons);
        case SkillLine::Demolitions: return std::max(at(Skill::Throwing), at(Skill::Traps));
        case SkillLine::Melee: return at(Skill::Melee);
        case SkillLine::Unarmed: return at(Skill::Unarmed);
        case SkillLine::Medicine: return std::max(at(Skill::FirstAid), at(Skill::Doctor));
        case SkillLine::Infiltration: return std::max({at(Skill::Sneak), at(Skill::Lockpick), at(Skill::Steal)});
        case SkillLine::Science: return at(Skill::Science);
        case SkillLine::Engineering: return at(Skill::Repair);
        case SkillLine::Leadership: return std::max(at(Skill::Speech), at(Skill::Barter));
        case SkillLine::Survival: return std::max(at(Skill::Outdoorsman), at(Skill::Gambling));
        default: return 0;
    }
}

const std::vector<Ability>& abilityList() {
    static const std::vector<Ability> kList = {
        {AbilityId::AimedShot, "Aimed Shot", SkillLine::Guns, 25, 4, false,
         "One slow, sure shot: +50% attack rating, +100% damage, half again as long to fire."},
        {AbilityId::BurstFire, "Burst Fire", SkillLine::Guns, 50, 6, false,
         "Three rounds in one pull, each at 60% damage (Diablo II's Multiple Shot)."},
        {AbilityId::PenetratingRound, "Penetrating Round", SkillLine::Guns, 75, 7, false,
         "Passes through the target to everyone behind it in a line (Pierce)."},
        {AbilityId::Kneecap, "Kneecap", SkillLine::Guns, 100, 5, false,
         "The target is slowed for four seconds and can't run (Slow Missiles)."},
        {AbilityId::FanTheHammer, "Fan the Hammer", SkillLine::Guns, 150, 10, false,
         "A shot at every foe within reach in front, up to five, at 75% damage (Strafe)."},
        {AbilityId::Ricochet, "Ricochet", SkillLine::Guns, 175, 8, false,
         "Bounces from the target to up to two more foes near it at 70% (Guided Arrow's homing)."},
        {AbilityId::DeadEye, "Dead Eye", SkillLine::Guns, 200, 2, true,
         "While on: +40% attack rating and +15% critical chance (Penetrate), 2 AP a second."},
    };
    return kList;
}

const Ability& ability(AbilityId id) {
    for (const Ability& a : abilityList())
        if (a.id == id) return a;
    return abilityList().front();
}

std::vector<AbilityId> abilitiesFor(const std::array<int, kSkillCount>& skills) {
    std::vector<AbilityId> out;
    for (const Ability& a : abilityList())
        if (skillLinePercent(a.line, skills) >= a.unlockPercent) out.push_back(a.id);
    return out;
}

int abilityBonusPercent(const Ability& a, int linePercent) { return std::max(0, linePercent - a.unlockPercent) / 5; }

int maxActionPoints(const Special& s) { return 10 + 2 * s[Stat::Agility]; }
float apPerSecond(const Special& s) { return 1.0f + s[Stat::Intelligence] / 3.0f; }

}  // namespace canaveral
