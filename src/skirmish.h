// A headless fight: Canaveral's systems run together on a level at the game's 25 ticks a second. Critters see and
// hear (perception, noise), decide (ai), choose targets (factions), walk hex to hex (pathing), and attack, heal,
// throw grenades and call for help (combat). It is the test bed for the rules until the engine build takes them
// over, and a balancing tool: run a fight many times and read the log.
#pragma once

#include <array>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "abilities.h"
#include "ai.h"
#include "combat.h"
#include "factions.h"
#include "level.h"
#include "lighting.h"
#include "aipackets.h"
#include "lootstats.h"
#include "noise.h"
#include "perception.h"
#include "perks.h"
#include "protos.h"
#include "stats.h"

namespace canaveral {

// What a critter is, for gear that does more against (or protects from) a kind: from Fallout's kill types.
enum class CreatureKind { Human, Mutant, Ghoul, Robot, Animal, Insect, Alien, Plant };
CreatureKind creatureKindFromKillType(int killType);

struct Weapon {
    std::string name = "Fists";
    int minDamage = 1, maxDamage = 2;
    int range = 1;              // hexes
    bool ranged = false;
    float secondsPerAttack = 1.0f;
    Skill skill = Skill::Unarmed;
    DamageType damageType = DamageType::Normal;
    int ammoMultiplier = 1, ammoDivisor = 1, ammoResistance = 0;  // from the loaded ammunition
    int minStrength = 0;
    int animationCode = 0;  // Fallout's weapon animation set (0 none, 1 knife, ... 5 pistol, 7 rifle)
    char sound = 0;         // Fallout's weapon sound code (protos.h), 0 none
    LootStats loot;  // what a dropped weapon's affixes add (loot.h); all zero on a plain weapon
    std::string quality;              // "Magic", "Unique", ...: empty on a plain weapon
};

struct Critter {
    std::string name;
    int faction = 0;
    int tile = -1;
    HexDir facing = HexDir::E;
    Special special;
    int maxHitPoints = 20, hitPoints = 20;
    int level = 1;       // character level, or monster level (balance.h)
    CreatureKind kind = CreatureKind::Human;  // what damage "against humans", "against robots" ... counts it as
    LootStats gear;      // what its worn armour and wielded weapon give their wearer (loot.h)
    // Running effects of gear: bleeding and burning (damage per second, seconds left), slowed, frightened, Furious
    // stacks, the once-a-fight saves, and when it last moved (Cavalier's, Sentinel's, Chameleon).
    float dotPerSecond = 0, dotSeconds = 0, slowSeconds = 0, fearSeconds = 0, regenCarry = 0, lastMoved = -100;
    // Poison, Diablo II's way: it doesn't stack; a stronger poison replaces a weaker one, an equal one runs longer.
    float poisonPerSecond = 0, poisonSeconds = 0;
    // Skill lines' abilities (abilities.h): Action Points as mana, the abilities it can use and its lines' percentages.
    float ap = 0;
    int maxAp = 0;
    std::vector<AbilityId> abilities;
    std::array<int, int(SkillLine::Count)> linePercent{};
    bool deadEye = false;  // the Dead Eye toggle is on
    bool counter = false;  // the Counter toggle is on
    bool spinUp = false, braced = false;  // Heavy Weapons' toggles
    bool rally = false, inspire = false;  // Leadership's auras
    // Medicine and Leadership: healing over time, faster (Commander's Call, Adrenaline Shot), Adrenaline's damage and
    // the weakness after it, and a persuaded monster's seconds on the other side and the side it came from.
    float healPerSecond = 0, healSeconds = 0, hasteSeconds = 0, adrenalineSeconds = 0, weakSeconds = 0;
    float persuadedSeconds = 0;
    int homeFaction = -1;
    // Engineering's robots: who built it and which ability it came from, seconds left (a turret's), and an Eyebot's
    // mark on a foe (seconds left).
    int summoner = -1;
    AbilityId summonKind = AbilityId::Count;
    // Played by a person, not the AI: walks where it is sent, attacks what it is told to, uses the ability it is told
    // to (going into reach first), and nothing else.
    bool controlled = false;
    int orderMove = -1, orderAttack = -1, orderTarget = -1;
    AbilityId orderAbility = AbilityId::Count;
    float lifeSeconds = 0, markedSeconds = 0;
    float scannedSeconds = 0;  // Scan (Science): resistances a quarter lower while it lasts
    // Infiltration and Survival: hidden from all but adjacent foes (Smoke Bomb's seconds, the Stealth Field toggle),
    // Mark for Death's seconds, and the Poison Blade and Pack Leader toggles.
    float hiddenSeconds = 0, doomedSeconds = 0;
    bool stealthField = false, poisonBlade = false, packLeader = false;
    int immunity = -1;  // a damage type it is immune to (an elite from Diablo II's Hell levels: elites.h), -1 none
    int furiousTarget = -1, furiousStacks = 0;
    bool lifeSavingUsed = false, autoStimUsed = false;
    // Elites (elites.h): champion, unique or legendary; a radiation aura's damage per second to foes within two hexes
    // (Glowing); fire bursting from its body when it dies (Fire Enchanted); a legendary enemy's one mutation.
    int elite = 0;  // EliteRank as a number
    float auraPerSecond = 0;
    int deathBurst = 0;
    bool canMutate = false;
    bool character = false;  // the player or a companion (character.h); everyone else is a monster to balance.h
    int armorClass = 5;  // Agility plus armour
    std::array<int, kDamageTypes> threshold{}, resistance{};
    Weapon weapon;
    int experience = 0;        // what killing it is worth
    int experienceEarned = 0;  // from its own kills
    int skillBonus = 0;  // training on top of SPECIAL (Fallout's critter prototypes carry their skill levels)
    // A prototype's training in each skill, on top of SPECIAL's starting values; the weapon in hand picks which.
    std::array<int, kSkillCount> training{};
    AiPacket packet;
    int falloutPacket = -1;  // its Fallout AI packet's number, for its shouted lines
    Modifiers mods;         // its traits and perks (perks.h)
    bool sneaking = false;
    int goal = -1;          // the player's destination: walks there (sneaking or not) and fights only once hurt
    int sneakBonus = 0;     // trained Sneak on top of SPECIAL
    int stimpaks = 0, grenades = 0, chems = 0;
    // Everything it carries (item prototype -> count), which it drops where it falls; the prototypes of the
    // stimpaks, chems and grenades it uses, so using one takes it out of the pack.
    std::map<int32_t, int> inventory;
    int32_t stimpakPid = -1, chemPid = -1, grenadePid = -1;
    // What those are (the defaults are Fallout 2's Stimpak, Buffout and Frag Grenade; loadout.h fills them from the
    // install's prototypes).
    DrugProto stimpak{{-2, 35, -1}, {10, 20, 0}};
    DrugProto chem{{0, 5, 2}, {2, 2, 3}};
    std::string chemName = "Buffout";
    Weapon grenade{"Frag Grenade", 20, 35, 15, true, 1.0f, Skill::Throwing, DamageType::Explosion};
    float secondsPerHex = 0.35f;
    // Running, Diablo II's way: a hex in kRunShare of the walking time, with Fallout's run art where the critter has
    // it. The player toggles it; the AI runs when it charges in from afar or flees.
    bool running = false;
    static constexpr float kRunShare = 0.55f;
    float stepTime = 0;  // how long the step in progress takes (for drawing it between hexes)
    float travelled = 0;  // screen pixels walked or run in all (for animating the feet by distance)
    // Stamina, Diablo II's: running drains it, standing or walking refills it; at none the critter walks until a
    // quarter is back. maxStamina 0: no stamina (monsters run as they like).
    float stamina = 0, maxStamina = 0;
    bool exhausted = false;
    float stuckSeconds = 0;  // a controlled critter's order to move, blocked this long
    int fid = -1;          // its art (critter list index), for drawing
    int weaponArt = 0;     // the weapon animation set in hand (0 none, 5 pistol, ...)

    // Running state.
    AwarenessMeter meter;
    int target = -1;
    float cooldown = 0, stagger = 0, sinceSeen = 0;
    bool calledForHelp = false, usedChem = false;
    AiDecision pending;  // an action winding up (telegraphed)
    float windup = 0;
    int lastAttacker = -1, damageTaken = 0;
    float lastGrenade = -100;  // when it last threw one
    int fromTile = -1;      // the hex it last stepped from, and how much of that step is left to walk (seconds):
    float stepLeft = 0;     // for drawing it between hexes
    int animation = 0;      // what it is doing, in Fallout's animation numbers (0 stand, 1 walk, 45 fire, 20 fall)
    float animationTime = 0;  // since that started
    int home = -1, wanderGoal = -1;  // idle critters wander around where they started
    int wanderRadius = 6;
    bool alive() const { return hitPoints > 0; }
    bool escaped() const { return tile < 0; }  // fled out of the fight
    bool beaten = false;  // knocked down in a fight to the knockout: out of it, but alive
    bool fighting() const { return alive() && !escaped() && !beaten; }
};

// Items lying on the ground: dropped by the fallen, waiting to be picked up.
struct GroundItem {
    int tile = -1;
    int32_t pid = 0;
    int count = 0;
    int loot = -1;  // a dropped weapon with its own quality and affixes (loot.h), kept by whoever rolled it; -1: plain
};

struct SkirmishEvent {
    float time;
    std::string text;
    int speaker = -1;        // a critter's shouted line: who says it
    std::string spoken;      // and the line itself
};

class Skirmish {
public:
    static constexpr float kTick = 0.04f;

    Skirmish(const LevelElevation& level, Factions factions, unsigned seed = 1);
    void setLight(const LightMap* light) { light_ = light; }
    // A fight to the knockout (Fallout's duels, brawls): a blow that would kill leaves the loser on 1 hit point,
    // beaten and out of the fight.
    void setNonLethal(bool on) { nonLethal_ = on; }
    // Fallout's AI packets with their combat lines: critters shout them now and then as they attack, miss and run.
    void setBarks(const AiPacketLibrary* barks) { barks_ = barks; }
    // Called when a critter dies (after what it carried has fallen): the place for treasure drops (loot.h). It may
    // add to ground().
    void setOnDeath(std::function<void(Skirmish&, const Critter& dead, int killer)> f) { onDeath_ = std::move(f); }
    // Called on every attack as it lands or misses (for sounds).
    void setOnAttack(std::function<void(const Critter& attacker, const Critter& target, bool hit)> f) { onAttack_ = std::move(f); }
    int add(const Critter& c);

    // Advances one tick.
    void step();
    // Runs until one side is left standing or `seconds` pass. Returns the time taken.
    float run(float seconds);

    const std::vector<Critter>& critters() const { return critters_; }
    Critter& critter(int i) { return critters_[size_t(i)]; }
    Factions& factions() { return factions_; }
    const std::vector<SkirmishEvent>& log() const { return log_; }
    std::vector<GroundItem>& ground() { return ground_; }
    // A critter picks up everything lying on its hex (or next to it); returns what it took.
    std::vector<GroundItem> pickUp(int critter);
    float time() const { return time_; }
    // Factions still with critters alive and fighting (not fled off).
    int sidesStanding() const;

    // Uses an ability on `target` (abilities.h); false when it can't (no AP, wrong weapon, not unlocked).
    bool useAbility(int i, AbilityId id, int target);
    // Diablo II's Shift-click: an attack from where it stands. A foe given is attacked if a shot can reach it (twice the
    // weapon's range) or a blow can (next to it); otherwise the shot goes toward `towardTile` into nothing. Returns
    // false while the last attack is still under way; `struck` says whether a foe was attacked.
    bool fireInPlace(int i, int target, int towardTile, bool* struck = nullptr);
    // How close `i` must be to use `id` on someone else (0: only on itself).
    int abilityReach(int i, AbilityId id) const;
    // Uses one of its stimpaks now; false with none left.
    bool quaff(int i);

private:
    // The ability a character's AI picks against its target now (Count: just attack).
    AbilityId chooseAbility(int i) const;
    void playerAct(int i);  // a controlled critter's tick
    // Medicine and Leadership: the support ability worth using now and on whom (Count when none).
    std::pair<AbilityId, int> chooseSupport(int i) const;
    // The strongest Leadership aura of this kind round `who` (its line percent; 0 when none is in reach).
    int auraOn(int who, bool Critter::*aura) const;
    // Engineering: builds one of `i`'s robots beside it (replacing an old one of the kind); false with no room.
    bool summon(int i, AbilityId kind);
    // What the ability in hand adds to the next attack() (percent of attack rating, of damage, of attack time).
    int abilityAr_ = 0, abilityDamage_ = 100, abilityTime_ = 100;
    bool countering_ = false;  // a Counter's blow in progress (no counter to a counter)
    // Demolitions' mines lying on the map: they burst when a foe of their owner's steps next to them.
    struct Mine {
        int tile, owner;
        bool plasma;
    };
    std::vector<Mine> mines_;
    // A thrown or launched blast: `w` at every foe of `i`'s within `radius` of `tile` (the user's own side spared).
    void blast(int i, int tile, int radius, const Weapon& w, int damagePercent, const LootStats& extra);
    void perceive(int i);
    void act(int i);
    void execute(int i, const AiDecision& d);
    void attack(int i, int t);
    void hurt(int victim, int attacker, int damage);
    void noise(int tile, NoiseKind kind);
    void stepToward(int i, int tile, bool away);
    int mitigate(int victim, int attacker, int damage);
    void afflict(int victim, int damage, float seconds);
    int rollRange(int lo, int hi);
    bool occupied(int tile, int except) const;
    void say(const std::string& s);

    const LevelElevation& level_;
    Factions factions_;
    const LightMap* light_ = nullptr;
    const AiPacketLibrary* barks_ = nullptr;
    bool nonLethal_ = false;
    void bark(const Critter& c, const MessageRange FalloutAiPacket::*which);
    std::vector<Critter> critters_;
    std::vector<float> moveTimer_;
    std::vector<SkirmishEvent> log_;
    std::vector<GroundItem> ground_;
    std::function<void(Skirmish&, const Critter&, int)> onDeath_;
    std::function<void(const Critter&, const Critter&, bool)> onAttack_;
    std::mt19937 rng_;
    float time_ = 0;
    CombatTuning tuning_;
};

}  // namespace canaveral
