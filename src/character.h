// The player character (and any companion built the same way): SPECIAL, two traits at most, three tagged skills,
// skill points spent, experience and levels, perks taken, and what is carried and in hand. Character creation and
// levelling follow Fallout 2's rules (stats.h, perks.h); fighting() turns the character into a Critter for the
// real-time combat with its skills, perks, armour and weapon applied.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "loot.h"
#include "perks.h"
#include "protos.h"
#include "skirmish.h"
#include "stats.h"

namespace canaveral {

constexpr int kTagCount = 3;  // Fallout 2: three tagged skills (the Tag! perk adds a fourth)

class Character {
public:
    // A new character: SPECIAL spending exactly Fallout's 40 points (Gifted adds 7 more), at most two traits, three
    // tagged skills. Fails (with the reason) when the choices break the rules.
    static bool create(const std::string& name, const Special& special, const std::vector<Trait>& traits,
                       const std::vector<Skill>& tags, Character* out, std::string* why);

    const std::string& name() const { return name_; }
    // SPECIAL with traits and perks applied, each kept between 1 and 10.
    Special special() const;
    const Special& baseSpecial() const { return base_; }
    const std::vector<Trait>& traits() const { return traits_; }
    const PerkRanks& perks() const { return perks_; }
    Modifiers modifiers() const { return modifiersFor(traits_, perks_); }
    const Progress& progress() const { return progress_; }
    int level() const { return progress_.level; }
    int skill(Skill s) const;  // with tags, points spent and modifiers
    int maxHitPoints() const;
    int hitPoints() const { return hitPoints_; }
    void setHitPoints(int hp) { hitPoints_ = std::max(0, std::min(hp, maxHitPoints())); }

    // Experience: levels, hit points, skill points and perks come with it. Returns the levels gained.
    int addExperience(int xp);
    // Spends skill points raising a skill one step at a time, as far as `steps` or the points go; returns steps taken.
    int raiseSkill(Skill s, int steps);
    int skillPoints() const { return progress_.skillPoints; }
    // Takes a perk when one is available and its requirements are met.
    bool takePerk(Perk p, std::string* why = nullptr);

    // What is carried (prototype -> count) and in hand / worn.
    std::map<int32_t, int>& inventory() { return inventory_; }
    const std::map<int32_t, int>& inventory() const { return inventory_; }
    void give(int32_t pid, int count = 1) { inventory_[pid] += count; }
    bool wield(int32_t pid);  // must be carried
    bool wear(int32_t pid);
    int32_t wielded() const { return weapon_; }
    // Dropped weapons with qualities and affixes (loot.h), carried apart from the plain pack; one can be wielded.
    const std::vector<LootItem>& gear() const { return gear_; }
    void take(const LootItem& item) { gear_.push_back(item); }
    bool wieldGear(int index);  // -1: back to the plain weapon_
    int wieldedGear() const { return wieldedGear_; }
    bool wearGear(int index);   // a dropped armour; -1: back to the plain armor_
    int wornGear() const { return wornGear_; }
    // Wears the carried armour (plain or dropped) with the most Armor Class once its affixes count. Returns its name.
    std::string wearBest(const ItemLibrary& items);
    // Accessories (Head, Neck, Hand, Feet, Charm and two Rings: loot.h): the gear index worn in a slot, -1 none
    // (the second ring is worn in kRingSecond).
    bool wearAccessory(int index);
    int accessoryIn(int slot) const;
    // Diablo II's hands-on inventory: an accessory into one slot (a ring into either ring slot), a piece taken off
    // whatever slot holds it, and a piece let go of entirely (the gear after it moves down one index).
    bool wearAccessoryIn(int index, int slot);
    void unequip(int index);
    LootItem drop(int index);
    // Puts on the best carried accessory for each slot (quality first, then how much it carries). Returns how many.
    int wearBestAccessories();
    // Picks the carried weapon (plain or dropped) that deals the most damage per second against nobody in particular
    // (average damage with its affixes, divided by its attack time) and wields it. Returns its name.
    std::string wieldBest(const ItemLibrary& items);
    int magicFind() const;  // from Luck and the wielded weapon
    int32_t worn() const { return armor_; }

    // The character in a fight: its SPECIAL, hit points, skills (as training on top of SPECIAL), traits and perks,
    // its worn armour, its weapon and the ammunition it carries for it, and its stimpaks.
    Critter fighting(const ItemLibrary& items) const;
    // After a fight: hit points, experience earned and what is left in the pack come back.
    void afterFight(const Critter& c);

private:
    std::string name_;
    Special base_;
    std::vector<Trait> traits_;
    PerkRanks perks_;
    Skills skills_{Special{}};
    Progress progress_;
    int hitPoints_ = 0;
    std::map<int32_t, int> inventory_;
    int32_t weapon_ = -1, armor_ = -1;
    std::vector<LootItem> gear_;
    int wieldedGear_ = -1, wornGear_ = -1;
    std::map<int, int> accessories_;  // slot -> gear index
};

}  // namespace canaveral
