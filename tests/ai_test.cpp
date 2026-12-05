// Checks the AI's choices: noticing, searching, calling for help, healing, chems, grenades, cover, fleeing, and
// Fallout 2's follower settings.
#include "../src/ai.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c);     \
            ++failures;                                             \
        }                                                           \
    } while (0)

int main() {
    AiPacket raider;
    raider.usesGrenades = true;
    raider.usesChems = true;
    raider.takesCover = true;
    raider.preferredRange = 6;

    AiSituation s;
    s.hitPoints = s.maxHitPoints = 40;
    CHECK(decide(raider, s).mode == AiMode::Idle);

    // Suspicious: turns first (the "?"), then goes to look.
    s.awareness = Awareness::Suspicious;
    s.lastSeenTile = 500;
    AiDecision d = decide(raider, s);
    CHECK(d.mode == AiMode::Investigate && d.action == AiAction::LookToward && d.tile == 500);
    s.secondsSinceSeen = 3;
    CHECK(decide(raider, s).action == AiAction::MoveTo);

    // Alerted but lost sight: calls the others, then searches, then gives up.
    s.awareness = Awareness::Alerted;
    s.alliesUnaware = true;
    d = decide(raider, s);
    CHECK(d.mode == AiMode::Search && d.action == AiAction::CallForHelp && d.telegraphSeconds > 0);
    s.calledForHelp = true;
    d = decide(raider, s);
    CHECK(d.action == AiAction::MoveTo && d.tile == 500);
    s.secondsSinceSeen = 25;
    CHECK(decide(raider, s).action == AiAction::Wait);

    // In a fight: cover first for a ranged fighter, then shoot.
    s.targetVisible = true;
    s.secondsSinceSeen = 0;
    s.targetTile = 700;
    s.targetDistance = 5;
    s.coverTile = 650;
    d = decide(raider, s);
    CHECK(d.mode == AiMode::Fight && d.action == AiAction::TakeCover && d.tile == 650);
    s.inCover = true;
    CHECK(decide(raider, s).action == AiAction::Attack);
    // A group around the target: a grenade, with its wind-up.
    s.enemiesNearTarget = 2;
    s.hasGrenade = true;
    d = decide(raider, s);
    CHECK(d.action == AiAction::ThrowGrenade && d.tile == 700 && d.telegraphSeconds >= 0.5f);
    // Not when an ally's grenade is already on its way there: it shoots instead.
    s.allyGrenadeAtTarget = true;
    CHECK(decide(raider, s).action == AiAction::Attack);
    s.allyGrenadeAtTarget = false;
    // Never into a fight where a friend would be caught in the blast.
    s.allyInBlast = true;
    CHECK(decide(raider, s).action == AiAction::Attack);
    s.allyInBlast = false;
    s.hasGrenade = false;
    // Hurt: a chem, then a stimpak when worse.
    s.hitPoints = 28;
    s.hasChem = true;
    CHECK(decide(raider, s).action == AiAction::UseChem);
    s.usedChem = true;
    s.hitPoints = 18;
    s.hasStimpak = true;
    CHECK(decide(raider, s).action == AiAction::UseStimpak);
    // Nearly dead with no stimpak: runs.
    s.hasStimpak = false;
    s.hitPoints = 8;
    d = decide(raider, s);
    CHECK(d.mode == AiMode::Flee && d.action == AiAction::Flee);
    // Outmatched: runs even when healthy.
    s.hitPoints = 40;
    s.enemies = 4;
    s.allies = 0;
    CHECK(decide(raider, s).mode == AiMode::Flee);
    // A melee animal with no morale charges and bites.
    AiPacket dog;
    dog.fleeAtHealthPercent = 0;
    dog.fleesWhenOutmatched = false;
    dog.callsForHelp = false;
    s.targetDistance = 4;
    s.inCover = false;
    d = decide(dog, s);
    CHECK(d.action == AiAction::MoveTo && d.tile == 700);
    s.targetDistance = 1;
    CHECK(decide(dog, s).action == AiAction::Attack);

    // Followers: Fallout 2's settings.
    FollowerSettings f;
    f.runAway = RunAway::Never;
    f.chems = ChemUse::Clean;
    f.distance = StayDistance::Snipe;
    AiPacket sulik = followerPacket(AiPacket{}, f);
    CHECK(sulik.fleeAtHealthPercent == 0 && !sulik.fleesWhenOutmatched && sulik.stimpakAtHealthPercent == 0);
    CHECK(sulik.preferredRange >= 10 && !sulik.callsForHelp);
    f.runAway = RunAway::AbjectCoward;
    f.chems = ChemUse::AnytimeAnything;
    AiPacket coward = followerPacket(AiPacket{}, f);
    CHECK(coward.fleeAtHealthPercent == 100 && coward.usesChems);
    AiSituation hurt;
    hurt.awareness = Awareness::Alerted;
    hurt.targetVisible = true;
    hurt.hitPoints = hurt.maxHitPoints = 30;
    CHECK(decide(coward, hurt).mode == AiMode::Flee);

    if (failures) return 1;
    std::printf("ai: ok\n");
    return 0;
}
