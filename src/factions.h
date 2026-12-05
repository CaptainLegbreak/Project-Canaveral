// Factions: who fights whom (the owner's choice: factions fight each other, like raiders against wildlife).
//
// Every critter belongs to a faction (a map's critters carry Fallout's team number, which the level maps to one).
// Members of a faction are friends; between two factions the stance is friendly, neutral or hostile, and wildlife
// is hostile to every other faction unless set otherwise. Attacking a neutral faction's member makes that faction
// hostile to the attacker's faction, as in Fallout.
//
// Choosing a target: among the hostile critters it can see, a fighter prefers whoever is hurting it, those close by,
// and those nearly dead, and keeps its current target unless another is clearly better, so fights don't jitter.
#pragma once

#include <string>
#include <vector>

namespace canaveral {

enum class Stance { Friendly, Neutral, Hostile };

class Factions {
public:
    // Adds a faction; returns its id.
    int add(const std::string& name, bool wildlife = false);
    int find(const std::string& name) const;  // -1 when unknown
    int count() const { return int(names_.size()); }
    const std::string& name(int id) const { return names_[id]; }

    void setStance(int a, int b, Stance s);  // both ways
    Stance stance(int a, int b) const;
    bool hostile(int a, int b) const { return stance(a, b) == Stance::Hostile; }

    // `attacker`'s faction hit a member of `victim`'s: the victim's faction turns hostile (friends forgive nothing:
    // a friendly faction turns hostile too). Returns true if the stance changed.
    bool provoke(int attacker, int victim);

    // Canaveral's starting factions: Player, Settlers, Raiders, Wildlife, Insects, Robots. Raiders are hostile to
    // the player, settlers and wildlife; wildlife and insects to everyone else (and each other); robots guard
    // (neutral until provoked).
    static Factions canaveralDefaults();

private:
    std::vector<std::string> names_;
    std::vector<bool> wildlife_;
    std::vector<Stance> stances_;  // count * count, set entries; Neutral by default
    std::vector<bool> set_;
    void grow();
};

struct TargetCandidate {
    int faction = 0;
    int distance = 0;            // hexes
    bool visible = false;
    bool attackingMe = false;
    int damageDealtToMe = 0;     // recently
    int hitPoints = 1, maxHitPoints = 1;
    bool current = false;        // the present target
    bool attackingLeader = false;  // fighting the one this critter follows
    int strength = 0;            // how dangerous: its hit points and weapon
};

// The index of the candidate to attack, or -1 when none is a visible enemy.
// `who` (a companion's setting, ai.h) narrows or reweights the choice.
int chooseTarget(const Factions& f, int myFaction, const std::vector<TargetCandidate>& candidates, int who = 0);

}  // namespace canaveral
