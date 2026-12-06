#include "skirmish.h"

#include "balance.h"
#include "loot.h"

#include <algorithm>
#include <cstdio>

#include "loadout.h"
#include "noise.h"
#include "pathing.h"

namespace canaveral {

Skirmish::Skirmish(const LevelElevation& level, Factions factions, unsigned seed)
    : level_(level), factions_(std::move(factions)), rng_(seed) {}

int Skirmish::add(const Critter& c) {
    // Room ahead, so a robot built mid-fight (Engineering) doesn't move the critters a running action holds.
    if (critters_.capacity() < 256) critters_.reserve(256);
    critters_.push_back(c);
    if (critters_.back().home < 0) critters_.back().home = c.tile;
    moveTimer_.push_back(0);
    return int(critters_.size()) - 1;
}

void Skirmish::say(const std::string& s) { log_.push_back({time_, s}); }

void Skirmish::bark(const Critter& c, const MessageRange FalloutAiPacket::*which) {
    if (!barks_ || c.falloutPacket < 0) return;
    const FalloutAiPacket* p = barks_->byNumber(c.falloutPacket);
    if (!p) return;
    std::uniform_int_distribution<int> d(1, 100);
    if (d(rng_) > 15) return;  // Fallout's usual chance of a combat line
    const std::string s = barks_->line(p->*which, rng_);
    if (s.empty()) return;
    say(c.name + ": \"" + s + "\"");
    log_.back().speaker = int(&c - critters_.data());
    log_.back().spoken = s;
}

static void animate(Critter& c, int animation) {
    c.animation = animation;
    c.animationTime = 0;
}

bool Skirmish::occupied(int tile, int except) const {
    for (size_t j = 0; j < critters_.size(); ++j)
        if (int(j) != except && critters_[j].alive() && critters_[j].tile == tile) return true;
    return false;
}

int Skirmish::sidesStanding() const {
    std::vector<int> sides;
    for (const Critter& c : critters_)
        if (c.fighting() && std::find(sides.begin(), sides.end(), c.faction) == sides.end())
            sides.push_back(c.faction);
    // Sides that aren't hostile to anyone left don't count as still fighting.
    int fighting = 0;
    for (int a : sides) {
        bool hasEnemy = false;
        for (int b : sides) hasEnemy |= factions_.hostile(a, b);
        fighting += hasEnemy;
    }
    return fighting;
}

void Skirmish::noise(int tile, NoiseKind kind) {
    std::vector<Listener> ls;
    for (Critter& c : critters_)
        if (c.alive() && !c.escaped()) ls.push_back({c.tile, c.special[Stat::Perception], c.faction, &c.meter});
    broadcastNoise({tile, noiseLoudness(kind)}, &level_, ls);
}

void Skirmish::perceive(int i) {
    Critter& me = critters_[i];
    float best = 0;
    int bestTile = -1;
    std::vector<TargetCandidate> cands(critters_.size());
    for (size_t j = 0; j < critters_.size(); ++j) {
        const Critter& o = critters_[j];
        TargetCandidate& c = cands[j];
        c.faction = o.faction;
        c.hitPoints = o.fighting() ? o.hitPoints : 0;
        c.maxHitPoints = o.maxHitPoints;
        if (int(j) == i || !c.hitPoints || !factions_.hostile(me.faction, o.faction)) continue;
        if ((o.hiddenSeconds > 0 || o.stealthField) && HexGrid().distance(HexGrid().posOf(me.tile), HexGrid().posOf(o.tile)) > 1) {
            c.hitPoints = 0;  // out of sight in the smoke or the field: not a target
            continue;
        }
        Target tgt{o.tile, o.sneaking, 0, moveTimer_[j] > 0};
        if (o.sneaking) {
            tgt.sneakSkill = baseSkill(Skill::Sneak, o.special) + o.sneakBonus + o.mods.allSkills;
            if (light_ && light_->at(o.tile) < kLightMax / 2) tgt.sneakSkill += o.mods.sneakInDarkness;
            if (o.mods.silentRunning) tgt.moving = false;
        }
        const float v = visibility({me.tile, me.facing, me.special[Stat::Perception], me.mods.ambientLight}, tgt, &level_,
                                   light_);
        HexGrid g;
        c.distance = g.distance(g.posOf(me.tile), g.posOf(o.tile));
        c.visible = v > 0;
        c.attackingMe = me.lastAttacker == int(j);
        c.damageDealtToMe = c.attackingMe ? me.damageTaken : 0;
        c.current = me.target == int(j);
        const int lead = me.packet.leader;
        c.attackingLeader = lead >= 0 && lead < int(critters_.size()) && (o.target == lead || critters_[size_t(lead)].lastAttacker == int(j));
        c.strength = std::min(100, o.hitPoints + 2 * (o.weapon.minDamage + o.weapon.maxDamage));
        if (v > best) {
            best = v;
            bestTile = o.tile;
        }
    }
    me.meter.update(kTick, best, bestTile);
    me.sinceSeen = best > 0 ? 0 : me.sinceSeen + kTick;
    const int t = chooseTarget(factions_, me.faction, cands, int(me.packet.attackWho));
    if (t >= 0) me.target = t;
    else if (me.target >= 0 && cands[size_t(me.target)].hitPoints == 0) me.target = -1;  // lost it (hidden)
    else if (me.target >= 0 && !critters_[me.target].alive()) me.target = -1;
}

void Skirmish::stepToward(int i, int tile, bool away) {
    Critter& me = critters_[i];
    if (moveTimer_[i] > 0 || tile < 0) return;
    HexGrid g;
    int next = -1;
    if (away) {
        // The open neighbour farthest from the threat.
        int bestD = -1;
        for (int d = 0; d < kHexDirCount; ++d) {
            const HexPos p = g.neighbor(g.posOf(me.tile), static_cast<HexDir>(d));
            if (!g.contains(p)) continue;
            const int t = g.tileOf(p);
            if ((level_.block[t] & kBlockMove) || occupied(t, i)) continue;
            const int dist = g.distance(p, g.posOf(tile));
            if (dist > bestD) {
                bestD = dist;
                next = t;
            }
        }
    } else {
        const auto path = findPath(level_, me.tile, tile, 200, [&](int t) { return occupied(t, i); }, true, true);
        if (!path.empty()) next = path.front();
        // Someone standing on the next hex: a sidestep that keeps us as close to the goal, else wait for them.
        if (next >= 0 && occupied(next, i)) {
            int best = -1, bestD = 1 << 30;
            const int now = g.distance(g.posOf(me.tile), g.posOf(tile));
            for (int d = 0; d < kHexDirCount; ++d) {
                const HexPos p = g.neighbor(g.posOf(me.tile), static_cast<HexDir>(d));
                if (!g.contains(p)) continue;
                const int t = g.tileOf(p);
                if ((level_.block[t] & kBlockMove) || occupied(t, i)) continue;
                const int dd = g.distance(p, g.posOf(tile));
                if (dd <= now && dd < bestD) bestD = dd, best = t;
            }
            next = best;
        }
    }
    if (next < 0 || occupied(next, i)) return;
    me.facing = g.direction(g.posOf(me.tile), g.posOf(next));
    me.fromTile = me.tile;
    me.tile = next;
    me.lastMoved = time_;
    const bool run = me.running && !me.sneaking && !(me.maxStamina > 0 && me.exhausted);
    moveTimer_[i] = me.secondsPerHex * (run ? Critter::kRunShare : 1.0f) * (me.slowSeconds > 0 ? 2.0f : 1.0f) *
                    (me.hasteSeconds > 0 ? 0.6f : 1.0f);
    me.stepTime = me.stepLeft = moveTimer_[i];
    {
        const ScreenPos a = g.centerOnScreen(g.posOf(me.fromTile)), b = g.centerOnScreen(g.posOf(me.tile));
        me.travelled += std::sqrt(float((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)));
    }
    if (run && me.maxStamina > 0) {
        me.stamina = std::max(0.0f, me.stamina - me.stepTime * 9.0f);  // nine points a second of running
        if (me.stamina <= 0) me.exhausted = true;
    }
    const int moving = run ? 19 : 1;  // Fallout's running (AT) or walking (AB)
    if (me.animation != moving) animate(me, moving);
    NoiseKind step = away || run ? NoiseKind::Run : NoiseKind::Step;
    if (me.sneaking && (!away || me.mods.silentRunning)) step = NoiseKind::SneakStep;
    noise(me.tile, step);
}

void Skirmish::hurt(int victim, int attacker, int damage) {
    Critter& v = critters_[victim];
    v.hitPoints -= damage;
    // Life Saving and Auto Stim (Fallout 76 armour): once a fight each.
    if (v.hitPoints <= 0 && v.gear[Property::LifeSaving] && !v.lifeSavingUsed && !nonLethal_) {
        v.lifeSavingUsed = true;
        v.hitPoints = std::max(1, v.maxHitPoints * v.gear[Property::LifeSaving] / 100);
        say("  " + v.name + "'s armour saves a life");
    }
    if (v.hitPoints > 0 && v.hitPoints * 4 < v.maxHitPoints && v.gear[Property::AutoStim] && !v.autoStimUsed) {
        v.autoStimUsed = true;
        v.hitPoints = std::min(v.maxHitPoints, v.hitPoints + v.maxHitPoints * v.gear[Property::AutoStim] / 100);
        say("  " + v.name + "'s armour injects a stimpak");
    }
    // A legendary enemy mutates once it is badly hurt (Fallout 4): it heals and fights harder.
    if (v.canMutate && v.hitPoints > 0 && v.hitPoints * 2 < v.maxHitPoints) {
        v.canMutate = false;
        v.hitPoints = v.maxHitPoints;
        v.weapon.loot.add(Property::EnhancedDamage, 50, 50);
        say(v.name + " mutates!");
    }
    if (nonLethal_ && v.hitPoints <= 0) {
        v.hitPoints = 1;
        v.beaten = true;
        animate(v, 20);  // down
        if (attacker >= 0 && v.experience > 0) {
            critters_[attacker].experienceEarned += v.experience;
            say(v.name + " is beaten (" + critters_[attacker].name + " earns " + std::to_string(v.experience) + " XP)");
        } else {
            say(v.name + " is beaten");
        }
        return;
    }
    v.lastAttacker = attacker;
    v.damageTaken += damage;
    if (attacker >= 0 && factions_.provoke(critters_[attacker].faction, v.faction))
        say(factions_.name(v.faction) + " turn hostile to " + factions_.name(critters_[attacker].faction));
    if (v.alive()) {
        if (attacker >= 0) v.meter.alarm(critters_[attacker].tile);
        if (staggers(tuning_, damage, v.maxHitPoints)) {
            // Faster hit recovery shortens it (Diablo II's FHR).
            v.stagger = tuning_.staggerSeconds * (100 - std::clamp(v.gear[Property::FasterHitRecovery], 0, 80)) / 100.0f;
            animate(v, 14);  // hit from the front
        }
    } else {
        animate(v, 20);  // falls back, dead
        // What it carried falls where it fell.
        for (auto& [pid, n] : v.inventory)
            if (n > 0) ground_.push_back({v.tile, pid, n});
        v.inventory.clear();
        if (onDeath_) onDeath_(*this, v, attacker);
        // Fire Enchanted: the body bursts into flame.
        if (v.deathBurst > 0) {
            const int burst = v.deathBurst, at = v.tile, side = v.faction;
            v.deathBurst = 0;
            HexGrid g;
            for (size_t j = 0; j < critters_.size(); ++j) {
                Critter& n = critters_[j];
                if (int(j) == victim || !n.alive() || n.escaped() || n.faction == side ||
                    g.distance(g.posOf(n.tile), g.posOf(at)) > 1)
                    continue;
                const int fire = int(DamageType::Fire);
                const int dmg = std::max(0, burst - n.threshold[fire]) * (100 - std::clamp(n.resistance[fire], 0, 90)) / 100;
                if (dmg <= 0) continue;
                say("  the corpse bursts into flame on " + n.name + " for " + std::to_string(dmg));
                hurt(int(j), victim, dmg);
            }
        }
        // Life after each kill.
        if (attacker >= 0 && attacker != victim) {
            Critter& k = critters_[size_t(attacker)];
            const int heal = k.weapon.loot[Property::LifeAfterKill] + k.gear[Property::LifeAfterKill];
            if (heal > 0 && k.alive()) k.hitPoints = std::min(k.maxHitPoints, k.hitPoints + heal);
        }
        if (attacker >= 0 && v.experience > 0 && factions_.hostile(critters_[attacker].faction, v.faction) &&
            critters_[attacker].faction != v.faction) {
            // Diablo II's experience: less for monsters far below (or far above) the killer's level.
            const Critter& k = critters_[attacker];
            const int xp = k.character ? std::max(1, int(v.experience * experienceFactor(k.level, v.level) + 0.5f))
                                       : v.experience;
            critters_[attacker].experienceEarned += xp;
            say(v.name + " dies (" + critters_[attacker].name + " earns " + std::to_string(xp) + " XP)");
        } else {
            say(v.name + " dies");
        }
    }
}

namespace {
using P = Property;

// Fallout's kill types to the kinds gear names.
P vsProperty(CreatureKind k) {
    switch (k) {
        case CreatureKind::Human: return P::VsHumans;
        case CreatureKind::Mutant: return P::VsMutants;
        case CreatureKind::Ghoul: return P::VsGhouls;
        case CreatureKind::Robot: return P::VsRobots;
        case CreatureKind::Animal: return P::VsAnimals;
        case CreatureKind::Insect: return P::VsInsects;
        case CreatureKind::Alien: return P::VsAliens;
        case CreatureKind::Plant: break;
    }
    return P::Count;
}
P reduceProperty(CreatureKind k) {
    const P v = vsProperty(k);
    return v == P::Count ? P::Count : P(int(P::ReduceVsHumans) + (int(v) - int(P::VsHumans)));
}
int gearValue(const LootStats& s, P p) { return p == P::Count ? 0 : s[p]; }
}  // namespace

CreatureKind creatureKindFromKillType(int killType) {
    switch (killType) {
        case 0: case 1: case 2: return CreatureKind::Human;          // men, women, children
        case 3: case 8: case 9: return CreatureKind::Mutant;         // super mutants, floaters, centaurs
        case 4: return CreatureKind::Ghoul;
        case 10: return CreatureKind::Robot;
        case 6: case 12: case 17: return CreatureKind::Insect;       // radscorpions, mantises, ants
        case 16: return CreatureKind::Alien;                         // wanamingos
        case 14: return CreatureKind::Plant;
        default: return CreatureKind::Animal;                        // brahmin, rats, dogs, deathclaws, geckos
    }
}

int Skirmish::rollRange(int lo, int hi) { return std::uniform_int_distribution<int>(std::min(lo, hi), std::max(lo, hi))(rng_); }

// The target's armour against a hit, after its threshold and resistance: Diablo II's damage reduced, Fallout 4's
// legendary armour (less from a kind of attacker, while moving or still, at low life, in the dark).
int Skirmish::mitigate(int victim, int attacker, int dmg) {
    Critter& v = critters_[size_t(victim)];
    if (dmg <= 0) return 0;
    const LootStats& gs = v.gear;
    int pct = 0;
    if (attacker >= 0) pct += gearValue(gs, reduceProperty(critters_[size_t(attacker)].kind));
    const bool moving = time_ - v.lastMoved < 0.6f;
    pct += moving ? gs[P::Cavaliers] : gs[P::Sentinels];
    const float life = v.maxHitPoints > 0 ? float(std::max(0, v.hitPoints)) / v.maxHitPoints : 1.0f;
    pct += int(gs[P::Bolstering] * (1.0f - life)) + int(gs[P::Vanguards] * life);
    if (life <= 0.2f) pct += gs[P::Martyrs];
    if (light_ && light_->at(v.tile) < kLightMax / 2) pct += gs[P::NocturnalArmor];
    if (v.braced) pct += 30;  // Brace (Heavy Weapons)
    if (const int r = auraOn(victim, &Critter::inspire)) pct += 15 + r / 20;  // Inspire (Leadership)
    dmg = dmg * (100 - std::clamp(pct, 0, 75)) / 100;
    return std::max(dmg > 0 ? 1 : 0, dmg - gs[P::DamageReduced]);
}

// A bleed, burn or poison: the damage spread over `seconds`, adding to what is already running.
void Skirmish::afflict(int victim, int damage, float seconds) {
    if (damage <= 0 || seconds <= 0) return;
    Critter& v = critters_[size_t(victim)];
    v.dotPerSecond = (v.dotPerSecond * v.dotSeconds + damage) / std::max(seconds, v.dotSeconds);
    v.dotSeconds = std::max(seconds, v.dotSeconds);
}

int Skirmish::auraOn(int who, bool Critter::*aura) const {
    HexGrid g;
    const Critter& w = critters_[size_t(who)];
    int best = 0;
    for (const Critter& c : critters_)
        if (c.*aura && c.fighting() && c.faction == w.faction && g.distance(g.posOf(c.tile), g.posOf(w.tile)) <= 4)
            best = std::max(best, c.linePercent[size_t(SkillLine::Leadership)]);
    return best;
}

bool Skirmish::summon(int i, AbilityId kind) {
    HexGrid g;
    const Critter& me = critters_[size_t(i)];
    // Room beside the builder.
    int at = -1;
    for (int r = 1; r <= 2 && at < 0; ++r)
        for (int k = 0; k < kHexDirCount && at < 0; ++k) {
            const HexPos p = g.step(g.posOf(me.tile), static_cast<HexDir>(k), r);
            if (!g.contains(p)) continue;
            const int t = g.tileOf(p);
            if (!(level_.block[size_t(t)] & kBlockMove) && !occupied(t, -1)) at = t;
        }
    if (at < 0) return false;
    // One of each robot (two turrets): the oldest of the kind breaks down.
    int count = 0, oldest = -1;
    for (size_t k = 0; k < critters_.size(); ++k) {
        const Critter& c = critters_[k];
        if (c.summoner == i && c.summonKind == kind && c.fighting()) {
            ++count;
            if (oldest < 0) oldest = int(k);
        }
    }
    if (count >= (kind == AbilityId::DeployTurret ? 2 : 1)) {
        critters_[size_t(oldest)].tile = -1;
        say("  " + critters_[size_t(oldest)].name + " breaks down");
    }
    const int lvl = std::max(1, me.level), pct = me.linePercent[size_t(SkillLine::Engineering)];
    const int bonus = abilityBonusPercent(ability(kind), pct);
    Critter c;
    c.faction = me.faction;
    c.tile = at;
    c.level = lvl;
    c.kind = CreatureKind::Robot;
    c.character = true;  // on the player's side, as a companion
    c.summoner = i;
    c.summonKind = kind;
    c.meter = me.meter;
    c.packet.fleeAtHealthPercent = 0;
    c.packet.fleesWhenOutmatched = false;
    c.packet.leader = i;
    c.packet.distance = CompanionDistance::StayClose;
    c.special = me.special;
    int hp = 40, armour = 10;
    switch (kind) {
        case AbilityId::DeployTurret:
            c.name = "Turret";
            hp = 30 + 8 * lvl;
            c.weapon = {"Turret Gun", 5, 12, 10, true, 0.5f, Skill::SmallGuns};
            c.secondsPerHex = 999;
            c.packet.distance = CompanionDistance::Stay;
            c.lifeSeconds = 30.0f + bonus / 2.0f;
            break;
        case AbilityId::Eyebot:
            c.name = "Eyebot";
            hp = 15 + 3 * lvl;
            c.weapon = {"Eyebot Laser", 2, 6, 8, true, 1.0f, Skill::EnergyWeapons, DamageType::Laser};
            c.secondsPerHex = 0.25f;
            c.packet.preferredRange = 6;
            break;
        case AbilityId::MisterHandy:
            c.name = "Mister Handy";
            hp = 40 + 8 * lvl;
            c.weapon = {"Handy Flamer", 6, 14, 2, true, 1.0f, Skill::BigGuns, DamageType::Fire};
            c.packet.preferredRange = 2;
            break;
        case AbilityId::Protectron:
            c.name = "Protectron";
            hp = 80 + 15 * lvl;
            armour = 40;
            c.weapon = {"Protectron Laser", 4, 10, 6, true, 1.2f, Skill::EnergyWeapons, DamageType::Laser};
            c.secondsPerHex = 0.6f;
            c.packet.preferredRange = 4;
            break;
        case AbilityId::Assaultron:
            c.name = "Assaultron";
            hp = 60 + 10 * lvl;
            armour = 25;
            c.weapon = {"Assaultron Claws", 12, 25, 1, false, 0.8f, Skill::Melee};
            c.secondsPerHex = 0.25f;
            c.packet.distance = CompanionDistance::Charge;
            break;
        default:  // Sentry Bot
            c.name = "Sentry Bot";
            hp = 150 + 20 * lvl;
            armour = 50;
            c.weapon = {"Sentry Minigun", 8, 14, 10, true, 0.3f, Skill::BigGuns};
            c.secondsPerHex = 0.5f;
            c.packet.preferredRange = 6;
            break;
    }
    c.maxHitPoints = c.hitPoints = hp * (100 + 2 * bonus) / 100;
    c.weapon.minDamage = c.weapon.minDamage * (100 + bonus) / 100;
    c.weapon.maxDamage = c.weapon.maxDamage * (100 + bonus) / 100;
    c.armorClass = armour + lvl;
    c.training[size_t(c.weapon.skill)] = 50 + pct / 2;
    c.resistance[size_t(DamageType::Normal)] = armour / 2;
    say("  " + me.name + " builds a " + c.name);
    add(c);
    return true;
}

std::pair<AbilityId, int> Skirmish::chooseSupport(int i) const {
    const Critter& me = critters_[size_t(i)];
    const std::pair<AbilityId, int> none{AbilityId::Count, -1};
    if (me.abilities.empty()) return none;
    HexGrid g;
    auto has = [&](AbilityId a) {
        return std::find(me.abilities.begin(), me.abilities.end(), a) != me.abilities.end() && me.ap >= ability(a).apCost;
    };
    // Companions near (itself included), the fallen among them, the hurt and the afflicted; foes near.
    int fallen = -1, worst = -1, hurtNear = 0, afflicted = 0, friends = 0, scarable = 0, foesNear = 0;
    float worstLife = 1.0f;
    for (size_t k = 0; k < critters_.size(); ++k) {
        const Critter& c = critters_[k];
        if (c.escaped()) continue;
        const int d = g.distance(g.posOf(me.tile), g.posOf(c.tile));
        if (factions_.hostile(me.faction, c.faction)) {
            if (!c.fighting()) continue;
            foesNear += d <= 5;
            scarable += d <= 5 && !c.character && c.elite < 2 && (c.level < me.level || c.hitPoints * 3 < c.maxHitPoints);
            continue;
        }
        if (c.faction != me.faction) continue;
        if ((!c.alive() || c.beaten) && c.character && d <= 3) fallen = int(k);
        if (!c.fighting()) continue;
        friends += d <= 6;
        const float life = c.maxHitPoints > 0 ? float(c.hitPoints) / c.maxHitPoints : 1.0f;
        if (d <= 3 && life < 0.7f) ++hurtNear;
        if (d <= 3 && (c.poisonSeconds > 0 || c.dotSeconds > 1.0f)) ++afflicted;
        if (d <= 1 && life < worstLife) worstLife = life, worst = int(k);
    }
    if (fallen >= 0 && has(AbilityId::Revive)) return {AbilityId::Revive, fallen};
    if (hurtNear >= 2 && has(AbilityId::StimBurst)) return {AbilityId::StimBurst, i};
    if (worst >= 0 && worstLife < 0.5f && has(AbilityId::FieldDressing)) return {AbilityId::FieldDressing, worst};
    if (afflicted >= 1 && has(AbilityId::Purge)) return {AbilityId::Purge, i};
    if (foesNear == 0) return none;
    // Engineering: the robots that aren't out yet, the biggest first; a mend when they're hurt.
    int robotHurt = 0, turrets = 0;
    std::array<bool, size_t(AbilityId::Count)> out{};
    for (const Critter& c : critters_)
        if (c.summoner == i && c.fighting()) {
            out[size_t(c.summonKind)] = true;
            turrets += c.summonKind == AbilityId::DeployTurret;
            robotHurt += c.hitPoints * 2 < c.maxHitPoints;
        }
    if (robotHurt >= 1 && has(AbilityId::FieldRepair)) return {AbilityId::FieldRepair, i};
    for (AbilityId k : {AbilityId::SentryBot, AbilityId::Assaultron, AbilityId::Protectron, AbilityId::MisterHandy,
                        AbilityId::Eyebot})
        if (!out[size_t(k)] && has(k)) return {k, i};
    if (turrets < 2 && has(AbilityId::DeployTurret)) return {AbilityId::DeployTurret, i};
    // Infiltration and Survival.
    if (me.ap > me.maxAp * 0.6f && has(AbilityId::PoisonBlade) && !me.poisonBlade) return {AbilityId::PoisonBlade, i};
    if (me.ap > me.maxAp * 0.6f && has(AbilityId::PackLeader) && !me.packLeader) {
        bool beasts = false;
        for (const Critter& c : critters_) beasts |= c.summoner == i && c.fighting();
        if (beasts) return {AbilityId::PackLeader, i};
    }
    if (me.target >= 0) {
        const Critter& t = critters_[size_t(me.target)];
        const int d = g.distance(g.posOf(me.tile), g.posOf(t.tile));
        bool tamed = false;
        for (const Critter& c : critters_) tamed |= c.summoner == i && c.summonKind == AbilityId::Tame && c.fighting();
        if (!tamed && t.kind == CreatureKind::Animal && t.elite == 0 && t.level <= me.level && has(AbilityId::Tame))
            return {AbilityId::Tame, me.target};
        if (t.elite < 2 && t.hitPoints * 2 <= t.maxHitPoints && t.hitPoints > 20 && has(AbilityId::MysteriousStranger))
            return {AbilityId::MysteriousStranger, me.target};
        if (t.doomedSeconds <= 0 && t.maxHitPoints >= me.maxHitPoints && has(AbilityId::MarkForDeath)) return {AbilityId::MarkForDeath, me.target};
        if (me.hitPoints * 3 < me.maxHitPoints && has(AbilityId::SmokeBomb) && me.hiddenSeconds <= 0) return {AbilityId::SmokeBomb, i};
        if (d <= 2 && t.stagger <= 0 && !me.weapon.ranged && has(AbilityId::Snare)) return {AbilityId::Snare, me.target};
        if (d == 1 && t.kind == CreatureKind::Human && has(AbilityId::Pickpocket) && me.stimpaks < 3) return {AbilityId::Pickpocket, me.target};
        if (!me.weapon.ranged && d >= 2 && d <= 6 && has(AbilityId::ShadowStep)) return {AbilityId::ShadowStep, me.target};
        if (d <= std::max(1, me.weapon.range) && has(AbilityId::SneakAttack)) return {AbilityId::SneakAttack, me.target};
    }
    // Science: robots turned or burst, a big foe scanned, crowds irradiated or confused, a jump out of a melee.
    if (me.target >= 0) {
        const Critter& t = critters_[size_t(me.target)];
        int adjacent = 0, nearMe = 0, nearTarget = 0;
        for (size_t k = 0; k < critters_.size(); ++k) {
            const Critter& o = critters_[k];
            if (!o.fighting() || !factions_.hostile(me.faction, o.faction)) continue;
            const int d = g.distance(g.posOf(me.tile), g.posOf(o.tile));
            adjacent += d <= 1;
            nearMe += d <= 3 && o.kind != CreatureKind::Robot;
            nearTarget += g.distance(g.posOf(t.tile), g.posOf(o.tile)) <= 1;
        }
        if (t.kind == CreatureKind::Robot && t.elite < 2 && has(AbilityId::Hack)) return {AbilityId::Hack, me.target};
        if (t.kind == CreatureKind::Robot && has(AbilityId::Overload)) return {AbilityId::Overload, me.target};
        if (me.weapon.ranged && adjacent >= 1 && has(AbilityId::Teleport)) return {AbilityId::Teleport, me.target};
        if (nearTarget >= 3 && has(AbilityId::NeuralDisruptor)) return {AbilityId::NeuralDisruptor, me.target};
        if (nearMe >= 2 && has(AbilityId::RadPulse)) return {AbilityId::RadPulse, i};
        if (t.scannedSeconds <= 0 && t.maxHitPoints >= me.maxHitPoints / 2 && has(AbilityId::Scan)) return {AbilityId::Scan, me.target};
    }
    if (me.ap > me.maxAp * 0.6f && has(AbilityId::Rally) && !me.rally && auraOn(i, &Critter::rally) == 0)
        return {AbilityId::Rally, i};
    if (me.ap > me.maxAp * 0.6f && has(AbilityId::Inspire) && !me.inspire && auraOn(i, &Critter::inspire) == 0)
        return {AbilityId::Inspire, i};
    if (friends >= 3 && has(AbilityId::CommandersCall) && me.hasteSeconds <= 0) return {AbilityId::CommandersCall, i};
    if (scarable >= 2 && has(AbilityId::Intimidate)) return {AbilityId::Intimidate, i};
    if (me.target >= 0 && has(AbilityId::Persuade)) {
        const Critter& t = critters_[size_t(me.target)];
        if (!t.character && t.elite == 0 && t.level <= me.level && foesNear >= 2) return {AbilityId::Persuade, me.target};
    }
    if (me.adrenalineSeconds <= 0 && me.weakSeconds <= 0 && me.target >= 0 && has(AbilityId::AdrenalineShot) &&
        critters_[size_t(me.target)].maxHitPoints >= me.maxHitPoints)
        return {AbilityId::AdrenalineShot, i};
    return none;
}

AbilityId Skirmish::chooseAbility(int i) const {
    const Critter& me = critters_[size_t(i)];
    if (me.abilities.empty() || me.target < 0) return AbilityId::Count;
    HexGrid g;
    const Critter& t = critters_[size_t(me.target)];
    auto has = [&](AbilityId a) {
        return std::find(me.abilities.begin(), me.abilities.end(), a) != me.abilities.end() &&
               me.ap >= ability(a).apCost;
    };
    // Foes in reach, and those near the target.
    int inReach = 0, nearTarget = 0;
    for (size_t k = 0; k < critters_.size(); ++k) {
        const Critter& o = critters_[k];
        if (int(k) == i || !o.fighting() || !factions_.hostile(me.faction, o.faction)) continue;
        if (g.distance(g.posOf(me.tile), g.posOf(o.tile)) <= me.weapon.range) ++inReach;
        if (int(k) != me.target && g.distance(g.posOf(t.tile), g.posOf(o.tile)) <= 4) ++nearTarget;
    }
    const int dist = g.distance(g.posOf(me.tile), g.posOf(t.tile));
    if (!me.weapon.ranged && me.weapon.skill == Skill::Melee) {
        int adjacent = 0;
        for (size_t k = 0; k < critters_.size(); ++k) {
            const Critter& o = critters_[k];
            if (int(k) != i && o.fighting() && factions_.hostile(me.faction, o.faction) &&
                g.distance(g.posOf(me.tile), g.posOf(o.tile)) <= 2)
                adjacent += g.distance(g.posOf(me.tile), g.posOf(o.tile)) <= 1 ? 10 : 1;
        }
        if (dist > 1) return has(AbilityId::Charge) ? AbilityId::Charge : AbilityId::Count;
        if (t.hitPoints * 5 < t.maxHitPoints && has(AbilityId::Execute)) return AbilityId::Execute;
        if (adjacent >= 12 && has(AbilityId::Whirlwind)) return AbilityId::Whirlwind;
        if (adjacent >= 20 && has(AbilityId::Cleave)) return AbilityId::Cleave;
        if (t.hitPoints * 2 > t.maxHitPoints && t.dotSeconds <= 0 && has(AbilityId::Rend)) return AbilityId::Rend;
        if (has(AbilityId::PowerSwing)) return AbilityId::PowerSwing;
        return AbilityId::Count;
    }
    if (!me.weapon.ranged && me.weapon.skill == Skill::Unarmed) {
        if (dist > 1) return AbilityId::Count;
        int close = 0;
        for (size_t k = 0; k < critters_.size(); ++k) {
            const Critter& o = critters_[k];
            if (int(k) != i && o.fighting() && factions_.hostile(me.faction, o.faction) &&
                g.distance(g.posOf(me.tile), g.posOf(o.tile)) <= 2)
                ++close;
        }
        if (close >= 3 && has(AbilityId::GroundPound)) return AbilityId::GroundPound;
        if (t.stagger <= 0 && t.hitPoints * 2 > t.maxHitPoints && has(AbilityId::ParalyzingPalm)) return AbilityId::ParalyzingPalm;
        if (has(AbilityId::IronFist)) return AbilityId::IronFist;
        if (has(AbilityId::Combo)) return AbilityId::Combo;
        if (has(AbilityId::Haymaker)) return AbilityId::Haymaker;
        return AbilityId::Count;
    }
    // Foes bunched round the target (for blasts), and whether a mine of ours waits near a foe.
    int bunched = 0;
    for (size_t k = 0; k < critters_.size(); ++k) {
        const Critter& o = critters_[k];
        if (int(k) != me.target && o.fighting() && factions_.hostile(me.faction, o.faction) &&
            g.distance(g.posOf(t.tile), g.posOf(o.tile)) <= 1)
            ++bunched;
    }
    bool mineReady = false;
    for (const Mine& m : mines_)
        if (m.owner == i)
            for (const Critter& o : critters_)
                mineReady |= o.fighting() && factions_.hostile(me.faction, o.faction) &&
                             g.distance(g.posOf(o.tile), g.posOf(m.tile)) <= 2;
    // Demolitions, whatever is in hand: when it pays.
    if (mineReady && has(AbilityId::RemoteDetonation)) return AbilityId::RemoteDetonation;
    if (bunched >= 2 && has(AbilityId::ClusterBomb)) return AbilityId::ClusterBomb;
    if (inReach >= 3 && dist <= 4 && has(AbilityId::KnifeFan)) return AbilityId::KnifeFan;
    if (bunched >= 1 && t.dotSeconds <= 0 && has(AbilityId::Molotov)) return AbilityId::Molotov;
    if (bunched >= 1 && has(AbilityId::FragToss) && me.weapon.skill == Skill::Throwing) return AbilityId::FragToss;
    if (dist >= 4 && dist <= 8 && t.weapon.range <= 1 && has(AbilityId::PlasmaMine)) return AbilityId::PlasmaMine;
    if (dist >= 4 && dist <= 8 && t.weapon.range <= 1 && has(AbilityId::MineField)) return AbilityId::MineField;
    if (me.weapon.ranged && me.weapon.skill == Skill::EnergyWeapons) {
        int robots = 0, near4 = 0;
        for (size_t k = 0; k < critters_.size(); ++k) {
            const Critter& o = critters_[k];
            if (int(k) == i || !o.fighting() || !factions_.hostile(me.faction, o.faction)) continue;
            robots += o.kind == CreatureKind::Robot && g.distance(g.posOf(t.tile), g.posOf(o.tile)) <= 3;
            near4 += g.distance(g.posOf(me.tile), g.posOf(o.tile)) <= 4;
        }
        if (near4 >= 3 && has(AbilityId::StaticField)) return AbilityId::StaticField;
        if (robots >= 1 && has(AbilityId::EmpPulse)) return AbilityId::EmpPulse;
        if (bunched >= 1 && has(AbilityId::PlasmaSplash)) return AbilityId::PlasmaSplash;
        if (nearTarget >= 1 && has(AbilityId::Arc)) return AbilityId::Arc;
        if (nearTarget >= 1 && has(AbilityId::BeamSweep)) return AbilityId::BeamSweep;
        if (has(AbilityId::Overcharge)) return AbilityId::Overcharge;
        return AbilityId::Count;
    }
    if (me.weapon.skill == Skill::BigGuns) {
        if (bunched + nearTarget >= 4 && has(AbilityId::MiniNuke)) return AbilityId::MiniNuke;
        if (nearTarget >= 2 && has(AbilityId::RocketVolley)) return AbilityId::RocketVolley;
        if (inReach >= 3 && has(AbilityId::SuppressingFire)) return AbilityId::SuppressingFire;
        if (bunched >= 1 && has(AbilityId::FlameWall)) return AbilityId::FlameWall;
        return AbilityId::Count;
    }
    if (inReach >= 3 && has(AbilityId::FanTheHammer)) return AbilityId::FanTheHammer;
    if (nearTarget >= 1 && has(AbilityId::Ricochet)) return AbilityId::Ricochet;
    if (nearTarget >= 1 && has(AbilityId::PenetratingRound)) return AbilityId::PenetratingRound;
    if (t.slowSeconds <= 0 && t.hitPoints * 2 > t.maxHitPoints && t.maxHitPoints > me.maxHitPoints / 2 &&
        has(AbilityId::Kneecap))
        return AbilityId::Kneecap;
    if (has(AbilityId::BurstFire)) return AbilityId::BurstFire;
    if (has(AbilityId::AimedShot)) return AbilityId::AimedShot;
    return AbilityId::Count;
}

bool Skirmish::useAbility(int i, AbilityId id, int target) {
    Critter& me = critters_[size_t(i)];
    if (target < 0 || std::find(me.abilities.begin(), me.abilities.end(), id) == me.abilities.end()) return false;
    const Ability& a = ability(id);
    if (a.passive || me.ap < a.apCost) return false;
    // A gun's abilities need a gun in hand.
    if (a.line == SkillLine::Guns && (me.weapon.skill != Skill::SmallGuns || !me.weapon.ranged)) return false;
    if (a.line == SkillLine::Melee && (me.weapon.skill != Skill::Melee || me.weapon.ranged)) return false;
    if (a.line == SkillLine::Unarmed && (me.weapon.skill != Skill::Unarmed || me.weapon.ranged)) return false;
    if (a.line == SkillLine::EnergyWeapons && (me.weapon.skill != Skill::EnergyWeapons || !me.weapon.ranged)) return false;
    if (a.line == SkillLine::HeavyWeapons && me.weapon.skill != Skill::BigGuns) return false;
    HexGrid g;
    const int bonus = abilityBonusPercent(a, me.linePercent[size_t(a.line)]);
    auto shoot = [&](int t, int damagePercent, int arPercent, int timePercent) {
        abilityDamage_ = damagePercent * (100 + bonus) / 100;
        abilityAr_ = arPercent;
        abilityTime_ = timePercent;
        if (critters_[size_t(t)].fighting()) attack(i, t);
        abilityDamage_ = 100, abilityAr_ = 0, abilityTime_ = 100;
    };
    // A blow with extra properties for this one attack (the weapon's own come back after).
    auto strikeWith = [&](int t, int damagePercent, int arPercent, int timePercent, auto extra) {
        const LootStats saved = me.weapon.loot;
        extra(me.weapon.loot);
        shoot(t, damagePercent, arPercent, timePercent);
        critters_[size_t(i)].weapon.loot = saved;
    };
    auto hostileFoes = [&](auto pred) {
        std::vector<int> out;
        for (size_t k = 0; k < critters_.size(); ++k) {
            const Critter& o = critters_[k];
            if (int(k) != i && o.fighting() && factions_.hostile(me.faction, o.faction) && pred(int(k), o))
                out.push_back(int(k));
        }
        return out;
    };
    me.ap -= float(a.apCost);
    say(me.name + " uses " + a.name);
    const int tt = critters_[size_t(target)].tile;
    switch (id) {
        case AbilityId::AimedShot: shoot(target, 200, 50, 150); break;
        case AbilityId::BurstFire:
            for (int k = 0; k < 3; ++k) shoot(target, 60, 0, k == 2 ? 100 : 0);
            break;
        case AbilityId::PenetratingRound: {
            shoot(target, 100, 0, 100);
            // Everyone behind the target in the line of fire, out to the weapon's reach.
            const HexDir d = g.direction(g.posOf(me.tile), g.posOf(tt));
            HexPos p = g.posOf(tt);
            const int left = std::max(0, me.weapon.range - g.distance(g.posOf(me.tile), p));
            for (int k = 0; k < left; ++k) {
                p = g.neighbor(p, d);
                if (!g.contains(p)) break;
                for (int o : hostileFoes([&](int, const Critter& c) { return c.tile == g.tileOf(p); }))
                    shoot(o, 100, 0, 0);
            }
            break;
        }
        case AbilityId::Kneecap:
            shoot(target, 100, 0, 100);
            critters_[size_t(target)].slowSeconds = std::max(critters_[size_t(target)].slowSeconds, 4.0f);
            break;
        case AbilityId::FanTheHammer: {
            std::vector<int> foes = hostileFoes([&](int, const Critter& c) {
                return g.distance(g.posOf(me.tile), g.posOf(c.tile)) <= me.weapon.range;
            });
            std::sort(foes.begin(), foes.end(), [&](int x, int y) {
                return g.distance(g.posOf(me.tile), g.posOf(critters_[size_t(x)].tile)) <
                       g.distance(g.posOf(me.tile), g.posOf(critters_[size_t(y)].tile));
            });
            if (foes.size() > 5) foes.resize(5);
            for (size_t k = 0; k < foes.size(); ++k) shoot(foes[k], 75, 0, k + 1 == foes.size() ? 120 : 0);
            break;
        }
        case AbilityId::Ricochet: {
            shoot(target, 100, 0, 100);
            int from = tt, hops = 0;
            std::vector<int> hit{target};
            while (hops < 2) {
                int best = -1, bestD = 5;
                for (int o : hostileFoes([&](int k, const Critter&) {
                         return std::find(hit.begin(), hit.end(), k) == hit.end();
                     })) {
                    const int dd = g.distance(g.posOf(from), g.posOf(critters_[size_t(o)].tile));
                    if (dd < bestD) bestD = dd, best = o;
                }
                if (best < 0) break;
                shoot(best, 70, 0, 0);
                hit.push_back(best);
                from = critters_[size_t(best)].tile;
                ++hops;
            }
            break;
        }
        case AbilityId::DeadEye: me.deadEye = !me.deadEye; me.ap += float(a.apCost); break;  // drained per second
        case AbilityId::Counter: me.counter = !me.counter; me.ap += float(a.apCost); break;
        case AbilityId::PowerSwing: shoot(target, 250, 30, 150); break;
        case AbilityId::Cleave:
            for (int o : hostileFoes([&](int, const Critter& c) { return g.distance(g.posOf(me.tile), g.posOf(c.tile)) <= 1; }))
                shoot(o, 100, 0, o == target ? 100 : 0);
            break;
        case AbilityId::Charge: {
            // To the free hex next to the target nearest to us, then the blow.
            int best = -1, bestD = 1 << 30;
            for (int d = 0; d < kHexDirCount; ++d) {
                const HexPos p = g.neighbor(g.posOf(tt), static_cast<HexDir>(d));
                if (!g.contains(p) || (level_.block[size_t(g.tileOf(p))] & kBlockMove) || occupied(g.tileOf(p), i)) continue;
                const int dd = g.distance(g.posOf(me.tile), p);
                if (dd < bestD) bestD = dd, best = g.tileOf(p);
            }
            if (best < 0 || g.distance(g.posOf(me.tile), g.posOf(tt)) > 5) {
                me.ap += float(a.apCost);
                return false;
            }
            me.fromTile = me.tile;
            me.tile = best;
            me.stepTime = me.stepLeft = 0.2f;
            me.lastMoved = time_;
            strikeWith(target, 120, 20, 100, [](LootStats& l) { l.add(Property::Knockback, 100, 100); });
            break;
        }
        case AbilityId::Whirlwind:
            for (int o : hostileFoes([&](int, const Critter& c) { return g.distance(g.posOf(me.tile), g.posOf(c.tile)) <= 2; }))
                shoot(o, 80, 0, o == target ? 120 : 0);
            break;
        case AbilityId::Rend:
            strikeWith(target, 100, 0, 100, [](LootStats& l) { l.add(Property::OpenWounds, 100, 100); });
            break;
        case AbilityId::Execute: {
            Critter& o = critters_[size_t(target)];
            if (o.hitPoints * 5 < o.maxHitPoints && o.fighting() && o.elite < 4 /* not the Uber tier (elites.h) */) {
                say("  " + me.name + " executes " + o.name);
                hurt(target, i, o.hitPoints);
                me.cooldown = me.weapon.secondsPerAttack;
            } else {
                shoot(target, 200, 0, 100);
            }
            break;
        }
        case AbilityId::Haymaker:
            strikeWith(target, 200, 0, 100, [](LootStats& l) {
                l.add(Property::Knockback, 100, 100);
                l.add(Property::Staggering, 100, 100);
            });
            break;
        case AbilityId::Combo:
            shoot(target, 60, 0, 0);
            shoot(target, 80, 0, 0);
            shoot(target, 140, 0, 120);
            break;
        case AbilityId::ParalyzingPalm:
            shoot(target, 100, 20, 100);
            if (critters_[size_t(target)].alive()) {
                critters_[size_t(target)].stagger = std::max(critters_[size_t(target)].stagger, 3.0f);
                say("  " + critters_[size_t(target)].name + " is paralysed");
            }
            break;
        case AbilityId::IronFist: {
            const int lvl = std::max(1, me.level);
            strikeWith(target, 100, 0, 100, [&](LootStats& l) {
                l.add(Property::FireDamage, 2 + lvl, 6 + 2 * lvl);
                l.add(Property::ElectricalDamage, 1, 8 + 2 * lvl);
            });
            break;
        }
        case AbilityId::Overcharge:
            strikeWith(target, 200, 0, 120, [](LootStats& l) { l.add(Property::Incendiary, 12, 12); });
            break;
        case AbilityId::BeamSweep: {
            shoot(target, 100, 0, 100);
            const HexDir d = g.direction(g.posOf(me.tile), g.posOf(tt));
            HexPos p = g.posOf(tt);
            for (int k = 0; k < std::max(0, me.weapon.range - g.distance(g.posOf(me.tile), p)); ++k) {
                p = g.neighbor(p, d);
                if (!g.contains(p)) break;
                for (int o : hostileFoes([&](int, const Critter& c) { return c.tile == g.tileOf(p); })) shoot(o, 100, 0, 0);
            }
            break;
        }
        case AbilityId::Arc: {
            const int lvl = std::max(1, me.level);
            auto zap = [&](LootStats& l) { l.add(Property::ElectricalDamage, 1, 6 + 2 * lvl); };
            strikeWith(target, 100, 0, 100, zap);
            int from = tt;
            std::vector<int> hit{target};
            for (int hop = 0; hop < 3; ++hop) {
                int best = -1, bestD = 5;
                for (int o : hostileFoes([&](int k, const Critter&) { return std::find(hit.begin(), hit.end(), k) == hit.end(); })) {
                    const int dd = g.distance(g.posOf(from), g.posOf(critters_[size_t(o)].tile));
                    if (dd < bestD) bestD = dd, best = o;
                }
                if (best < 0) break;
                strikeWith(best, 70, 0, 0, zap);
                hit.push_back(best);
                from = critters_[size_t(best)].tile;
            }
            break;
        }
        case AbilityId::EmpPulse: {
            const int lvl = std::max(1, me.level);
            LootStats emp;
            emp.add(Property::EmpDamage, 10 + 2 * lvl, 25 + 4 * lvl);
            Weapon pulse = me.weapon;
            pulse.minDamage = pulse.maxDamage = 0;
            blast(i, tt, 3, pulse, 100, emp);
            for (int o : hostileFoes([&](int, const Critter& c) {
                     return c.kind == CreatureKind::Robot && g.distance(g.posOf(c.tile), g.posOf(tt)) <= 3;
                 }))
                critters_[size_t(o)].stagger = std::max(critters_[size_t(o)].stagger, 2.0f);
            me.cooldown = me.weapon.secondsPerAttack;
            break;
        }
        case AbilityId::PlasmaSplash: {
            const int lvl = std::max(1, me.level);
            LootStats pl;
            pl.add(Property::PlasmaDamage, 5 + lvl, 15 + 3 * lvl);
            blast(i, tt, 1, me.weapon, 80, pl);
            me.cooldown = me.weapon.secondsPerAttack;
            break;
        }
        case AbilityId::StaticField:
            for (int o : hostileFoes([&](int, const Critter& c) { return g.distance(g.posOf(me.tile), g.posOf(c.tile)) <= 4; })) {
                Critter& c = critters_[size_t(o)];
                const int cut = std::max(1, c.hitPoints / (c.elite >= 2 ? 8 : 4));  // bosses lose less
                say("  static field: " + c.name + " loses " + std::to_string(cut));
                hurt(o, i, cut);
            }
            me.cooldown = me.weapon.secondsPerAttack;
            break;
        case AbilityId::SpinUp: me.spinUp = !me.spinUp; me.ap += float(a.apCost); break;
        case AbilityId::Brace: me.braced = !me.braced; me.ap += float(a.apCost); break;
        case AbilityId::SuppressingFire:
            for (int o : hostileFoes([&](int, const Critter& c) { return g.distance(g.posOf(me.tile), g.posOf(c.tile)) <= me.weapon.range; })) {
                shoot(o, 50, 0, 0);
                Critter& c = critters_[size_t(o)];
                c.slowSeconds = std::max(c.slowSeconds, 3.0f);
                if (!c.character) c.fearSeconds = std::max(c.fearSeconds, 2.0f);
            }
            me.cooldown = me.weapon.secondsPerAttack * 1.5f;
            break;
        case AbilityId::FlameWall: {
            LootStats fire;
            fire.add(Property::FireDamage, 5, 15);
            fire.add(Property::Incendiary, 15, 15);
            blast(i, tt, 1, me.weapon, 60, fire);
            me.cooldown = me.weapon.secondsPerAttack;
            break;
        }
        case AbilityId::RocketVolley: {
            Weapon rocket{"Rocket", 25, 45, 20, true, 1.0f, Skill::BigGuns, DamageType::Explosion};
            std::vector<int> aims{target};
            std::vector<int> others = hostileFoes([&](int k, const Critter&) { return k != target; });
            std::sort(others.begin(), others.end(), [&](int x, int y) {
                return g.distance(g.posOf(tt), g.posOf(critters_[size_t(x)].tile)) < g.distance(g.posOf(tt), g.posOf(critters_[size_t(y)].tile));
            });
            for (size_t k = 0; k < others.size() && aims.size() < 3; ++k) aims.push_back(others[k]);
            for (int aim : aims) blast(i, critters_[size_t(aim)].tile, 1, rocket, 100, LootStats{});
            me.cooldown = me.weapon.secondsPerAttack * 1.5f;
            break;
        }
        case AbilityId::MiniNuke: {
            Weapon nuke{"Mini-Nuke", 40, 80, 20, true, 1.0f, Skill::BigGuns, DamageType::Explosion};
            LootStats rad;
            rad.add(Property::Irradiated, 20, 20);
            blast(i, tt, 3, nuke, 300, rad);
            me.cooldown = 3.0f;
            break;
        }
        case AbilityId::FragToss:
            blast(i, tt, 1, me.grenade, 120, LootStats{});
            me.cooldown = 1.0f;
            break;
        case AbilityId::Molotov: {
            Weapon fire{"Molotov", 8, 16, 12, true, 1.0f, Skill::Throwing, DamageType::Fire};
            LootStats burn;
            burn.add(Property::Incendiary, 15, 15);
            blast(i, tt, 1, fire, 100, burn);
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::ClusterBomb:
            for (int k = 0; k < 5; ++k) {
                int at = tt;
                if (k > 0) {
                    const HexPos p = g.neighbor(g.posOf(tt), static_cast<HexDir>((k * 2) % kHexDirCount));
                    if (g.contains(p)) at = g.tileOf(p);
                }
                blast(i, at, 1, me.grenade, 60, LootStats{});
            }
            me.cooldown = 1.2f;
            break;
        case AbilityId::MineField:
        case AbilityId::PlasmaMine: {
            // On the way from the target to us: one hex in front of the target, then either side of it.
            const HexDir d = g.direction(g.posOf(tt), g.posOf(me.tile));
            const HexPos front = g.neighbor(g.posOf(tt), d);
            const int n = id == AbilityId::MineField ? 3 : 1;
            for (int k = 0; k < n; ++k) {
                HexPos p = front;
                if (k == 1) p = g.neighbor(front, static_cast<HexDir>((int(d) + 1) % kHexDirCount));
                if (k == 2) p = g.neighbor(front, static_cast<HexDir>((int(d) + 5) % kHexDirCount));
                if (g.contains(p) && !(level_.block[size_t(g.tileOf(p))] & kBlockMove))
                    mines_.push_back({g.tileOf(p), i, id == AbilityId::PlasmaMine});
            }
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::KnifeFan: {
            Weapon knife{"Throwing Knife", 3, 10, 4, true, 1.0f, Skill::Throwing, DamageType::Normal};
            for (int o : hostileFoes([&](int, const Critter& c) { return g.distance(g.posOf(me.tile), g.posOf(c.tile)) <= 4; }))
                blast(i, critters_[size_t(o)].tile, 0, knife, 100, LootStats{});
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::RemoteDetonation: {
            std::vector<Mine> mine;
            for (size_t k = 0; k < mines_.size();)
                if (mines_[k].owner == i) mine.push_back(mines_[k]), mines_.erase(mines_.begin() + long(k));
                else ++k;
            for (const Mine& m : mine) {
                LootStats extra;
                if (m.plasma) extra.add(Property::PlasmaDamage, 10, 25), extra.add(Property::Slow, 100, 100);
                blast(i, m.tile, 1, me.grenade, 180, extra);
            }
            me.cooldown = 0.5f;
            break;
        }
        case AbilityId::FieldDressing: {
            Critter& c = critters_[size_t(target)];
            const int heal = 15 + me.linePercent[size_t(SkillLine::Medicine)] / 5;
            c.hitPoints = std::min(c.maxHitPoints, c.hitPoints + heal);
            c.dotSeconds = c.dotPerSecond = 0;
            say("  " + c.name + " is patched up (+" + std::to_string(heal) + ")");
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::StimBurst:
            for (size_t k = 0; k < critters_.size(); ++k) {
                Critter& c = critters_[k];
                if (!c.fighting() || factions_.hostile(me.faction, c.faction) || g.distance(g.posOf(me.tile), g.posOf(c.tile)) > 3)
                    continue;
                c.healPerSecond = std::max(c.healPerSecond, 4.0f + me.linePercent[size_t(SkillLine::Medicine)] / 25.0f);
                c.healSeconds = 5.0f;
            }
            me.cooldown = 1.0f;
            break;
        case AbilityId::Purge:
            for (size_t k = 0; k < critters_.size(); ++k) {
                Critter& c = critters_[k];
                if (!c.fighting() || factions_.hostile(me.faction, c.faction) || g.distance(g.posOf(me.tile), g.posOf(c.tile)) > 3)
                    continue;
                c.dotSeconds = c.dotPerSecond = c.poisonSeconds = c.poisonPerSecond = 0;
            }
            me.cooldown = 1.0f;
            break;
        case AbilityId::Revive: {
            Critter& c = critters_[size_t(target)];
            if (c.alive() && !c.beaten) { me.ap += float(a.apCost); return false; }
            c.hitPoints = std::max(1, c.maxHitPoints / 3);
            c.beaten = false;
            c.dotSeconds = c.poisonSeconds = 0;
            c.target = -1;
            animate(c, 0);
            say("  " + c.name + " gets back up");
            me.cooldown = 1.5f;
            break;
        }
        case AbilityId::AdrenalineShot:
            me.adrenalineSeconds = 10.0f;
            me.hasteSeconds = std::max(me.hasteSeconds, 10.0f);
            me.cooldown = 0.5f;
            break;
        case AbilityId::Intimidate: {
            int scared = 0;
            for (int o : hostileFoes([&](int, const Critter& c) {
                     return !c.character && c.elite < 2 && g.distance(g.posOf(me.tile), g.posOf(c.tile)) <= 5 &&
                            (c.level < me.level || c.hitPoints * 3 < c.maxHitPoints);
                 })) {
                critters_[size_t(o)].fearSeconds = std::max(critters_[size_t(o)].fearSeconds, 4.0f + bonus / 10.0f);
                ++scared;
            }
            say("  " + std::to_string(scared) + " flee");
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::Rally: me.rally = !me.rally; me.ap += float(a.apCost); break;
        case AbilityId::Inspire: me.inspire = !me.inspire; me.ap += float(a.apCost); break;
        case AbilityId::Persuade: {
            Critter& c = critters_[size_t(target)];
            if (c.character || c.elite > 0 || c.level > me.level || !factions_.hostile(me.faction, c.faction)) {
                me.ap += float(a.apCost);
                return false;
            }
            if (c.homeFaction < 0) c.homeFaction = c.faction;
            c.faction = me.faction;
            c.persuadedSeconds = 15.0f + bonus / 5.0f;
            c.target = -1;
            for (Critter& o : critters_)
                if (o.target == target && !factions_.hostile(o.faction, c.faction)) o.target = -1;
            say("  " + c.name + " changes sides");
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::CommandersCall:
            for (size_t k = 0; k < critters_.size(); ++k) {
                Critter& c = critters_[k];
                if (!c.fighting() || factions_.hostile(me.faction, c.faction) || g.distance(g.posOf(me.tile), g.posOf(c.tile)) > 6)
                    continue;
                c.cooldown = 0;
                c.hasteSeconds = std::max(c.hasteSeconds, 8.0f);
            }
            break;
        case AbilityId::DeployTurret:
        case AbilityId::Eyebot:
        case AbilityId::MisterHandy:
        case AbilityId::Protectron:
        case AbilityId::Assaultron:
        case AbilityId::SentryBot:
            if (!summon(i, id)) {
                critters_[size_t(i)].ap += float(a.apCost);
                return false;
            }
            critters_[size_t(i)].cooldown = 1.0f;
            return true;  // `me` may have moved with the new critter
        case AbilityId::FieldRepair:
            for (Critter& c : critters_)
                if (c.summoner == i && c.fighting() && g.distance(g.posOf(me.tile), g.posOf(c.tile)) <= 6)
                    c.hitPoints = std::min(c.maxHitPoints, c.hitPoints + c.maxHitPoints / 2);
            me.hitPoints = std::min(me.maxHitPoints, me.hitPoints + me.maxHitPoints / 10);
            me.cooldown = 1.0f;
            break;
        case AbilityId::Hack: {
            Critter& c = critters_[size_t(target)];
            if (c.kind != CreatureKind::Robot || c.elite >= 2 || !factions_.hostile(me.faction, c.faction)) {
                me.ap += float(a.apCost);
                return false;
            }
            if (c.homeFaction < 0) c.homeFaction = c.faction;
            c.faction = me.faction;
            c.persuadedSeconds = 20.0f + bonus / 4.0f;
            c.target = -1;
            for (Critter& o : critters_)
                if (o.target == target && !factions_.hostile(o.faction, c.faction)) o.target = -1;
            say("  " + c.name + " is hacked");
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::Overload: {
            Critter& c = critters_[size_t(target)];
            if (c.kind != CreatureKind::Robot) {
                me.ap += float(a.apCost);
                return false;
            }
            const int burst = std::max(5, c.maxHitPoints / 3) * (100 + bonus) / 100;
            say("  " + c.name + "'s core overloads");
            for (int o : hostileFoes([&](int, const Critter& x) { return g.distance(g.posOf(x.tile), g.posOf(tt)) <= 1; }))
                hurt(o, i, burst);
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::Scan:
            critters_[size_t(target)].scannedSeconds = 10.0f;
            say("  " + critters_[size_t(target)].name + " is scanned");
            me.cooldown = 0.6f;
            break;
        case AbilityId::RadPulse: {
            const int lvl = std::max(1, me.level);
            for (int o : hostileFoes([&](int, const Critter& x) {
                     return x.kind != CreatureKind::Robot && g.distance(g.posOf(me.tile), g.posOf(x.tile)) <= 3;
                 }))
                afflict(o, (10 + 4 * lvl) * (100 + bonus) / 100, 5.0f);
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::NeuralDisruptor: {
            int confused = factions_.find("Confused");
            if (confused < 0) confused = factions_.add("Confused", true);  // hostile to everyone
            int n = 0;
            for (int o : hostileFoes([&](int, const Critter& x) {
                     return x.elite < 2 && !x.character && g.distance(g.posOf(x.tile), g.posOf(tt)) <= 1;
                 })) {
                Critter& c = critters_[size_t(o)];
                if (c.homeFaction < 0) c.homeFaction = c.faction;
                c.faction = confused;
                c.persuadedSeconds = 6.0f + bonus / 10.0f;
                c.target = -1;
                ++n;
            }
            say("  " + std::to_string(n) + " lose their minds");
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::Teleport: {
            // Shooters jump away (five or six hexes from the foe), fighters up close jump beside it.
            const bool away = me.weapon.ranged;
            int best = -1, bestScore = -1000;
            for (int dy = -7; dy <= 7; ++dy)
                for (int dx = -7; dx <= 7; ++dx) {
                    const HexPos p{g.posOf(me.tile).x + dx, g.posOf(me.tile).y + dy};
                    if (!g.contains(p)) continue;
                    const int t = g.tileOf(p);
                    if ((level_.block[size_t(t)] & kBlockMove) || occupied(t, i)) continue;
                    const int fromFoe = g.distance(p, g.posOf(tt)), fromMe = g.distance(p, g.posOf(me.tile));
                    if (fromMe > 7) continue;
                    const int score = away ? -std::abs(fromFoe - 6) * 10 - fromMe : (fromFoe == 1 ? 100 - fromMe : -fromFoe * 10);
                    if (score > bestScore) bestScore = score, best = t;
                }
            if (best < 0) {
                me.ap += float(a.apCost);
                return false;
            }
            me.tile = best;
            me.fromTile = -1;
            me.stepLeft = 0;
            say("  " + me.name + " blinks across");
            me.cooldown = 0.4f;
            break;
        }
        case AbilityId::SneakAttack: {
            const bool unseen = critters_[size_t(target)].meter.state() != Awareness::Alerted || me.hiddenSeconds > 0 || me.stealthField;
            shoot(target, unseen ? 300 : 200, 30, 120);
            if (unseen) say("  a sneak attack!");
            break;
        }
        case AbilityId::SmokeBomb:
            me.hiddenSeconds = 4.0f + bonus / 20.0f;
            for (Critter& c : critters_)
                if (c.target == i && g.distance(g.posOf(c.tile), g.posOf(me.tile)) <= 4) c.target = -1;
            say("  smoke billows");
            me.cooldown = 0.5f;
            break;
        case AbilityId::ShadowStep: {
            // The hex on the far side of the target, or any free one beside it.
            const HexDir d = g.direction(g.posOf(me.tile), g.posOf(tt));
            int land = -1;
            for (int k = 0; k < kHexDirCount && land < 0; ++k) {
                const HexPos p = g.neighbor(g.posOf(tt), static_cast<HexDir>((int(d) + k) % kHexDirCount));
                if (g.contains(p) && !(level_.block[size_t(g.tileOf(p))] & kBlockMove) && !occupied(g.tileOf(p), i)) land = g.tileOf(p);
            }
            if (land < 0) {
                me.ap += float(a.apCost);
                return false;
            }
            me.tile = land, me.fromTile = -1, me.stepLeft = 0;
            me.facing = g.direction(g.posOf(land), g.posOf(tt));
            shoot(target, 150, 20, 100);
            break;
        }
        case AbilityId::Pickpocket: {
            Critter& c = critters_[size_t(target)];
            if (g.distance(g.posOf(me.tile), g.posOf(c.tile)) > 1 || c.kind != CreatureKind::Human) {
                me.ap += float(a.apCost);
                return false;
            }
            ++me.stimpaks;
            c.stagger = std::max(c.stagger, 1.0f);
            say("  " + me.name + " lifts a stimpak off " + c.name);
            me.cooldown = 0.6f;
            break;
        }
        case AbilityId::StealthField: me.stealthField = !me.stealthField; me.ap += float(a.apCost); break;
        case AbilityId::MarkForDeath:
            critters_[size_t(target)].doomedSeconds = 10.0f;
            say("  " + critters_[size_t(target)].name + " is marked for death");
            me.cooldown = 0.6f;
            break;
        case AbilityId::Tame: {
            Critter& c = critters_[size_t(target)];
            if (c.kind != CreatureKind::Animal || c.elite > 0 || c.level > me.level || !factions_.hostile(me.faction, c.faction)) {
                me.ap += float(a.apCost);
                return false;
            }
            for (Critter& o : critters_)  // one beast at a time: the old one goes its own way
                if (o.summoner == i && o.summonKind == AbilityId::Tame && o.fighting()) o.tile = -1, say("  " + o.name + " wanders off");
            c.faction = me.faction;
            c.summoner = i;
            c.summonKind = AbilityId::Tame;
            c.character = true;
            c.experience = 0;
            c.target = -1;
            c.packet.leader = i;
            c.packet.distance = CompanionDistance::StayClose;
            c.packet.fleeAtHealthPercent = 0;
            c.packet.fleesWhenOutmatched = false;
            c.hitPoints = c.maxHitPoints;
            for (Critter& o : critters_)
                if (o.target == target && !factions_.hostile(o.faction, c.faction)) o.target = -1;
            say("  " + c.name + " is tamed");
            me.cooldown = 1.0f;
            break;
        }
        case AbilityId::PoisonBlade: me.poisonBlade = !me.poisonBlade; me.ap += float(a.apCost); break;
        case AbilityId::PackLeader: me.packLeader = !me.packLeader; me.ap += float(a.apCost); break;
        case AbilityId::Snare: {
            Critter& c = critters_[size_t(target)];
            c.stagger = std::max(c.stagger, 3.0f + bonus / 25.0f);
            c.slowSeconds = std::max(c.slowSeconds, 6.0f);
            say("  " + c.name + " is snared");
            me.cooldown = 0.6f;
            break;
        }
        case AbilityId::MysteriousStranger: {
            Critter& c = critters_[size_t(target)];
            if (c.elite >= 2 || c.hitPoints * 2 > c.maxHitPoints) {
                me.ap += float(a.apCost);
                return false;
            }
            say("  the Mysterious Stranger appears");
            hurt(target, i, c.hitPoints);
            me.cooldown = 0.5f;
            break;
        }
        case AbilityId::GroundPound:
            for (int o : hostileFoes([&](int, const Critter& c) { return g.distance(g.posOf(me.tile), g.posOf(c.tile)) <= 2; }))
                strikeWith(o, 100, 0, o == target ? 130 : 0, [](LootStats& l) { l.add(Property::Knockback, 100, 100); });
            break;
        default: break;
    }
    return true;
}

void Skirmish::blast(int i, int tile, int radius, const Weapon& w, int damagePercent, const LootStats& extra) {
    HexGrid g;
    std::vector<int> hit;
    for (size_t k = 0; k < critters_.size(); ++k) {
        const Critter& o = critters_[k];
        if (int(k) != i && o.fighting() && factions_.hostile(critters_[size_t(i)].faction, o.faction) &&
            g.distance(g.posOf(o.tile), g.posOf(tile)) <= radius)
            hit.push_back(int(k));
    }
    Critter& me = critters_[size_t(i)];
    const Weapon held = me.weapon;
    const float cd = me.cooldown;
    me.weapon = w;
    me.weapon.range = 99;
    me.weapon.ranged = true;
    for (Property p = Property(0); p < Property::Count; p = Property(int(p) + 1))
        if (extra.has(p)) me.weapon.loot.add(p, extra.lo[size_t(p)] ? extra.lo[size_t(p)] : extra[p],
                                             extra.hi[size_t(p)] ? extra.hi[size_t(p)] : extra[p]);
    const int ar = abilityAr_, dm = abilityDamage_, tm = abilityTime_;
    abilityAr_ = 50, abilityDamage_ = damagePercent, abilityTime_ = 0;
    for (int k : hit)
        if (critters_[size_t(k)].fighting()) attack(i, k);
    abilityAr_ = ar, abilityDamage_ = dm, abilityTime_ = tm;
    critters_[size_t(i)].weapon = held;
    critters_[size_t(i)].cooldown = cd;
}

void Skirmish::attack(int i, int t) {
    Critter& me = critters_[i];
    Critter& o = critters_[t];
    HexGrid g;
    const LootStats& wl = me.weapon.loot;  // the weapon's affixes and legendary effect (loot.h)
    AttackInput a;
    a.skill = baseSkill(me.weapon.skill, me.special) + me.skillBonus + me.training[size_t(me.weapon.skill)] +
              me.mods.allSkills + wl[P::WeaponSkill];
    a.strengthShortfall = me.weapon.minStrength - me.special[Stat::Strength];
    a.ranged = me.weapon.ranged;
    a.perception = me.special[Stat::Perception] + me.mods.perceptionForRange;
    a.distance = g.distance(g.posOf(me.tile), g.posOf(o.tile));
    // Armor Class, with Unyielding's at low life.
    int targetAc = std::max(0, o.armorClass + o.mods.armorClass);
    if (o.hitPoints * 5 <= o.maxHitPoints) targetAc += o.gear[P::Unyielding];
    a.targetArmorClass = wl[P::IgnoreDefense] ? 0 : targetAc;
    const int arPercent = wl[P::AttackRating] - (wl[P::Violent] ? 25 : 0) + abilityAr_ + (me.deadEye ? 40 : 0);
    a.weaponAccuracy = arPercent / 5;  // Fallout's rules: a loot weapon's accuracy
    if (light_) a.light = light_->at(o.tile);
    me.facing = g.direction(g.posOf(me.tile), g.posOf(o.tile));
    animate(me, me.weapon.ranged && me.weapon.animationCode ? 45 : 16);  // fire, or punch and bite
    me.cooldown = std::max(0.25f, me.weapon.secondsPerAttack +
                                      (me.weapon.ranged ? me.mods.rangedAttackSeconds : me.mods.meleeAttackSeconds));
    // Speed from what is worn (Powered armour, a wielder's bonus); slowed critters attack at half speed.
    if (me.gear[P::AttackSpeed]) me.cooldown /= std::max(0.25f, 1.0f + me.gear[P::AttackSpeed] / 100.0f);
    if (me.slowSeconds > 0) me.cooldown *= 1.5f;
    me.cooldown = me.cooldown * abilityTime_ / 100.0f;
    if (me.spinUp && me.weapon.skill == Skill::BigGuns) me.cooldown *= 0.7f;
    if (me.hasteSeconds > 0) me.cooldown *= 0.7f;
    const bool monster = balance().rules == Rules::Diablo2 && !me.character;
    if (monster) me.cooldown *= balance().monsterAttackPercent / 100.0f;
    // Diablo II's to-hit (balance.h), or Fallout 2's.
    const int chance =
        balance().rules == Rules::Diablo2
            ? diabloHitChance(attackRating(a.skill - 20 * std::max(0, a.strengthShortfall), me.level) *
                                  std::max(10, 100 + arPercent) / 100,
                              defenseRating(a.targetArmorClass, o.level), me.level, o.level)
            : chanceToHit(a);
    noise(me.tile, me.weapon.ranged ? NoiseKind::Gunshot : NoiseKind::Melee);
    bark(me, &FalloutAiPacket::attack);
    if (!rollPercent(chance, rng_)) {
        say(me.name + " misses " + o.name + " (" + std::to_string(chance) + "%)");
        if (onAttack_) onAttack_(me, o, false);
        bark(me, &FalloutAiPacket::miss);
        if (me.furiousTarget == t) me.furiousStacks = 0;
        return;
    }
    // Damage percent from the weapon: enhanced damage, against the target's kind, and the legendary effects that
    // depend on the moment (Bloodied, Berserker's, Nocturnal, Furious, Executioner's, Instigating).
    int edPercent = wl[P::EnhancedDamage] + gearValue(wl, vsProperty(o.kind)) + wl[P::Violent];
    const float myLife = me.maxHitPoints > 0 ? float(std::max(0, me.hitPoints)) / me.maxHitPoints : 1.0f;
    edPercent += int(wl[P::Bloodied] * (1.0f - myLife));
    if (wl[P::Berserkers] && me.resistance[0] + me.mods.resistance[0] < 10) edPercent += wl[P::Berserkers];
    if (wl[P::Nocturnal] && light_) edPercent += int(wl[P::Nocturnal] * (1.0f - float(light_->at(me.tile)) / kLightMax));
    if (wl[P::Furious]) {
        me.furiousStacks = me.furiousTarget == t ? std::min(6, me.furiousStacks + 1) : 0;
        me.furiousTarget = t;
        edPercent += wl[P::Furious] * me.furiousStacks;
    }
    if (wl[P::Executioners] && o.hitPoints * 3 < o.maxHitPoints) edPercent += wl[P::Executioners];
    if (me.summonKind == AbilityId::Eyebot) o.markedSeconds = 5.0f;  // the Eyebot's mark
    if (o.markedSeconds > 0) edPercent += 25;
    if (o.doomedSeconds > 0) edPercent += 50;  // Mark for Death
    if (me.summoner >= 0 && critters_[size_t(me.summoner)].packLeader) edPercent += 30;  // Pack Leader
    if (me.adrenalineSeconds > 0) edPercent += 50;
    if (me.weakSeconds > 0) edPercent -= 30;
    if (const int r = auraOn(i, &Critter::rally)) edPercent += 20 + r / 10;  // Rally
    if (onAttack_) onAttack_(me, o, true);
    DamageInput d;
    d.minDamage = me.weapon.minDamage * (100 + edPercent) / 100 + wl.lo[size_t(P::AddedDamage)];
    d.maxDamage = std::max(d.minDamage, me.weapon.maxDamage * (100 + edPercent) / 100 + wl.hi[size_t(P::AddedDamage)]);
    d.bonus = me.weapon.ranged ? me.mods.bonusRangedDamage : derive(me.special).meleeDamage + me.mods.bonusMeleeDamage;
    const int type = int(me.weapon.damageType);
    d.threshold = o.threshold[type];
    d.resistance = o.resistance[type] + o.mods.resistance[type] - (o.scannedSeconds > 0 ? 25 : 0);
    d.ammoMultiplier = me.weapon.ammoMultiplier;
    d.ammoDivisor = me.weapon.ammoDivisor;
    d.ammoResistanceModifier = me.weapon.ammoResistance;
    const int penetrate = wl[P::Penetrating];
    if (penetrate) d.resistance = d.resistance * (100 - std::min(100, penetrate)) / 100;
    const bool crit =
        (!monster || balance().monsterCriticals) &&
        rollPercent(criticalChance(derive(me.special).criticalChance + me.mods.criticalChance + wl[P::CriticalChance] +
                                       (me.deadEye ? 15 : 0),
                                   BodyPart::Uncalled),
                    rng_);
    if (crit) d.criticalMultiplier = std::max(2, 4 + me.mods.criticalMultiplierHalves) * (wl[P::LuckyCrits] ? 2 : 1);
    int dmg = rollDamage(d, rng_);
    if (wl[P::TwoShot]) dmg += rollDamage(d, rng_) * wl[P::TwoShot] / 100;
    if (wl[P::Instigating] && o.hitPoints >= o.maxHitPoints) dmg *= 2;
    if (wl[P::DeadlyStrike] && rollPercent(wl[P::DeadlyStrike], rng_)) dmg *= 2;
    // Added energy damage, each through the target's own threshold and resistance for that kind (EMP harms only
    // robots, as in Fallout).
    auto energy = [&](P prop, DamageType kind) {
        const int hi = wl.hi[size_t(prop)];
        if (hi <= 0) return 0;
        if (kind == DamageType::Emp && o.kind != CreatureKind::Robot) return 0;
        const int et = int(kind);
        const int raw = rollRange(wl.lo[size_t(prop)], hi);
        int res = o.resistance[et] + o.mods.resistance[et] - (o.scannedSeconds > 0 ? 25 : 0);
        if (penetrate) res = res * (100 - std::min(100, penetrate)) / 100;
        if (res >= 100) return 0;  // immune (a Diablo II monster's immunity)
        return std::max(0, raw - o.threshold[et]) * (100 - std::clamp(res, -100, 90)) / 100;
    };
    dmg += energy(P::FireDamage, DamageType::Fire) + energy(P::ElectricalDamage, DamageType::Electrical) +
           energy(P::PlasmaDamage, DamageType::Plasma) + energy(P::LaserDamage, DamageType::Laser) +
           energy(P::EmpDamage, DamageType::Emp);
    dmg = dmg * me.mods.damagePercent / 100;
    dmg = dmg * abilityDamage_ / 100;  // the ability in hand (abilities.h)
    if (monster) dmg = std::max(dmg > 0 ? 1 : 0, dmg * balance().monsterDamagePercent / 100);
    dmg = mitigate(t, i, dmg);
    // Crushing blow: a quarter of a monster's remaining life (a tenth of a character's), on top.
    if (wl[P::CrushingBlow] && rollPercent(wl[P::CrushingBlow], rng_) && o.hitPoints > 0) {
        const int crush = std::max(1, o.hitPoints / (o.character ? 10 : 4));
        dmg += crush;
        say("  a crushing blow");
    }
    say(me.name + (crit ? " critically hits " : " hits ") + o.name + " for " + std::to_string(dmg));
    const int targetTile = o.tile;
    const bool melee = !me.weapon.ranged;
    hurt(t, i, dmg);
    // What lingers: open wounds and Wounding bleed, Incendiary burns, poison and radiation.
    if (o.alive()) {
        if (wl[P::OpenWounds] && rollPercent(wl[P::OpenWounds], rng_)) afflict(t, std::max(2, dmg * 4 / 10), 4.0f);
        if (wl[P::Wounding]) afflict(t, wl[P::Wounding], 5.0f);
        if (wl[P::Incendiary]) afflict(t, wl[P::Incendiary], 3.0f);
        if (wl[P::Irradiated] && o.kind != CreatureKind::Robot) afflict(t, wl[P::Irradiated], 5.0f);
        if (wl.hi[size_t(P::PoisonDamage)] > 0 && o.kind != CreatureKind::Robot) {
            const int poison = rollRange(wl.lo[size_t(P::PoisonDamage)], wl.hi[size_t(P::PoisonDamage)]);
            const float rate = poison * (100 - std::clamp(o.gear[P::PoisonResist], 0, 90)) / 100.0f / 4.0f;
            if (rate >= o.poisonPerSecond || o.poisonSeconds <= 0) {
                o.poisonPerSecond = rate;
                o.poisonSeconds = 4.0f;
            }
        }
        // Poison Blade (Survival): poison on every hit, Diablo II's way (a stronger one replaces a weaker).
        if (me.poisonBlade && o.kind != CreatureKind::Robot) {
            const int poison = (8 + 3 * std::max(1, me.level)) * (100 + me.linePercent[size_t(SkillLine::Survival)] / 2) / 100;
            const float rate = poison * (100 - std::clamp(o.gear[P::PoisonResist], 0, 90)) / 100.0f / 4.0f;
            if (rate >= o.poisonPerSecond || o.poisonSeconds <= 0) o.poisonPerSecond = rate, o.poisonSeconds = 4.0f;
        }
        // Control: slowed (frost, Kneecapper), frightened, staggered, knocked back.
        if (wl[P::Slow] && rollPercent(wl[P::Slow], rng_)) o.slowSeconds = 3.0f;
        if (wl[P::Fear] && rollPercent(wl[P::Fear], rng_) && !o.character) o.fearSeconds = 3.0f;
        if (wl[P::Staggering] && rollPercent(wl[P::Staggering], rng_)) {
            o.stagger = std::max(o.stagger, tuning_.staggerSeconds);
            animate(o, 14);
        }
        if (wl[P::Knockback] && !o.braced && rollPercent(wl[P::Knockback], rng_)) {
            const HexDir away = g.direction(g.posOf(me.tile), g.posOf(o.tile));
            const HexPos p = g.neighbor(g.posOf(o.tile), away);
            if (g.contains(p) && !(level_.block[size_t(g.tileOf(p))] & kBlockMove) && !occupied(g.tileOf(p), t)) {
                o.fromTile = o.tile;
                o.tile = g.tileOf(p);
                o.stepTime = o.stepLeft = 0.15f;
                say("  " + o.name + " is knocked back");
            }
        }
    }
    // The defender's armour answers a melee attacker: thorns, Punishing, Duelist's.
    if (melee && me.alive() && dmg > 0) {
        const int thorns = o.gear[P::Thorns] + dmg * o.gear[P::Punishing] / 100;
        if (thorns > 0) {
            say("  " + me.name + " takes " + std::to_string(thorns) + " from " + o.name + "'s armour");
            hurt(i, t, thorns);
        }
        if (o.gear[P::Duelists] && me.alive() && rollPercent(o.gear[P::Duelists], rng_)) me.stagger = tuning_.staggerSeconds;
        // Counter (Unarmed): the blow answered at half.
        if (o.counter && o.fighting() && me.alive() && !countering_ && (o.weapon.skill == Skill::Unarmed)) {
            const int ar = abilityAr_, dm = abilityDamage_, tm = abilityTime_;
            const float cd = o.cooldown;
            countering_ = true;
            abilityAr_ = 0, abilityDamage_ = 50, abilityTime_ = 0;
            say("  " + o.name + " counters");
            attack(t, i);
            abilityAr_ = ar, abilityDamage_ = dm, abilityTime_ = tm;
            o.cooldown = cd;
            countering_ = false;
        }
    }
    // Life stolen, Vampire's, and the hit's burst.
    const int leech = wl[P::LifeLeech] + wl[P::Vampires] + me.gear[P::LifeLeech];
    if (leech > 0 && dmg > 0 && me.alive()) me.hitPoints = std::min(me.maxHitPoints, me.hitPoints + std::max(1, dmg * leech / 100));
    if (wl.hi[size_t(P::Explosive)] > 0 && dmg > 0) {
        for (size_t j = 0; j < critters_.size(); ++j) {
            Critter& n = critters_[j];
            if (!n.alive() || n.escaped() || int(j) == i || g.distance(g.posOf(n.tile), g.posOf(targetTile)) > 1) continue;
            if (n.faction == me.faction) continue;  // the burst spares friends
            const int et = int(DamageType::Explosion);
            const int raw = rollRange(wl.lo[size_t(P::Explosive)], wl.hi[size_t(P::Explosive)]);
            const int burst = mitigate(int(j), i, std::max(0, raw - n.threshold[et]) * (100 - std::clamp(n.resistance[et], 0, 90)) / 100);
            if (burst <= 0) continue;
            say("  the burst hits " + n.name + " for " + std::to_string(burst));
            hurt(int(j), i, burst);
        }
    }
}

void Skirmish::execute(int i, const AiDecision& d) {
    Critter& me = critters_[i];
    HexGrid g;
    switch (d.action) {
        case AiAction::Wait: break;
        case AiAction::LookToward:
            if (d.tile >= 0 && d.tile != me.tile) me.facing = g.direction(g.posOf(me.tile), g.posOf(d.tile));
            break;
        case AiAction::MoveTo:
            if (!me.controlled) me.running = false;
            [[fallthrough]];
        case AiAction::TakeCover: stepToward(i, d.tile, false); break;
        case AiAction::Flee:
            if (!me.controlled) me.running = false;  // backing off at a walk (a monster that outran its foes would never be finished)
            if (me.animation != 1 && me.animation != 19) bark(me, &FalloutAiPacket::run);
            stepToward(i, d.tile, true);
            break;
        case AiAction::Attack:
            if (me.cooldown <= 0 && me.target >= 0) {
                const int dist = g.distance(g.posOf(me.tile), g.posOf(critters_[me.target].tile));
                if (dist <= me.weapon.range) {
                    // Dead Eye on when there's AP to spare, off when it runs low.
                    const bool hasDeadEye = std::find(me.abilities.begin(), me.abilities.end(), AbilityId::DeadEye) !=
                                            me.abilities.end();
                    if (hasDeadEye && !me.deadEye && me.ap > me.maxAp * 0.6f) useAbility(i, AbilityId::DeadEye, me.target);
                    const bool hasCounter = std::find(me.abilities.begin(), me.abilities.end(), AbilityId::Counter) !=
                                            me.abilities.end();
                    if (hasCounter && !me.counter && me.ap > me.maxAp * 0.6f) useAbility(i, AbilityId::Counter, me.target);
                    auto hasA = [&](AbilityId a) { return std::find(me.abilities.begin(), me.abilities.end(), a) != me.abilities.end(); };
                    if (hasA(AbilityId::SpinUp) && !me.spinUp && me.ap > me.maxAp * 0.6f) useAbility(i, AbilityId::SpinUp, me.target);
                    if (hasA(AbilityId::Brace) && !me.braced && me.hitPoints * 2 < me.maxHitPoints && me.ap > 6)
                        useAbility(i, AbilityId::Brace, me.target);
                    const auto [support, on] = chooseSupport(i);
                    if (support != AbilityId::Count && useAbility(i, support, on)) break;
                    const AbilityId use = chooseAbility(i);
                    if (use == AbilityId::Count || !useAbility(i, use, me.target)) attack(i, me.target);
                }
                else if (dist <= 5 && chooseAbility(i) == AbilityId::Charge && useAbility(i, AbilityId::Charge, me.target)) {
                    // charged in
                } else {
                    me.running = me.controlled ? me.running : dist > 3;  // charging in from afar
                    stepToward(i, critters_[me.target].tile, false);
                }
            }
            break;
        case AiAction::UseStimpak:
            --me.stimpaks;
            if (me.stimpakPid >= 0 && --me.inventory[me.stimpakPid] <= 0) me.inventory.erase(me.stimpakPid);
            animate(me, 11);
            say(me.name + " uses a stimpak: " + applyDrug(me, me.stimpak, rng_));
            if (std::find(me.abilities.begin(), me.abilities.end(), AbilityId::ChemMastery) != me.abilities.end())
                me.healPerSecond = std::max(me.healPerSecond, 2.0f + me.linePercent[size_t(SkillLine::Medicine)] / 50.0f),
                me.healSeconds = 10.0f;
            break;
        case AiAction::UseChem:
            --me.chems;
            if (me.chemPid >= 0 && --me.inventory[me.chemPid] <= 0) me.inventory.erase(me.chemPid);
            animate(me, 11);
            me.usedChem = true;
            say(me.name + " takes " + me.chemName + ": " + applyDrug(me, me.chem, rng_));
            if (std::find(me.abilities.begin(), me.abilities.end(), AbilityId::ChemMastery) != me.abilities.end())
                me.healPerSecond = std::max(me.healPerSecond, 2.0f + me.linePercent[size_t(SkillLine::Medicine)] / 50.0f),
                me.healSeconds = 10.0f;
            break;
        case AiAction::ThrowGrenade: {
            --me.grenades;
            if (me.grenadePid >= 0 && --me.inventory[me.grenadePid] <= 0) me.inventory.erase(me.grenadePid);
            animate(me, 18);
            me.lastGrenade = time_;
            say(me.name + " throws a grenade");
            noise(d.tile, NoiseKind::Explosion);
            std::uniform_int_distribution<int> dmg(me.grenade.minDamage, me.grenade.maxDamage);
            const int type = int(me.grenade.damageType);
            for (size_t j = 0; j < critters_.size(); ++j) {
                Critter& o = critters_[j];
                if (!o.alive() || g.distance(g.posOf(o.tile), g.posOf(d.tile)) > 2) continue;
                int hit = std::max(0, dmg(rng_) - o.threshold[type]) *
                          (100 - std::clamp(o.resistance[type] + o.mods.resistance[type], 0, 90)) / 100;
                if (balance().rules == Rules::Diablo2 && !me.character) hit = hit * balance().monsterDamagePercent / 100;
                say("  the blast hits " + o.name + " for " + std::to_string(hit));
                hurt(int(j), i, hit);
            }
            me.cooldown = 1.0f;
            break;
        }
        case AiAction::CallForHelp: {
            me.calledForHelp = true;
            std::vector<Listener> ls;
            for (Critter& c : critters_)
                if (c.alive()) ls.push_back({c.tile, c.special[Stat::Perception], c.faction, &c.meter});
            Listener caller{me.tile, me.special[Stat::Perception], me.faction, &me.meter};
            const int n = raiseAlarm(caller, &level_, ls);
            say(me.name + " shouts for help (" + std::to_string(n) + " answer)");
            break;
        }
    }
}

bool Skirmish::fireInPlace(int i, int target, int towardTile, bool* struck) {
    Critter& me = critters_[size_t(i)];
    if (struck) *struck = false;
    if (!me.fighting() || me.cooldown > 0 || me.stagger > 0) return false;
    HexGrid g;
    me.orderMove = me.orderAttack = -1;
    if (target >= 0 && critters_[size_t(target)].fighting()) {
        const int d = g.distance(g.posOf(me.tile), g.posOf(critters_[size_t(target)].tile));
        if (me.weapon.ranged ? d <= me.weapon.range * 2 : d <= 1) {
            me.target = target;
            attack(i, target);
            if (struck) *struck = true;
            return true;
        }
        towardTile = critters_[size_t(target)].tile;
    }
    if (towardTile >= 0 && towardTile != me.tile) me.facing = g.direction(g.posOf(me.tile), g.posOf(towardTile));
    animate(me, me.weapon.ranged && me.weapon.animationCode ? 45 : 16);
    me.cooldown = std::max(0.25f, me.weapon.secondsPerAttack);
    return true;
}

int Skirmish::abilityReach(int i, AbilityId id) const {
    const Critter& me = critters_[size_t(i)];
    const Ability& a = ability(id);
    if (a.toggle) return 0;
    switch (id) {
        case AbilityId::Charge: return 5;
        case AbilityId::FieldDressing: return 1;
        case AbilityId::Revive: return 3;
        case AbilityId::Persuade: case AbilityId::Hack: case AbilityId::Overload: case AbilityId::Scan:
        case AbilityId::NeuralDisruptor:
            return 8;
        case AbilityId::Teleport: return 12;
        case AbilityId::SneakAttack: return std::max(1, me.weapon.range);
        case AbilityId::ShadowStep: return 6;
        case AbilityId::Pickpocket: return 1;
        case AbilityId::MarkForDeath: case AbilityId::Tame: case AbilityId::Snare: case AbilityId::MysteriousStranger: return 8;
        case AbilityId::SmokeBomb: return 0;
        case AbilityId::StimBurst: case AbilityId::Purge: case AbilityId::AdrenalineShot: case AbilityId::Intimidate:
        case AbilityId::CommandersCall: case AbilityId::StaticField: case AbilityId::KnifeFan: case AbilityId::RemoteDetonation:
        case AbilityId::FieldRepair: case AbilityId::DeployTurret: case AbilityId::Eyebot: case AbilityId::MisterHandy:
        case AbilityId::Protectron: case AbilityId::Assaultron: case AbilityId::SentryBot: case AbilityId::GroundPound:
        case AbilityId::RadPulse:
        case AbilityId::Whirlwind:
            return 0;
        default: break;
    }
    if (a.line == SkillLine::Demolitions) return 8;
    return std::max(1, me.weapon.range);
}

bool Skirmish::quaff(int i) {
    Critter& me = critters_[size_t(i)];
    if (me.stimpaks <= 0 || !me.fighting()) return false;
    --me.stimpaks;
    if (me.stimpakPid >= 0 && --me.inventory[me.stimpakPid] <= 0) me.inventory.erase(me.stimpakPid);
    animate(me, 11);
    say(me.name + " uses a stimpak: " + applyDrug(me, me.stimpak, rng_));
    if (std::find(me.abilities.begin(), me.abilities.end(), AbilityId::ChemMastery) != me.abilities.end())
        me.healPerSecond = std::max(me.healPerSecond, 2.0f + me.linePercent[size_t(SkillLine::Medicine)] / 50.0f),
        me.healSeconds = 10.0f;
    return true;
}

void Skirmish::playerAct(int i) {
    Critter& me = critters_[size_t(i)];
    HexGrid g;
    auto reach = [&](int t, int r) { return g.distance(g.posOf(me.tile), g.posOf(critters_[size_t(t)].tile)) <= r; };
    if (me.orderAbility != AbilityId::Count) {
        const AbilityId id = me.orderAbility;
        const int r = abilityReach(i, id);
        int t = me.orderTarget >= 0 ? me.orderTarget : i;
        if (r == 0) t = me.orderTarget >= 0 && id != AbilityId::StimBurst ? me.orderTarget : i;
        const Critter& tc = critters_[size_t(t)];
        if (t != i && !tc.alive() && id != AbilityId::Revive) {
            me.orderAbility = AbilityId::Count;
        } else if (t == i || r == 0 || reach(t, r)) {
            if (me.cooldown > 0) return;
            me.orderAbility = AbilityId::Count;
            if (!useAbility(i, id, t)) say("  (" + std::string(ability(id).name) + " can't be used now)");
            return;
        } else {
            stepToward(i, tc.tile, false);
            return;
        }
    }
    if (me.orderAttack >= 0) {
        const Critter& t = critters_[size_t(me.orderAttack)];
        if (!t.fighting()) {
            me.orderAttack = -1;
        } else {
            me.target = me.orderAttack;
            if (reach(me.orderAttack, me.weapon.range)) {
                if (me.cooldown <= 0) attack(i, me.orderAttack);
            } else {
                stepToward(i, t.tile, false);
            }
            return;
        }
    }
    if (me.orderMove >= 0) {
        if (me.tile == me.orderMove) {
            me.orderMove = -1;
        } else if (moveTimer_[size_t(i)] <= 0) {
            const int before = me.tile;
            stepToward(i, me.orderMove, false);
            if (critters_[size_t(i)].tile == before) {  // blocked: wait a moment (someone may move), then give up
                me.stuckSeconds += kTick;
                if (me.stuckSeconds > 1.0f) me.orderMove = -1, me.stuckSeconds = 0;
            } else {
                me.stuckSeconds = 0;
            }
        }
    }
}

void Skirmish::act(int i) {
    Critter& me = critters_[i];
    me.cooldown = std::max(0.0f, me.cooldown - kTick);
    moveTimer_[i] = std::max(0.0f, moveTimer_[i] - kTick);
    if (me.stagger > 0) {
        me.stagger -= kTick;
        return;
    }
    if (me.windup > 0) {  // a telegraphed action finishing its wind-up
        me.windup -= kTick;
        if (me.windup <= 0) execute(i, me.pending);
        return;
    }
    if (me.controlled) {
        playerAct(i);
        return;
    }
    AiSituation s;
    s.hitPoints = me.hitPoints;
    s.maxHitPoints = me.maxHitPoints;
    s.awareness = me.meter.state();
    s.lastSeenTile = me.meter.lastSeenTile();
    s.secondsSinceSeen = me.sinceSeen;
    HexGrid g;
    const bool hasTarget = me.target >= 0 && critters_[me.target].alive();
    s.targetVisible = hasTarget && me.sinceSeen == 0;
    if (hasTarget) {
        s.targetTile = critters_[me.target].tile;
        s.targetDistance = g.distance(g.posOf(me.tile), g.posOf(s.targetTile));
    }
    s.enemies = 0;
    s.allies = 0;
    for (size_t j = 0; j < critters_.size(); ++j) {
        const Critter& o = critters_[j];
        if (int(j) == i || !o.alive()) continue;
        if (o.escaped()) continue;
        if (o.faction == me.faction) {
            ++s.allies;
            const bool throwing = (o.windup > 0 && o.pending.action == AiAction::ThrowGrenade) || time_ - o.lastGrenade < 2.0f;
            if (throwing && hasTarget) s.allyGrenadeAtTarget = true;
            if (hasTarget && g.distance(g.posOf(o.tile), g.posOf(s.targetTile)) <= 2) s.allyInBlast = true;
            s.alliesUnaware |= o.meter.state() != Awareness::Alerted;
        } else if (factions_.hostile(me.faction, o.faction) && o.meter.state() == Awareness::Alerted) {
            ++s.enemies;
            if (hasTarget && int(j) != me.target && g.distance(g.posOf(o.tile), g.posOf(s.targetTile)) <= 2)
                ++s.enemiesNearTarget;
        }
    }
    s.enemies = std::max(s.enemies, hasTarget ? 1 : 0);
    s.hasStimpak = me.stimpaks > 0;
    s.hasChem = me.chems > 0;
    s.usedChem = me.usedChem;
    s.hasGrenade = me.grenades > 0;
    if (hasTarget && s.targetDistance <= 2) s.allyInBlast = true;  // itself
    s.calledForHelp = me.calledForHelp;
    // The player heading somewhere keeps going unless something has drawn blood.
    if (me.goal >= 0 && me.tile != me.goal && me.damageTaken == 0) {
        stepToward(i, me.goal, false);
        return;
    }
    AiDecision d = decide(me.packet, s);
    // Frightened (a weapon's "the target flees"): it runs from whoever it is fighting for a while.
    if (me.fearSeconds > 0 && hasTarget) {
        d.mode = AiMode::Flee;
        d.action = AiAction::Flee;
        d.tile = s.targetTile;
        d.telegraphSeconds = 0;
    }
    // A companion's place: "stay" never moves; "stay close" comes back to the leader when it strays more than three
    // hexes (and fights only from there); out of a fight it follows the leader instead of wandering.
    const int lead = me.packet.leader;
    const bool leaderHere = lead >= 0 && lead < int(critters_.size()) && lead != i && critters_[size_t(lead)].fighting();
    if (me.packet.distance == CompanionDistance::Stay && (d.action == AiAction::MoveTo || d.action == AiAction::TakeCover ||
                                                          (d.action == AiAction::Attack && hasTarget &&
                                                           s.targetDistance > me.weapon.range)))
        d.action = AiAction::Wait;
    if (leaderHere && d.mode != AiMode::Flee && me.packet.distance != CompanionDistance::Stay) {
        const int fromLeader = g.distance(g.posOf(me.tile), g.posOf(critters_[size_t(lead)].tile));
        const bool close = me.packet.distance == CompanionDistance::StayClose;
        const bool idle = d.mode == AiMode::Idle || d.action == AiAction::Wait;
        if ((close && fromLeader > kStayCloseHexes && !(d.action == AiAction::Attack && s.targetDistance <= me.weapon.range &&
                                                       s.targetVisible)) ||
            (idle && fromLeader > 2)) {
            stepToward(i, critters_[size_t(lead)].tile, false);
            return;
        }
        if (d.mode == AiMode::Idle) return;  // by the leader: no wandering off
    }

    if (d.mode == AiMode::Flee) {
        // Out of everyone's reach: it gets away and leaves the fight.
        int nearest = 1000;
        for (const Critter& o : critters_)
            if (o.alive() && !o.escaped() && factions_.hostile(me.faction, o.faction))
                nearest = std::min(nearest, g.distance(g.posOf(me.tile), g.posOf(o.tile)));
        if (nearest > 15) {
            say(me.name + " escapes");
            me.tile = -1;
            return;
        }
    }
    if (me.meter.state() == Awareness::Alerted && d.mode == AiMode::Search && d.action == AiAction::Wait) {
        me.meter.calm();
        say(me.name + " gives up the search");
    }
    if (d.mode == AiMode::Idle) {
        // Wander: now and then pick a nearby open hex around home and stroll there.
        if (me.wanderGoal < 0 || me.wanderGoal == me.tile) {
            me.wanderGoal = -1;
            std::uniform_real_distribution<float> chance(0, 1);
            if (me.wanderRadius > 0 && chance(rng_) < kTick / 3.0f) {
                std::uniform_int_distribution<int> dir(0, kHexDirCount - 1), dist(1, me.wanderRadius);
                const HexPos p = g.step(g.posOf(me.home), static_cast<HexDir>(dir(rng_)), dist(rng_));
                const int t = g.contains(p) ? g.tileOf(p) : -1;
                if (t >= 0 && !(level_.block[size_t(t)] & kBlockMove) && !occupied(t, i)) me.wanderGoal = t;
            }
        }
        if (me.wanderGoal >= 0 && moveTimer_[i] <= 0) {
            const int before = me.tile;
            stepToward(i, me.wanderGoal, false);
            if (me.tile == before) me.wanderGoal = -1;  // no way there: pick another later
        }
        return;
    }
    me.wanderGoal = -1;
    if (d.telegraphSeconds > 0) {
        me.pending = d;
        me.windup = d.telegraphSeconds;
        return;
    }
    execute(i, d);
}

std::vector<GroundItem> Skirmish::pickUp(int i) {
    std::vector<GroundItem> took;
    Critter& me = critters_[size_t(i)];
    HexGrid g;
    for (auto it = ground_.begin(); it != ground_.end();) {
        if (g.validTile(it->tile) && g.distance(g.posOf(it->tile), g.posOf(me.tile)) <= 1) {
            me.inventory[it->pid] += it->count;
            took.push_back(*it);
            it = ground_.erase(it);
        } else {
            ++it;
        }
    }
    return took;
}

void Skirmish::step() {
    // Mines: a foe of the layer's stepping next to one sets it off.
    for (size_t m = 0; m < mines_.size();) {
        HexGrid g;
        const Mine mine = mines_[m];
        bool off = false;
        for (const Critter& c : critters_)
            if (c.fighting() && mine.owner >= 0 && factions_.hostile(critters_[size_t(mine.owner)].faction, c.faction) &&
                g.distance(g.posOf(c.tile), g.posOf(mine.tile)) <= 1)
                off = true;
        if (!off || !critters_[size_t(mine.owner)].alive()) {
            ++m;
            continue;
        }
        mines_.erase(mines_.begin() + long(m));
        say("  a mine goes off");
        LootStats extra;
        if (mine.plasma) extra.add(Property::PlasmaDamage, 10, 25), extra.add(Property::Slow, 100, 100);
        blast(mine.owner, mine.tile, 1, critters_[size_t(mine.owner)].grenade, 120, extra);
    }
    for (size_t i = 0; i < critters_.size(); ++i) {
        Critter& c = critters_[i];
        // Gear's running effects: bleeding and burning, regeneration, slows and fear wearing off.
        if (c.alive() && !c.escaped()) {
            if (c.dotSeconds > 0) {
                c.dotSeconds -= kTick;
                c.regenCarry -= c.dotPerSecond * kTick;
            }
            // Action Points as mana: refilling, and drained by a toggle that is on.
            if (c.maxAp > 0) {
                c.ap = std::min(float(c.maxAp), c.ap + apPerSecond(c.special) * kTick);
                if (c.deadEye) c.ap -= float(ability(AbilityId::DeadEye).apCost) * kTick;
                if (c.counter) c.ap -= float(ability(AbilityId::Counter).apCost) * kTick;
                if (c.spinUp) c.ap -= float(ability(AbilityId::SpinUp).apCost) * kTick;
                if (c.braced) c.ap -= float(ability(AbilityId::Brace).apCost) * kTick;
                if (c.rally) c.ap -= float(ability(AbilityId::Rally).apCost) * kTick;
                if (c.inspire) c.ap -= float(ability(AbilityId::Inspire).apCost) * kTick;
                if (c.stealthField) c.ap -= float(ability(AbilityId::StealthField).apCost) * kTick;
                if (c.poisonBlade) c.ap -= float(ability(AbilityId::PoisonBlade).apCost) * kTick;
                if (c.packLeader) c.ap -= float(ability(AbilityId::PackLeader).apCost) * kTick;
                if (c.ap <= 0)
                    c.ap = 0, c.deadEye = c.counter = c.spinUp = c.braced = c.rally = c.inspire = c.stealthField = c.poisonBlade =
                                  c.packLeader = false;
            }
            // Healing over time, haste, Adrenaline and the weakness after it, a persuaded monster going home.
            if (c.healSeconds > 0) {
                c.healSeconds -= kTick;
                c.regenCarry += c.healPerSecond * kTick;
                if (c.healSeconds <= 0) c.healPerSecond = 0;
            }
            c.hasteSeconds = std::max(0.0f, c.hasteSeconds - kTick);
            if (c.maxStamina > 0 && (!c.running || time_ - c.lastMoved > 0.4f)) {
                c.stamina = std::min(c.maxStamina, c.stamina + kTick * (time_ - c.lastMoved > 0.4f ? 6.0f : 3.0f));
                if (c.exhausted && c.stamina >= c.maxStamina / 4) c.exhausted = false;
            }
            c.markedSeconds = std::max(0.0f, c.markedSeconds - kTick);
            c.scannedSeconds = std::max(0.0f, c.scannedSeconds - kTick);
            c.hiddenSeconds = std::max(0.0f, c.hiddenSeconds - kTick);
            c.doomedSeconds = std::max(0.0f, c.doomedSeconds - kTick);
            // Pack Leader: beasts and robots near their master heal.
            if (c.summoner >= 0 && c.fighting() && critters_[size_t(c.summoner)].packLeader &&
                HexGrid().distance(HexGrid().posOf(c.tile), HexGrid().posOf(critters_[size_t(c.summoner)].tile)) <= 6)
                c.regenCarry += (1.0f + c.maxHitPoints / 50.0f) * kTick;
            if (c.lifeSeconds > 0 && (c.lifeSeconds -= kTick) <= 0) {
                say(c.name + " runs dry and shuts down");
                c.tile = -1;
                continue;
            }
            // Mister Handy mends its builder while near.
            if (c.summonKind == AbilityId::MisterHandy && c.fighting() && c.summoner >= 0) {
                Critter& o = critters_[size_t(c.summoner)];
                HexGrid g;
                if (o.fighting() && g.distance(g.posOf(o.tile), g.posOf(c.tile)) <= 3)
                    o.regenCarry += (1.0f + c.level / 10.0f) * kTick;
            }
            c.weakSeconds = std::max(0.0f, c.weakSeconds - kTick);
            if (c.adrenalineSeconds > 0 && (c.adrenalineSeconds -= kTick) <= 0) c.adrenalineSeconds = 0, c.weakSeconds = 5.0f;
            if (c.persuadedSeconds > 0 && (c.persuadedSeconds -= kTick) <= 0) {
                c.persuadedSeconds = 0;
                c.faction = c.homeFaction;
                c.target = -1;
                for (Critter& o : critters_)
                    if (o.target == int(i)) o.target = -1;
                say(c.name + " turns back");
            }
            if (c.poisonSeconds > 0) {
                c.poisonSeconds -= kTick;
                c.regenCarry -= c.poisonPerSecond * kTick;
            }
            // A glowing one's radiation aura burns every foe within two hexes.
            if (c.auraPerSecond > 0 && c.fighting()) {
                HexGrid g;
                for (size_t j = 0; j < critters_.size(); ++j) {
                    Critter& o = critters_[j];
                    if (j == i || !o.fighting() || !factions_.hostile(c.faction, o.faction) ||
                        g.distance(g.posOf(o.tile), g.posOf(c.tile)) > 2 || o.kind == CreatureKind::Robot)
                        continue;
                    o.regenCarry -= c.auraPerSecond * kTick * (100 - std::clamp(o.gear[Property::PoisonResist], 0, 90)) / 100.0f;
                    if (o.lastAttacker < 0) o.lastAttacker = int(i);
                }
            }
            const int regen = c.gear[Property::LifeRegen] + c.gear[Property::Regenerating];
            if (regen > 0 && c.fighting()) c.regenCarry += regen / 5.0f * kTick;
            if (c.regenCarry >= 1.0f || c.regenCarry <= -1.0f) {
                const int whole = int(c.regenCarry);
                c.regenCarry -= float(whole);
                if (whole > 0) c.hitPoints = std::min(c.maxHitPoints, c.hitPoints + whole);
                else hurt(int(i), c.lastAttacker, -whole);
            }
            c.slowSeconds = std::max(0.0f, c.slowSeconds - kTick);
            c.fearSeconds = std::max(0.0f, c.fearSeconds - kTick);
        }
        c.animationTime += kTick;
        c.stepLeft = std::max(0.0f, c.stepLeft - kTick);
        // Back to standing when a move has played out and it isn't walking on.
        if (c.fighting() && c.animation != 0 && c.animationTime > 0.8f && moveTimer_[i] <= 0) animate(c, 0);
    }
    for (size_t i = 0; i < critters_.size(); ++i)
        if (critters_[i].fighting()) perceive(int(i));
    for (size_t i = 0; i < critters_.size(); ++i)
        if (critters_[i].fighting()) act(int(i));
    time_ += kTick;
}

float Skirmish::run(float seconds) {
    const float start = time_;
    while (time_ - start < seconds) {
        step();
        if (sidesStanding() <= 1) break;
    }
    return time_ - start;
}

}  // namespace canaveral
