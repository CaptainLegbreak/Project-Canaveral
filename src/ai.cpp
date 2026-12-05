#include "ai.h"

#include <algorithm>

namespace canaveral {

namespace {

constexpr float kGrenadeWindup = 0.8f;
constexpr float kShoutWindup = 0.5f;
constexpr float kStimpakWindup = 0.6f;
constexpr float kChemWindup = 0.6f;

int healthPercent(const AiSituation& s) {
    return s.maxHitPoints > 0 ? 100 * std::max(0, s.hitPoints) / s.maxHitPoints : 0;
}

}  // namespace

AiDecision decide(const AiPacket& p, const AiSituation& s) {
    AiDecision d;
    const int health = healthPercent(s);

    if (s.awareness == Awareness::Unaware) return d;  // idle: its own routine (wander, guard, sleep)

    if (s.awareness == Awareness::Suspicious) {
        // The telegraph of noticing something: it turns first, then goes to look.
        d.mode = AiMode::Investigate;
        d.tile = s.lastSeenTile;
        d.action = s.secondsSinceSeen < 1.5f ? AiAction::LookToward : AiAction::MoveTo;
        return d;
    }

    // Alerted.
    if (!s.targetVisible) {
        d.mode = AiMode::Search;
        if (s.secondsSinceSeen >= p.searchSeconds) return d;  // search over: the caller calms its meter
        d.action = AiAction::MoveTo;
        d.tile = s.lastSeenTile;
        if (p.callsForHelp && !s.calledForHelp && s.alliesUnaware) {
            d.action = AiAction::CallForHelp;
            d.tile = -1;
            d.telegraphSeconds = kShoutWindup;
        }
        return d;
    }

    d.mode = AiMode::Fight;
    // Morale first: badly hurt, or alone against a crowd and hurt.
    const bool outmatched = s.enemies >= s.allies + 3 || (s.enemies > s.allies + 1 && health < 60);
    if ((p.fleeAtHealthPercent > 0 && health <= p.fleeAtHealthPercent && !(s.hasStimpak && p.stimpakAtHealthPercent > 0)) ||
        (p.fleesWhenOutmatched && outmatched)) {
        d.mode = AiMode::Flee;
        d.action = AiAction::Flee;
        d.tile = s.targetTile;
        return d;
    }
    if (p.stimpakAtHealthPercent > 0 && health <= p.stimpakAtHealthPercent && s.hasStimpak) {
        // Heal from cover if it can get there first.
        if (p.takesCover && !s.inCover && s.coverTile >= 0) {
            d.action = AiAction::TakeCover;
            d.tile = s.coverTile;
            return d;
        }
        d.action = AiAction::UseStimpak;
        d.telegraphSeconds = kStimpakWindup;
        return d;
    }
    if (p.callsForHelp && !s.calledForHelp && s.alliesUnaware) {
        d.action = AiAction::CallForHelp;
        d.telegraphSeconds = kShoutWindup;
        return d;
    }
    if (p.usesChems && s.hasChem && !s.usedChem && (health < 75 || s.enemies > s.allies + 1)) {
        d.action = AiAction::UseChem;
        d.telegraphSeconds = kChemWindup;
        return d;
    }
    if (p.usesGrenades && s.hasGrenade && !s.allyGrenadeAtTarget && !s.allyInBlast && s.enemiesNearTarget >= 1 && s.targetDistance >= 3) {
        d.action = AiAction::ThrowGrenade;
        d.tile = s.targetTile;
        d.telegraphSeconds = kGrenadeWindup;
        return d;
    }
    if (p.takesCover && p.preferredRange > 1 && !s.inCover && s.coverTile >= 0) {
        d.action = AiAction::TakeCover;
        d.tile = s.coverTile;
        return d;
    }
    if (s.targetDistance > p.preferredRange) {
        d.action = AiAction::MoveTo;
        d.tile = s.targetTile;
        return d;
    }
    d.action = AiAction::Attack;
    d.tile = s.targetTile;
    return d;
}

AiPacket followerPacket(AiPacket p, const FollowerSettings& f) {
    // Run away: how much health left before it bolts (Fallout 2's names, Canaveral's thresholds).
    switch (f.runAway) {
        case RunAway::AbjectCoward: p.fleeAtHealthPercent = 100; break;
        case RunAway::FingerHurts: p.fleeAtHealthPercent = 90; break;
        case RunAway::Bleeding: p.fleeAtHealthPercent = 60; break;
        case RunAway::NotFeelingGood: p.fleeAtHealthPercent = 40; break;
        case RunAway::SeriouslyInjured: p.fleeAtHealthPercent = 25; break;
        case RunAway::Never: p.fleeAtHealthPercent = 0; break;
    }
    p.fleesWhenOutmatched = f.runAway != RunAway::Never && f.runAway != RunAway::SeriouslyInjured;
    switch (f.chems) {
        case ChemUse::Clean: p.stimpakAtHealthPercent = 0; p.usesChems = false; break;
        case ChemUse::StimsWhenHurtLittle: p.stimpakAtHealthPercent = 75; p.usesChems = false; break;
        case ChemUse::StimsWhenHurtLots: p.stimpakAtHealthPercent = 40; p.usesChems = false; break;
        case ChemUse::SometimesAnything: p.stimpakAtHealthPercent = 50; p.usesChems = true; break;
        case ChemUse::AnytimeAnything: p.stimpakAtHealthPercent = 75; p.usesChems = true; break;
    }
    switch (f.distance) {
        case StayDistance::Charge: p.preferredRange = 1; break;
        case StayDistance::Snipe: p.preferredRange = std::max(p.preferredRange, 10); break;
        default: break;  // staying close or put is the movement layer's leash, not the fight's range
    }
    p.usesGrenades = f.throwsGrenades;
    p.callsForHelp = false;  // followers fight beside the player, they don't raise alarms
    return p;
}

}  // namespace canaveral
