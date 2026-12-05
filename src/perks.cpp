#include "perks.h"

#include <algorithm>

#include "lighting.h"

namespace canaveral {

const char* traitName(Trait t) {
    static const char* const n[] = {"Fast Metabolism", "Bruiser",     "Small Frame",    "One Hander", "Finesse",
                                    "Kamikaze",        "Heavy Handed", "Fast Shot",     "Bloody Mess", "Jinxed",
                                    "Good Natured",    "Chem Reliant", "Chem Resistant", "Sex Appeal", "Skilled",
                                    "Gifted"};
    return int(t) >= 0 && int(t) < kTraitCount ? n[int(t)] : "?";
}

namespace {

struct PerkInfo {
    const char* name;
    int maxRank;
    int level;
    std::array<int, kStatCount> minStats;  // 0: no need
    Skill skill = Skill::Count;
    int minSkill = 0;
};

const PerkInfo& info(Perk p) {
    static const PerkInfo table[] = {
        {"Awareness", 1, 3, {0, 5, 0, 0, 0, 0, 0}},
        {"Bonus HtH Attacks", 1, 15, {0, 0, 0, 0, 0, 6, 0}},
        {"Bonus HtH Damage", 3, 3, {6, 0, 0, 0, 0, 6, 0}},
        {"Bonus Move", 2, 6, {0, 0, 0, 0, 0, 5, 0}},
        {"Bonus Ranged Damage", 2, 6, {0, 0, 0, 0, 0, 6, 6}},
        {"Bonus Rate of Fire", 1, 15, {0, 6, 0, 0, 6, 7, 0}},
        {"Earlier Sequence", 3, 3, {0, 6, 0, 0, 0, 0, 0}},
        {"Faster Healing", 3, 3, {0, 0, 6, 0, 0, 0, 0}},
        {"More Criticals", 3, 6, {0, 0, 0, 0, 0, 0, 6}},
        {"Night Vision", 2, 3, {0, 6, 0, 0, 0, 0, 0}},
        {"Toughness", 3, 3, {0, 0, 6, 0, 0, 0, 6}},
        {"Lifegiver", 2, 12, {0, 0, 4, 0, 0, 0, 0}},
        {"Action Boy", 2, 12, {0, 0, 0, 0, 0, 5, 0}},
        {"Better Criticals", 1, 9, {0, 6, 0, 0, 0, 4, 6}},
        {"Sniper", 1, 24, {0, 8, 0, 0, 0, 8, 0}, Skill::SmallGuns, 80},
        {"Silent Running", 1, 6, {0, 0, 0, 0, 0, 6, 0}, Skill::Sneak, 50},
        {"Sharpshooter", 1, 9, {0, 7, 0, 0, 6, 0, 0}},
        {"Ghost", 1, 6, {0, 0, 0, 0, 0, 0, 0}, Skill::Sneak, 60},
    };
    static_assert(sizeof(table) / sizeof(table[0]) == kPerkCount, "one row per perk");
    return table[int(p)];
}

}  // namespace

const char* perkName(Perk p) { return int(p) >= 0 && int(p) < kPerkCount ? info(p).name : "?"; }
int perkMaxRank(Perk p) { return info(p).maxRank; }

bool canTakePerk(Perk p, const PerkRanks& have, int level, const Special& s, const Skills& skills) {
    const PerkInfo& i = info(p);
    if (have.rank(p) >= i.maxRank || level < i.level) return false;
    for (int k = 0; k < kStatCount; ++k)
        if (i.minStats[k] && s.values[k] < i.minStats[k]) return false;
    if (i.skill != Skill::Count && skills.value(i.skill) < i.minSkill) return false;
    return true;
}

Modifiers modifiersFor(const std::vector<Trait>& traits, const PerkRanks& perks) {
    Modifiers m;
    constexpr float ap = 0.25f;
    for (size_t k = 0; k < traits.size() && k < size_t(kMaxTraits); ++k) {
        switch (traits[k]) {
            case Trait::FastMetabolism: m.healingRate += 2; break;  // and no radiation or poison resistance
            case Trait::Bruiser: m.special[0] += 2; m.actionPoints -= 2; break;
            case Trait::SmallFrame: m.special[5] += 1; m.carryWeight -= 50; break;
            case Trait::OneHander: break;  // one-handed weapons +20%, two-handed -40%: the weapon module
            case Trait::Finesse: m.criticalChance += 10; m.damagePercent = 70; break;
            case Trait::Kamikaze: m.sequence += 5; m.armorClass = -1000; break;  // no natural armour class
            case Trait::HeavyHanded: m.bonusMeleeDamage += 4; m.criticalMultiplierHalves -= 1; break;
            case Trait::FastShot: m.rangedAttackSeconds -= ap; m.aimedShots = false; break;
            case Trait::BloodyMess: break;  // the death animations
            case Trait::Jinxed: break;      // critical failures for everyone: the combat module
            case Trait::GoodNatured: break; // skills: combat -10, others +15
            case Trait::ChemReliant: break;
            case Trait::ChemResistant: m.chemDuration = 50; break;
            case Trait::SexAppeal: break;
            case Trait::Skilled: m.skillPointsPerLevel += 5; m.perkEvery = 4; break;
            case Trait::Gifted:
                for (int& v : m.special) v += 1;
                m.allSkills -= 10;
                m.skillPointsPerLevel -= 5;
                break;
            case Trait::Count: break;
        }
    }
    auto r = [&](Perk p) { return perks.rank(p); };
    m.meleeAttackSeconds -= r(Perk::BonusHtHAttacks) * ap;
    m.rangedAttackSeconds -= r(Perk::BonusRateOfFire) * ap;
    m.bonusMeleeDamage += 2 * r(Perk::BonusHtHDamage);
    m.bonusRangedDamage += 2 * r(Perk::BonusRangedDamage);
    m.sequence += 2 * r(Perk::EarlierSequence);
    m.healingRate += 2 * r(Perk::FasterHealing);
    m.criticalChance += 5 * r(Perk::MoreCriticals);
    m.ambientLight += r(Perk::NightVision) * (kLightMax / 5);
    m.resistance[0] += 10 * r(Perk::Toughness);
    m.hitPointsPerLevel += 4 * r(Perk::Lifegiver);
    m.actionPoints += r(Perk::ActionBoy);
    if (r(Perk::BetterCriticals)) m.criticalMultiplierHalves += 1;
    m.sniper = r(Perk::Sniper) > 0;
    m.silentRunning = r(Perk::SilentRunning) > 0;
    m.perceptionForRange += 2 * r(Perk::Sharpshooter);
    m.sneakInDarkness += 20 * r(Perk::Ghost);
    return m;
}

}  // namespace canaveral
