// SPECIAL, the derived statistics and the eighteen skills, with Fallout 2's formulas (the owner's ruling: SPECIAL,
// combat and perks are converted from Fallout). These are the numbers every other system reads: sight range from
// Perception, Sneak for stealth, hit points and damage for combat.
//
// Action points stay as Fallout computes them. In Canaveral's real-time combat they become an action budget that
// refills over time instead of per turn (the combat module decides the rate); the number is kept so perks, armour
// and chems that change AP keep working.
#pragma once

#include <array>
#include <string>

namespace canaveral {

enum class Stat { Strength, Perception, Endurance, Charisma, Intelligence, Agility, Luck, Count };
constexpr int kStatCount = int(Stat::Count);
constexpr int kStatMin = 1, kStatMax = 10;

enum class Skill {
    SmallGuns, BigGuns, EnergyWeapons, Unarmed, Melee, Throwing, FirstAid, Doctor, Sneak, Lockpick, Steal, Traps,
    Science, Repair, Speech, Barter, Gambling, Outdoorsman, Count
};
constexpr int kSkillCount = int(Skill::Count);
constexpr int kSkillMax = 300;
constexpr int kTagBonus = 20;  // a tagged skill starts 20 points higher and gains two points per point spent

const char* statName(Stat s);
const char* skillName(Skill s);

struct Special {
    std::array<int, kStatCount> values{5, 5, 5, 5, 5, 5, 5};
    int operator[](Stat s) const { return values[int(s)]; }
    int& operator[](Stat s) { return values[int(s)]; }
    int total() const;
    // Each between 1 and 10. Character creation also spends exactly 40 points (35 base plus 5 to place).
    bool valid() const;
};

struct Derived {
    int hitPoints = 0;      // at level 1
    int actionPoints = 0;
    int armorClass = 0;
    int carryWeight = 0;    // pounds
    int meleeDamage = 0;
    int poisonResist = 0;   // percent
    int radiationResist = 0;
    int sequence = 0;
    int healingRate = 0;
    int criticalChance = 0; // percent
};

Derived derive(const Special& s);

// A skill's starting value from SPECIAL, before tags and points.
int baseSkill(Skill skill, const Special& s);

// Hit points gained on reaching each new level.
int hitPointsPerLevel(const Special& s);
// Skill points gained per level.
int skillPointsPerLevel(const Special& s);
// Total experience needed to reach `level` (level 1 needs 0).
int experienceForLevel(int level);
// The level that `experience` reaches.
int levelForExperience(int experience);

// Experience and levels: hit points and skill points on each new level, and a perk every third level (Fallout 2).
struct Progress {
    int level = 1;
    int experience = 0;
    int skillPoints = 0;
    int perksAvailable = 0;
    int hitPointsGained = 0;  // on top of level 1's
    // Adds experience; returns how many levels it reached.
    int addExperience(int xp, const Special& s, int perkEvery = 3);
};

// A character's skills: SPECIAL-based starting values, tags, and points spent.
class Skills {
public:
    explicit Skills(const Special& s) : special_(s) {}

    bool tagged(Skill skill) const { return tags_[int(skill)]; }
    void setTag(Skill skill, bool on) { tags_[int(skill)] = on; }
    int tagCount() const;

    int value(Skill skill) const;
    // Points it costs to raise the skill by one step from its current value (Fallout: 1 up to 100, then one more for
    // every 25, up to 6 past 200).
    int costToRaise(Skill skill) const;
    // Spends points raising a skill one step; false (and nothing spent) when there aren't enough or it is at the cap.
    bool raise(Skill skill, int* points);

    const Special& special() const { return special_; }
    void setSpecial(const Special& s) { special_ = s; }

private:
    Special special_;
    std::array<bool, kSkillCount> tags_{};
    std::array<int, kSkillCount> spent_{};  // steps bought
};

}  // namespace canaveral
