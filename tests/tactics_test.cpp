// The Tactics drawing order and the cutaway on a made-up house: a floor, four walls, a roof and a chimney on it, with
// a second house's roof next door.
#include "../src/tactics.h"
#include "../src/tacticsanim.h"
#include "../src/tacticsworld.h"

#include <cstdio>
#include <string>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #c); \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

int main() {
    // Drawing order: lower first, then by x, then by z.
    CHECK(tacticsDrawingOrder({0, 0, 0, 4, 1, 4}, {0, 1, 0, 4, 5, 4}) < 0);
    CHECK(tacticsDrawingOrder({0, 1, 0, 4, 5, 4}, {0, 0, 0, 4, 1, 4}) > 0);
    CHECK(tacticsDrawingOrder({0, 0, 0, 4, 4, 4}, {4, 0, 0, 8, 4, 4}) == -2);
    CHECK(tacticsDrawingOrder({0, 0, 4, 4, 4, 8}, {0, 0, 0, 4, 4, 4}) == 2);

    // Tiles: 0 floor, 1 wall, 2 roof, 3 object.
    TacticsMap m;
    m.tiles = {"floor", "wall", "roof", "object"};
    const std::vector<TacticsTileType> types{TacticsTileType::Floor, TacticsTileType::Wall, TacticsTileType::Roof,
                                             TacticsTileType::Object};
    auto put = [&](int tile, TacticsBox b) { m.placed.push_back({tile, b}); };
    put(0, {0, 0, 0, 40, 1, 40});    // 0 floor
    put(1, {0, 1, 0, 40, 20, 2});    // 1 back wall (low z)
    put(1, {0, 1, 38, 40, 20, 40});  // 2 front wall (high z, in front of the room)
    put(1, {0, 1, 0, 2, 20, 40});    // 3 left wall
    put(1, {38, 1, 0, 40, 20, 40});  // 4 right wall
    put(2, {0, 20, 0, 20, 22, 40});  // 5 roof, two halves
    put(2, {20, 20, 0, 40, 22, 40});  // 6
    put(3, {10, 22, 10, 14, 30, 14});  // 7 a chimney on the roof
    put(2, {60, 20, 0, 80, 22, 40});   // 8 next door's roof
    m.sizeX = 80, m.sizeY = 30, m.sizeZ = 40;
    const TacticsOccluders o = buildTacticsOccluders(m, types);
    CHECK(o.members.size() == 2);                          // the house and next door
    CHECK(o.of[5] == o.of[6] && o.of[7] == o.of[5]);       // both roof halves and the chimney together
    CHECK(o.of[1] == -1 && o.of[0] == -1);                 // walls and floor below the roof aren't part of it
    CHECK(o.of[8] != o.of[5]);

    // Outside: nothing cut away.
    const std::vector<uint8_t> outside = tacticsCutaway(m, types, o, {100, 0, 100, 104, 9, 104});
    for (uint8_t a : outside) CHECK(a == 255);
    // Inside: the roof and chimney go, next door stays, the front wall in front of the player fades, the back stays.
    const std::vector<uint8_t> inside = tacticsCutaway(m, types, o, {18, 1, 30, 22, 10, 34});
    CHECK(inside[5] == 0 && inside[6] == 0 && inside[7] == 0);
    CHECK(inside[8] == 255);
    CHECK(inside[2] == kTacticsFaded);
    CHECK(inside[1] == 255 && inside[0] == 255);
    // Fading: from outside to inside the roof goes over 0.3 s, not at once; the front wall keeps its circle.
    TacticsFader fade;
    fade.step(outside, 0.0f);
    CHECK(fade.at(5) == 255);
    fade.step(inside, 0.1f);
    CHECK(fade.at(5) > 150 && fade.at(5) < 255);  // a third of the way
    CHECK(fade.inHole[2] && !fade.inHole[5]);
    fade.step(inside, 0.1f);
    fade.step(inside, 0.1f);
    CHECK(fade.at(5) == 0 && fade.at(2) == kTacticsFaded);
    fade.step(outside, 0.1f);  // walking out: the wall comes back through its circle
    CHECK(fade.inHole[2] && fade.at(2) > kTacticsFaded && fade.at(2) < 255);
    for (int k = 0; k < 5; ++k) fade.step(outside, 0.1f);
    CHECK(fade.at(2) == 255 && !fade.inHole[2] && fade.at(5) == 255);
    // Animations: a character with some of Tactics' sequences.
    TacticsSprite guy;
    for (const char* n : {"StandBreathe", "StandBreatheRifle", "StandWalk", "StandWalkRifle", "StandRun",
                          "StandAttackRifleSingle", "StandAttackRifleBurst", "StandAttackPistolSingle",
                          "CrouchAttackRifleSingle", "CrouchWalk", "StandAttackClubSwing", "StandAttackUnarmedOne",
                          "StandRecoil", "Death", "DeathMelt", "DeathRiddled"})
        guy.sequences.push_back({n, {0}, 0});
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::Idle, 7) == "StandBreatheRifle");
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::Idle, 5) == "StandBreathe");  // no pistol pose
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::Walk, 7) == "StandWalkRifle");
    CHECK(tacticsSequence(guy, TacticsStance::Crouch, TacticsAction::Walk, 7) == "CrouchWalk");
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::AttackBurst, 7) == "StandAttackRifleBurst");
    CHECK(tacticsSequence(guy, TacticsStance::Crouch, TacticsAction::AttackBurst, 7) == "CrouchAttackRifleSingle");
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::AttackSingle, 6) == "StandAttackRifleSingle");  // SMG
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::AttackSingle, 3) == "StandAttackClubSwing");
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::AttackSingle, 0) == "StandAttackUnarmedOne");
    CHECK(tacticsSequence(guy, TacticsStance::Prone, TacticsAction::Hit, 7) == "StandRecoil");
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::Die, 7, DamageType::Plasma) == "DeathMelt");
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::Die, 7, DamageType::Fire) == "Death");
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::Die, 7, DamageType::Normal, true) == "DeathRiddled");
    CHECK(tacticsSequence(guy, TacticsStance::Stand, TacticsAction::Pickup, 7).empty());
    CHECK(std::string(tacticsWeaponKind(9)) == "Minigun" && std::string(tacticsWeaponKind(0)).empty());
    // Overlays and looks.
    guy.sequences.push_back({"DeathFire", {0}, 0});
    guy.sequences.push_back({"DeathFireOverlay", {0}, 0});
    CHECK(tacticsOverlay(guy, "DeathFire") == "DeathFireOverlay" && tacticsOverlay(guy, "Death").empty());
    const std::vector<Rgba> greys{{0, 0, 0, 255}, {128, 128, 128, 255}, {255, 255, 255, 128}};
    const std::vector<Rgba> red = tintPalette(greys, {200, 40, 40, 255}, 1.0f);
    CHECK(red.size() == 3 && red[0].r == 0 && red[1].r > red[1].g && red[2].a == 128);
    CHECK(tintPalette(greys, {200, 40, 40, 255}, 0.0f)[1].g == 128);
    const TacticsLook a = tacticsLook(7), b = tacticsLook(7);
    CHECK(a.skin.r == b.skin.r && a.hair.g == b.hair.g && a.clothingStrength == b.clothingStrength);
    int differ = 0;
    for (unsigned k = 0; k < 20; ++k) differ += tacticsLook(k).skin.r != tacticsLook(k + 1).skin.r;
    CHECK(differ >= 10);
    // Fallout's hex directions on Tactics' eight: east is right (3), west left (7), the others between.
    CHECK(tacticsDirFor(HexDir::E) == 3 && tacticsDirFor(HexDir::W) == 7);
    CHECK(tacticsDirFor(HexDir::NE) == 2 || tacticsDirFor(HexDir::NE) == 1);
    CHECK(tacticsDirFor(HexDir::SW) == 6 || tacticsDirFor(HexDir::SW) == 5);
    if (failures) return 1;
    std::printf("tactics: ok\n");
    return 0;
}
