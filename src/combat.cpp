#include "combat.h"

#include <algorithm>

#include "lighting.h"

namespace canaveral {

int calledShotPenalty(BodyPart part) {
    switch (part) {
        case BodyPart::Eyes: return 60;
        case BodyPart::Head: return 40;
        case BodyPart::Groin: return 30;
        case BodyPart::LeftArm:
        case BodyPart::RightArm: return 30;
        case BodyPart::LeftLeg:
        case BodyPart::RightLeg: return 20;
        case BodyPart::Torso:
        case BodyPart::Uncalled: return 0;
    }
    return 0;
}

int chanceToHit(const AttackInput& in) {
    int chance = in.skill + in.weaponAccuracy;
    if (in.ranged) {
        // Every hex past what Perception covers costs 4 percent.
        const int covered = (in.longRange ? 4 : 2) * (in.perception - 2);
        const int effective = std::max(0, in.distance - covered);
        chance -= 4 * effective;
        chance -= 10 * in.blockersInLine;
    }
    chance -= in.targetArmorClass;
    chance -= calledShotPenalty(in.aim);
    chance -= 20 * std::max(0, in.strengthShortfall);
    // Darkness at the target: Fallout's steps of light.
    if (in.light <= kLightMin + (kLightMax - kLightMin) / 4) chance -= 40;
    else if (in.light <= kLightMin + (kLightMax - kLightMin) / 2) chance -= 25;
    else if (in.light < kLightMax * 3 / 4) chance -= 10;
    return std::clamp(chance, 5, 95);
}

int damageFromRoll(const DamageInput& in, int raw) {
    int threshold = in.threshold, resistance = in.resistance + in.ammoResistanceModifier;
    if (in.bypassArmor) {
        threshold /= 5;
        resistance /= 5;
    }
    resistance = std::clamp(resistance, 0, 90);
    // Diablo II's monsters (monsters.h, elites.h): 100% or more is immunity, and a weakness (below zero) adds damage,
    // up to double.
    if (in.resistance >= 100 && !in.bypassArmor) return 0;
    if (in.resistance < 0) resistance = std::max(-100, in.resistance);
    const int divisor = std::max(1, in.ammoDivisor);
    // Raw damage and bonus, scaled by the ammunition and the critical; then the threshold soaks a flat amount, and
    // resistance takes its percentage of the rest.
    int dmg = (raw + in.bonus) * in.ammoMultiplier * in.criticalMultiplier / (2 * divisor);
    dmg -= threshold;
    if (dmg <= 0) return 0;
    dmg = dmg * (100 - resistance) / 100;
    return std::max(0, dmg);
}

int rollDamage(const DamageInput& in, std::mt19937& rng) {
    std::uniform_int_distribution<int> d(std::min(in.minDamage, in.maxDamage), std::max(in.minDamage, in.maxDamage));
    return damageFromRoll(in, d(rng));
}

int criticalChance(int baseCritical, BodyPart aim) {
    return std::clamp(baseCritical + calledShotPenalty(aim) / 2, 0, 95);
}

bool staggers(const CombatTuning& t, int damage, int maxHitPoints) {
    return maxHitPoints > 0 && damage >= t.staggerFraction * maxHitPoints;
}

bool rollPercent(int chance, std::mt19937& rng) {
    std::uniform_int_distribution<int> d(1, 100);
    return d(rng) <= chance;
}

}  // namespace canaveral
