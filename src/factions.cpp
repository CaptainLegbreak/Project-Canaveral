#include "factions.h"

#include <algorithm>

namespace canaveral {

int Factions::add(const std::string& name, bool wildlife) {
    names_.push_back(name);
    wildlife_.push_back(wildlife);
    grow();
    return count() - 1;
}

void Factions::grow() {
    const int n = count();
    std::vector<Stance> s(size_t(n) * n, Stance::Neutral);
    std::vector<bool> set(size_t(n) * n, false);
    const int old = n - 1;
    for (int a = 0; a < old; ++a)
        for (int b = 0; b < old; ++b) {
            s[size_t(a) * n + b] = stances_[size_t(a) * old + b];
            set[size_t(a) * n + b] = set_[size_t(a) * old + b];
        }
    stances_.swap(s);
    set_.swap(set);
}

int Factions::find(const std::string& name) const {
    auto it = std::find(names_.begin(), names_.end(), name);
    return it == names_.end() ? -1 : int(it - names_.begin());
}

void Factions::setStance(int a, int b, Stance s) {
    if (a < 0 || b < 0 || a >= count() || b >= count()) return;
    const int n = count();
    stances_[size_t(a) * n + b] = stances_[size_t(b) * n + a] = s;
    set_[size_t(a) * n + b] = set_[size_t(b) * n + a] = true;
}

Stance Factions::stance(int a, int b) const {
    if (a < 0 || b < 0 || a >= count() || b >= count()) return Stance::Neutral;
    if (a == b) return Stance::Friendly;
    const size_t i = size_t(a) * count() + b;
    if (set_[i]) return stances_[i];
    return (wildlife_[a] || wildlife_[b]) ? Stance::Hostile : Stance::Neutral;
}

bool Factions::provoke(int attacker, int victim) {
    if (attacker == victim || hostile(attacker, victim)) return false;
    setStance(attacker, victim, Stance::Hostile);
    return true;
}

Factions Factions::canaveralDefaults() {
    Factions f;
    const int player = f.add("Player");
    const int settlers = f.add("Settlers");
    const int raiders = f.add("Raiders");
    const int wildlife = f.add("Wildlife", true);
    const int insects = f.add("Insects", true);
    f.add("Robots");
    f.setStance(player, settlers, Stance::Friendly);
    f.setStance(raiders, player, Stance::Hostile);
    f.setStance(raiders, settlers, Stance::Hostile);
    f.setStance(raiders, wildlife, Stance::Hostile);
    f.setStance(wildlife, insects, Stance::Hostile);
    return f;
}

int chooseTarget(const Factions& f, int myFaction, const std::vector<TargetCandidate>& candidates, int who) {
    int best = -1, bestScore = 0, current = -1, currentScore = 0;
    // Whoever is attacking the leader comes first when anyone is.
    bool anyOnLeader = false;
    if (who == 1)
        for (const TargetCandidate& c : candidates)
            anyOnLeader |= c.visible && c.hitPoints > 0 && c.attackingLeader && f.hostile(myFaction, c.faction);
    for (size_t i = 0; i < candidates.size(); ++i) {
        const TargetCandidate& c = candidates[i];
        if (!c.visible || c.hitPoints <= 0 || !f.hostile(myFaction, c.faction)) continue;
        if (anyOnLeader && !c.attackingLeader) continue;
        int score = 100 - 4 * c.distance;
        if (c.attackingMe) score += 40;
        score += std::min(c.damageDealtToMe, 40);
        if (c.maxHitPoints > 0 && c.hitPoints * 10 < c.maxHitPoints * 3) score += 25;  // finish the wounded
        if (who == 2) score += c.strength;                  // the strongest
        if (who == 3) score += std::max(0, 100 - c.strength);  // the weakest
        if (who == 4) score = 1000 - 10 * c.distance;        // the closest, whatever else
        score = std::max(score, 1);
        if (c.current) {
            current = int(i);
            currentScore = score;
        }
        if (best < 0 || score > bestScore) {
            best = int(i);
            bestScore = score;
        }
    }
    // Keep the current target unless another scores clearly better.
    if (current >= 0 && bestScore < currentScore + 20) return current;
    return best;
}

}  // namespace canaveral
