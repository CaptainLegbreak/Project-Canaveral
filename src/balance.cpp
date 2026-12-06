#include "balance.h"

#include <algorithm>
#include <cmath>

namespace canaveral {

Balance& balance() {
    static Balance b;
    return b;
}

int attackRating(int skillPercent, int level) {
    const Balance& b = balance();
    return std::max(1, b.arPerSkillPoint * std::max(0, skillPercent) + b.arPerLevel * std::max(1, level));
}

int defenseRating(int armorClass, int level) {
    const Balance& b = balance();
    return std::max(0, b.defensePerAc * std::max(0, armorClass) + b.defensePerLevel * std::max(1, level));
}

int diabloHitChance(int ar, int def, int alvl, int dlvl) {
    alvl = std::max(1, alvl);
    dlvl = std::max(1, dlvl);
    const double chance = 200.0 * ar / double(std::max(1, ar + def)) * alvl / double(alvl + dlvl);
    return std::clamp(int(std::lround(chance)), 5, 95);
}

int monsterLevel(int experience) {
    return std::clamp(int(std::lround(std::sqrt(std::max(0, experience) / 5.0))), 1, 99);
}

int characterLife(const Special& s, int level) {
    const Balance& b = balance();
    const int end = s[Stat::Endurance];
    return b.lifeBase + b.lifePerEndurance * end + std::max(0, level - 1) * (b.lifePerLevel + end);
}

int stretchAreaLevel(double raw) {
    const Balance& b = balance();
    if (b.rules != Rules::Diablo2) return std::max(1, int(raw + 0.5));
    const double t = std::clamp((raw - b.areaRawMin) / std::max(0.1, b.areaRawMax - b.areaRawMin), 0.0, 1.0);
    return std::clamp(int(b.areaLevelMin + std::pow(t, b.areaCurve) * (b.areaLevelMax - b.areaLevelMin) + 0.5),
                      b.areaLevelMin, b.areaLevelMax);
}

float experienceFactor(int characterLevel, int monsterLevel) {
    if (balance().rules != Rules::Diablo2) return 1.0f;
    const int diff = monsterLevel - characterLevel;
    if (diff > 5) return 5.0f / float(diff);
    if (diff < -5) return std::max(0.05f, 1.0f - 0.1f * float(-diff - 5));
    return 1.0f;
}

}  // namespace canaveral
