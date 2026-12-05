// The decision layer of Canaveral's AI: what a critter does next, from what it knows. Movement, pathing and animation
// carry the decision out; this only chooses. It is the owner's list made into rules:
//   - smart: it investigates what it noticed, searches where it last saw you, fights from cover when it has the
//     animations for it, and gives up a search after a while;
//   - morale: it flees when badly hurt or outmatched, uses stimpaks and chems, throws grenades at groups, and calls for
//     help (no surrender);
//   - telegraphing: every big move has a wind-up the player can see and answer (a grenade's throw, a shout, a
//     stimpak), returned with the decision so the animation can show it;
//   - followers: Fallout 2's combat settings (when to run away, how far to stay, which chems to use) become the same
//     knobs enemies' packets set.
#pragma once

#include "perception.h"

namespace canaveral {

enum class AiMode { Idle, Investigate, Search, Fight, Flee };
enum class AiAction {
    Wait,         // idle, or holding position
    LookToward,   // turn to `tile` (suspicious: the "?")
    MoveTo,       // walk or run to `tile`
    Attack,
    TakeCover,    // move to the cover hex in `tile`
    UseStimpak,
    UseChem,
    ThrowGrenade, // at `tile`
    CallForHelp,  // shout (noise.h raiseAlarm)
    Flee,         // run from `tile`
};

// What kind of fighter a critter is: Fallout's AI packets, reduced to the knobs Canaveral uses.
// Who a companion goes for: Fallout 2's "attack who" (anyone; whoever is attacking the leader; the strongest; the
// weakest; the closest).
enum class AttackWho { Any, AttackingLeader, Strongest, Weakest, Closest };
// Where it stays: close to the leader (within three hexes), charging in, sniping from range, on its own, or where it
// stands.
enum class CompanionDistance { OnYourOwn, StayClose, Charge, Snipe, Stay };
constexpr int kStayCloseHexes = 3;

struct AiPacket {
    int fleeAtHealthPercent = 25;     // run away at or below this much health left (0: never)
    int stimpakAtHealthPercent = 50;  // heal at or below this (0: never)
    bool usesChems = false;           // combat chems (Buffout, Psycho, Jet) when a fight starts going badly
    bool usesGrenades = false;
    bool takesCover = false;          // only critters with the crouch/cover animations
    bool callsForHelp = true;
    bool fleesWhenOutmatched = true;
    int preferredRange = 1;           // hexes it tries to fight from (1: melee)
    float searchSeconds = 20.0f;      // how long it searches before calming down
    // Fallout 2's party member settings (the companion's combat control panel).
    AttackWho attackWho = AttackWho::Any;
    CompanionDistance distance = CompanionDistance::OnYourOwn;
    int leader = -1;  // the critter it follows (the player), -1: nobody
};

struct AiSituation {
    int hitPoints = 1, maxHitPoints = 1;
    Awareness awareness = Awareness::Unaware;
    int lastSeenTile = -1;
    bool targetVisible = false;
    int targetTile = -1;
    int targetDistance = 0;
    float secondsSinceSeen = 0;
    int allies = 0;              // its side, fighting nearby (not counting itself)
    int enemies = 1;             // hostile fighters it knows of
    int enemiesNearTarget = 0;   // others within a grenade's blast of the target (not counting the target)
    bool hasStimpak = false;
    bool hasChem = false;
    bool usedChem = false;       // already under a chem
    bool hasGrenade = false;
    bool allyGrenadeAtTarget = false;
    bool allyInBlast = false;          // a friend (or itself) within a grenade's blast of the target  // an ally is already throwing (or just threw) at the target's group
    int coverTile = -1;          // a hex in cover from the target, if one is close
    bool inCover = false;
    bool calledForHelp = false;
    bool alliesUnaware = false;  // someone on its side who could still be called
};

struct AiDecision {
    AiMode mode = AiMode::Idle;
    AiAction action = AiAction::Wait;
    int tile = -1;
    float telegraphSeconds = 0;  // the wind-up shown before the action happens (0: none)
};

AiDecision decide(const AiPacket& packet, const AiSituation& s);

// Fallout 2's follower combat settings.
enum class RunAway { AbjectCoward, FingerHurts, Bleeding, NotFeelingGood, SeriouslyInjured, Never };
enum class StayDistance { StayClose, Charge, Snipe, OnYourOwn, StayPut };
enum class ChemUse { Clean, StimsWhenHurtLittle, StimsWhenHurtLots, SometimesAnything, AnytimeAnything };

struct FollowerSettings {
    RunAway runAway = RunAway::Bleeding;
    StayDistance distance = StayDistance::StayClose;
    ChemUse chems = ChemUse::StimsWhenHurtLots;
    bool throwsGrenades = false;
};

// The packet a follower fights with under these settings, starting from its own.
AiPacket followerPacket(AiPacket base, const FollowerSettings& f);

}  // namespace canaveral
