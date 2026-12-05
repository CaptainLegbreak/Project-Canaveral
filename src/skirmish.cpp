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
        const auto path = findPath(level_, me.tile, tile, 200, [&](int t) { return occupied(t, i); }, true);
        if (!path.empty()) next = path.front();
    }
    if (next < 0 || occupied(next, i)) return;
    me.facing = g.direction(g.posOf(me.tile), g.posOf(next));
    me.fromTile = me.tile;
    me.stepLeft = me.secondsPerHex;
    me.tile = next;
    moveTimer_[i] = me.secondsPerHex;
    if (me.animation != 1) animate(me, 1);
    NoiseKind step = away ? NoiseKind::Run : NoiseKind::Step;
    if (me.sneaking && (!away || me.mods.silentRunning)) step = NoiseKind::SneakStep;
    noise(me.tile, step);
}

void Skirmish::hurt(int victim, int attacker, int damage) {
    Critter& v = critters_[victim];
    v.hitPoints -= damage;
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
            v.stagger = tuning_.staggerSeconds;
            animate(v, 14);  // hit from the front
        }
    } else {
        animate(v, 20);  // falls back, dead
        // What it carried falls where it fell.
        for (auto& [pid, n] : v.inventory)
            if (n > 0) ground_.push_back({v.tile, pid, n});
        v.inventory.clear();
        if (onDeath_) onDeath_(*this, v, attacker);
        if (attacker >= 0 && v.experience > 0 && factions_.hostile(critters_[attacker].faction, v.faction) &&
            critters_[attacker].faction != v.faction) {
            critters_[attacker].experienceEarned += v.experience;
            say(v.name + " dies (" + critters_[attacker].name + " earns " + std::to_string(v.experience) + " XP)");
        } else {
            say(v.name + " dies");
        }
    }
}

void Skirmish::attack(int i, int t) {
    Critter& me = critters_[i];
    Critter& o = critters_[t];
    HexGrid g;
    AttackInput a;
    a.skill = baseSkill(me.weapon.skill, me.special) + me.skillBonus + me.training[size_t(me.weapon.skill)] +
              me.mods.allSkills;
    a.strengthShortfall = me.weapon.minStrength - me.special[Stat::Strength];
    a.ranged = me.weapon.ranged;
    a.perception = me.special[Stat::Perception] + me.mods.perceptionForRange;
    a.distance = g.distance(g.posOf(me.tile), g.posOf(o.tile));
    a.targetArmorClass = std::max(0, o.armorClass + o.mods.armorClass);
    a.weaponAccuracy = me.weapon.attackRatingPercent / 5;  // Fallout's rules: a loot weapon's accuracy
    if (light_) a.light = light_->at(o.tile);
    me.facing = g.direction(g.posOf(me.tile), g.posOf(o.tile));
    animate(me, me.weapon.ranged && me.weapon.animationCode ? 45 : 16);  // fire, or punch and bite
    me.cooldown = std::max(0.25f, me.weapon.secondsPerAttack +
                                      (me.weapon.ranged ? me.mods.rangedAttackSeconds : me.mods.meleeAttackSeconds));
    const bool monster = balance().rules == Rules::Diablo2 && !me.character;
    if (monster) me.cooldown *= balance().monsterAttackPercent / 100.0f;
    // Diablo II's to-hit (balance.h), or Fallout 2's.
    const int chance =
        balance().rules == Rules::Diablo2
            ? diabloHitChance(attackRating(a.skill - 20 * std::max(0, a.strengthShortfall), me.level) *
                                  (100 + me.weapon.attackRatingPercent) / 100,
                              defenseRating(a.targetArmorClass, o.level), me.level, o.level)
            : chanceToHit(a);
    noise(me.tile, me.weapon.ranged ? NoiseKind::Gunshot : NoiseKind::Melee);
    bark(me, &FalloutAiPacket::attack);
    if (!rollPercent(chance, rng_)) {
        say(me.name + " misses " + o.name + " (" + std::to_string(chance) + "%)");
        bark(me, &FalloutAiPacket::miss);
        return;
    }
    DamageInput d;
    // A dropped weapon's enhanced and added damage (loot.h).
    d.minDamage = me.weapon.minDamage * (100 + me.weapon.enhancedDamage) / 100 + me.weapon.addedMin;
    d.maxDamage = std::max(d.minDamage, me.weapon.maxDamage * (100 + me.weapon.enhancedDamage) / 100 + me.weapon.addedMax);
    d.bonus = me.weapon.ranged ? me.mods.bonusRangedDamage : derive(me.special).meleeDamage + me.mods.bonusMeleeDamage;
    const int type = int(me.weapon.damageType);
    d.threshold = o.threshold[type];
    d.resistance = o.resistance[type] + o.mods.resistance[type];
    d.ammoMultiplier = me.weapon.ammoMultiplier;
    d.ammoDivisor = me.weapon.ammoDivisor;
    d.ammoResistanceModifier = me.weapon.ammoResistance;
    const int legendary = me.weapon.legendary;
    if (legendary == int(Property::Penetrating)) d.resistance = d.resistance * (100 - me.weapon.legendaryMin) / 100;
    const bool crit =
        (!monster || balance().monsterCriticals) &&
        rollPercent(criticalChance(derive(me.special).criticalChance + me.mods.criticalChance + me.weapon.criticalChance,
                                   BodyPart::Uncalled),
                    rng_);
    if (crit) d.criticalMultiplier = std::max(2, 4 + me.mods.criticalMultiplierHalves);
    int dmg = rollDamage(d, rng_);
    // The legendary effects that change the hit itself.
    if (legendary == int(Property::TwoShot)) dmg += rollDamage(d, rng_) * me.weapon.legendaryMin / 100;
    if (legendary == int(Property::Instigating) && o.hitPoints >= o.maxHitPoints) dmg *= 2;
    if (legendary == int(Property::Executioners) && o.hitPoints * 3 < o.maxHitPoints) dmg = dmg * 3 / 2;
    // Added energy damage, through the target's own threshold and resistance for that kind.
    if (me.weapon.energyMax > 0) {
        const int et = int(me.weapon.energyType);
        const int raw = std::uniform_int_distribution<int>(me.weapon.energyMin, me.weapon.energyMax)(rng_);
        dmg += std::max(0, raw - o.threshold[et]) * (100 - std::clamp(o.resistance[et] + o.mods.resistance[et], 0, 90)) / 100;
    }
    dmg = dmg * me.mods.damagePercent / 100;
    if (monster) dmg = std::max(dmg > 0 ? 1 : 0, dmg * balance().monsterDamagePercent / 100);
    say(me.name + (crit ? " critically hits " : " hits ") + o.name + " for " + std::to_string(dmg));
    hurt(t, i, dmg);
    // Life leech and Vampire's: the attacker heals part of what it dealt.
    const int leech = me.weapon.lifeLeech + (legendary == int(Property::Vampires) ? me.weapon.legendaryMin : 0);
    if (leech > 0 && dmg > 0 && me.alive()) me.hitPoints = std::min(me.maxHitPoints, me.hitPoints + std::max(1, dmg * leech / 100));
    // Explosive: the hit bursts on everyone next to where it landed.
    if (legendary == int(Property::Explosive) && dmg > 0) {
        const int at = o.tile;
        for (size_t j = 0; j < critters_.size(); ++j) {
            Critter& n = critters_[j];
            if (!n.alive() || n.escaped() || int(j) == i || g.distance(g.posOf(n.tile), g.posOf(at)) > 1) continue;
            const int et = int(DamageType::Explosion);
            const int raw = std::uniform_int_distribution<int>(me.weapon.legendaryMin, std::max(me.weapon.legendaryMin, me.weapon.legendaryMax))(rng_);
            const int burst = std::max(0, raw - n.threshold[et]) * (100 - std::clamp(n.resistance[et], 0, 90)) / 100;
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
        case AiAction::TakeCover: stepToward(i, d.tile, false); break;
        case AiAction::Flee:
            if (me.animation != 1) bark(me, &FalloutAiPacket::run);
            stepToward(i, d.tile, true);
            break;
        case AiAction::Attack:
            if (me.cooldown <= 0 && me.target >= 0) {
                const int dist = g.distance(g.posOf(me.tile), g.posOf(critters_[me.target].tile));
                if (dist <= me.weapon.range) attack(i, me.target);
                else stepToward(i, critters_[me.target].tile, false);
            }
            break;
        case AiAction::UseStimpak:
            --me.stimpaks;
            if (me.stimpakPid >= 0 && --me.inventory[me.stimpakPid] <= 0) me.inventory.erase(me.stimpakPid);
            animate(me, 11);
            say(me.name + " uses a stimpak: " + applyDrug(me, me.stimpak, rng_));
            break;
        case AiAction::UseChem:
            --me.chems;
            if (me.chemPid >= 0 && --me.inventory[me.chemPid] <= 0) me.inventory.erase(me.chemPid);
            animate(me, 11);
            me.usedChem = true;
            say(me.name + " takes " + me.chemName + ": " + applyDrug(me, me.chem, rng_));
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
    for (size_t i = 0; i < critters_.size(); ++i) {
        Critter& c = critters_[i];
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
