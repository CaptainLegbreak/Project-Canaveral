// Checks faction stances (raiders against wildlife, wildlife against all), provocation, and target choice.
#include "../src/factions.h"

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
    Factions f = Factions::canaveralDefaults();
    const int player = f.find("Player"), settlers = f.find("Settlers"), raiders = f.find("Raiders"),
              wildlife = f.find("Wildlife"), insects = f.find("Insects"), robots = f.find("Robots");
    CHECK(player == 0 && robots == 5 && f.find("Nobody") == -1);
    CHECK(f.stance(raiders, raiders) == Stance::Friendly);
    CHECK(f.hostile(raiders, wildlife) && f.hostile(wildlife, raiders));
    CHECK(f.hostile(raiders, player) && f.hostile(raiders, settlers));
    CHECK(f.hostile(wildlife, player) && f.hostile(insects, settlers) && f.hostile(wildlife, insects));
    CHECK(f.stance(player, settlers) == Stance::Friendly);
    CHECK(f.stance(player, robots) == Stance::Neutral && f.stance(raiders, robots) == Stance::Neutral);
    CHECK(f.hostile(wildlife, robots));  // wildlife attacks anything
    // Shooting a robot makes the robots hostile; shooting a settler turns friends into enemies.
    CHECK(f.provoke(player, robots) && f.hostile(robots, player));
    CHECK(!f.provoke(player, robots));
    CHECK(f.provoke(player, settlers) && f.hostile(settlers, player));
    // A faction added later starts neutral to the others, keeping the stances set so far.
    const int ghouls = f.add("Ghouls");
    CHECK(f.stance(ghouls, player) == Stance::Neutral && f.hostile(ghouls, wildlife) && f.hostile(raiders, settlers));

    // Target choice for a raider: a visible enemy, preferring whoever is hurting it.
    Factions g = Factions::canaveralDefaults();
    std::vector<TargetCandidate> c(4);
    c[0] = {g.find("Raiders"), 2, true};        // a friend: never
    c[1] = {g.find("Wildlife"), 3, true};       // a gecko close by
    c[2] = {g.find("Player"), 7, true, true, 12};  // the player, shooting it
    c[3] = {g.find("Wildlife"), 1, false};      // unseen
    CHECK(chooseTarget(g, g.find("Raiders"), c) == 2);
    // Without the player's shots, the gecko.
    c[2].attackingMe = false;
    c[2].damageDealtToMe = 0;
    CHECK(chooseTarget(g, g.find("Raiders"), c) == 1);
    // Sticks with the current target unless another is clearly better.
    c[2].current = true;
    CHECK(chooseTarget(g, g.find("Raiders"), c) == 2);
    c[1].attackingMe = true;
    CHECK(chooseTarget(g, g.find("Raiders"), c) == 1);
    // Nobody hostile in sight.
    std::vector<TargetCandidate> none{{g.find("Raiders"), 1, true}, {g.find("Robots"), 1, true}};
    CHECK(chooseTarget(g, g.find("Raiders"), none) == -1);

    if (failures) return 1;
    std::printf("factions: ok\n");
    return 0;
}
