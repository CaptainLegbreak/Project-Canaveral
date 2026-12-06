// Elite monsters, after Diablo II's champions and unique monsters and Fallout 4's legendary enemies (the owner's
// Diablo II ruling): now and then a group brings a pack of champions (blue names), a unique boss with its own name
// and two or three modifiers leading its group as minions (gold), or a legendary enemy (Fallout 4's starred foe that
// mutates once badly hurt: it heals and fights harder). They are tougher and hit harder, and drop more and better.
//
// Modifiers, Diablo II's with Fallout's flavour where it has one:
//   Extra Strong (more damage), Extra Fast (moves and attacks faster), Stone Skin (resists and armour), Fire Enchanted
//   (adds fire and bursts into flame when it dies), Lightning Enchanted (adds electrical damage), Multiple Shots
//   (a second shot at three quarters), Glowing (a radiation aura that hurts whoever stands close: Fallout's glowing
//   ones), Cursed (the hit target's attacks slow), Vampiric (steals life), Berserk (never runs, more damage as it
//   bleeds), Shielded (Diablo II's Magic Resistant: energy weapons, fire and electricity do less).
// Resistances as Diablo II's: Fire Enchanted and Lightning Enchanted resist their own element, and from monster level
// 20 (Diablo II's Hell) every elite is immune to one kind of damage (100% resistance: none gets through) unless a
// weapon's Penetrating breaks it below 100.
#pragma once

#include <random>
#include <string>
#include <vector>

#include "skirmish.h"

namespace canaveral {

// Uber: Diablo II's Uber Diablo tier, the one boss above every other (Frank Horrigan, the owner's ruling).
enum class EliteRank { Normal, Champion, Unique, Legendary, Uber };
enum class EliteMod { ExtraStrong, ExtraFast, StoneSkin, FireEnchanted, LightningEnchanted, MultipleShots, Glowing,
                      Cursed, Vampiric, Berserk, Shielded, Count };
const char* eliteModName(EliteMod m);
const char* eliteRankName(EliteRank r);

// Turns a monster into an elite of `rank` with `mods`: more life, a higher level, its modifiers' effects (on its
// weapon's loot stats and its gear, which the combat already reads), and a name for a unique.
void makeElite(Critter& c, EliteRank rank, const std::vector<EliteMod>& mods, std::mt19937& rng);
// A unique boss's minion (Diablo II's: the boss's followers share its power): the boss's enchantment (Fire or
// Lightning Enchanted, Extra Fast, Cursed, in that order of preference; else its first modifier but its glow, an aura
// staying the boss's own), without
// the elite's extra life or level, and a name that says whose it is. Returns the modifier given (Count: none).
EliteMod makeMinion(Critter& c, const std::string& bossName, const std::vector<EliteMod>& bossMods, std::mt19937& rng);
// Super uniques (Diablo II's named bosses that are always where they are, with the same modifiers every game:
// Bishibosh, Rakanishu, the Countess): Fallout 2's own named fights, by their critter prototypes' names. Each is a
// unique boss with fixed modifiers and its own name and title, and drops as a unique does.
struct SuperUnique {
    const char* prototype;  // the critter prototype's name, exactly
    const char* title;      // what it is called ("Metzger the Slaver")
    std::vector<EliteMod> mods;
    EliteRank rank = EliteRank::Unique;  // Uber for the one Uber Diablo tier boss
};
// The Uber tier (Diablo II's Uber Diablo): at least level 99, ten times the life, triple damage, half of every kind
// of damage resisted, never runs; it always drops its own charm (Horrigan's Mutagen, Diablo II's Annihilus) and six
// more picks of Rare or better.
const std::vector<SuperUnique>& superUniqueList();
const SuperUnique* superUniqueFor(const std::string& prototypeName);  // null when it isn't one
void makeSuperUnique(Critter& c, const SuperUnique& su, std::mt19937& rng);
// A unique boss's name: a Wasteland nickname and an epithet ("Rotgut the Unkillable").
std::string uniqueMonsterName(const Critter& c, std::mt19937& rng);
// Rolls `n` different modifiers (Multiple Shots only for a ranged attacker).
std::vector<EliteMod> rollEliteMods(int n, bool ranged, std::mt19937& rng);

// What an elite's death is worth in treasure: drop chance (percent, can be over 100 for more than one drop), extra
// magic find, and the least quality a drop can be.
struct EliteDrops {
    int dropPercent = 25;
    int magicFind = 0;
    int minimumQuality = 0;  // a Quality (loot.h) as a number
};
EliteDrops eliteDrops(EliteRank rank);

}  // namespace canaveral
