// Fallout 2's encounter groups and tables, read from a hand-written worldmap.txt in the same format.
#include "../src/encounters.h"
#include "../src/hexgrid.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(x)                                                         \
    do {                                                                 \
        if (!(x)) {                                                      \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #x); \
            ++failures;                                                  \
        }                                                                \
    } while (0)

static const char* kText = R"([Data]
Frequent=38%

[Encounter: Raiders]  ; a comment
type_00=Ratio:35%, pid:16777252, Item:8{Wielded}, Item:40, Script:255
type_01=Ratio:65%, pid:16777249, Item:(2-5)7(wielded), Script:255
type_02=Dead, pid:16777220, Item:40, Script:256
type_03=pid:16777300, Item:(0-10)41, If(Player(Level) > 3)  ; the leader
type_04=pid:271, Distance:10                                  ; an item left lying, not a raider
team_num=45
position=Surrounding, Spacing:5, Distance:Player(Perception)

[Encounter: Dogs]
type_00=ratio:100%, pid:16777225
position=wedge, spacing:2, distance:4

[Encounter Table 0]
lookup_name=DstN
maps=Desert Encounter 1, Desert Encounter 2
enc_00=Chance:50%,Enc:(2-5) Raiders AMBUSH Player,Scenery:Normal,If(Player(Level) > 4)
enc_01=Chance:10%,Enc:(1-2) Raiders AND (3-4) Dogs
enc_02=Chance:1%,Special
enc_03=Chance:9%,Enc:(2-4) Dogs AND (1-2) Raiders FIGHTING Player
enc_04=Chance:9%,Enc:(2) Dogs FIGHTING (3) Raiders
)";

int main() {
    EncounterLibrary lib;
    CHECK(lib.parse(kText));
    CHECK(lib.groupCount() == 2);
    const EncounterGroup* r = lib.group("raiders");
    CHECK(r && r->critters.size() == 5 && r->team == 45 && r->position == "surrounding" && r->spacing == 5 &&
          r->distance == -1);
    if (r) {
        CHECK(r->critters[0].ratio == 35 && r->critters[0].pid == 16777252 && r->critters[0].items.size() == 2 &&
              r->critters[0].items[0].wielded && r->critters[0].items[0].pid == 8 && !r->critters[0].items[1].wielded);
        CHECK(r->critters[1].items[0].minCount == 2 && r->critters[1].items[0].maxCount == 5 &&
              r->critters[1].items[0].pid == 7 && r->critters[1].items[0].wielded);
        CHECK(r->critters[2].dead && r->critters[2].script == 256);
        CHECK(r->critters[3].ratio == -1 && r->critters[3].condition == "If(Player(Level) > 3)");
        // Five raiders with the leader allowed: the leader, the dead peasant, then four more by ratio.
        std::mt19937 rng(7);
        auto all = lib.roll(*r, 5, rng, [](const std::string&) { return true; });
        int living = 0, dead = 0, leaders = 0;
        for (const SpawnedCritter& s : all) {
            living += !s.dead && s.pid != 271;
            dead += s.dead;
            leaders += s.pid == 16777300;
            if (s.pid == 16777249) CHECK(s.wieldedPid == 7 && s.items[0].second >= 2 && s.items[0].second <= 5);
        }
        CHECK(living == 5 && dead == 1 && leaders == 1);
        // Below level 4 the leader stays home.
        auto low = lib.roll(*r, 3, rng, [](const std::string&) { return false; });
        int lowLeaders = 0, lowLiving = 0;
        for (const SpawnedCritter& s : low) {
            lowLeaders += s.pid == 16777300;
            lowLiving += !s.dead && s.pid != 271;
        }
        CHECK(lowLeaders == 0 && lowLiving == 3);
    }
    const EncounterGroup* d = lib.group("Dogs");
    CHECK(d && d->position == "wedge" && d->spacing == 2 && d->distance == 4);
    const EncounterTable* t = lib.table("DstN");
    CHECK(t && t->maps.size() == 2 && t->maps[1] == "Desert Encounter 2" && t->entries.size() == 5);
    if (t && t->entries.size() == 5) {
        const EncounterEntry& e = t->entries[0];
        CHECK(e.chance == 50 && e.ambush && e.parts.size() == 1 && e.parts[0].group == "Raiders" &&
              e.parts[0].minCount == 2 && e.parts[0].maxCount == 5 && e.condition == "If(Player(Level) > 4)");
        const EncounterEntry& two = t->entries[1];
        CHECK(!two.ambush && two.parts.size() == 2 && two.parts[1].group == "Dogs" && two.parts[1].minCount == 3);
        CHECK(t->entries[2].special && t->entries[2].parts.empty());
        CHECK(t->entries[3].ambush && !t->entries[3].fighting && t->entries[3].parts.size() == 2);
        CHECK(!t->entries[4].ambush && t->entries[4].fighting && t->entries[4].parts.size() == 2 &&
              t->entries[4].parts[1].minCount == 3 && t->entries[4].parts[1].group == "Raiders");
    }
    // Conditions.
    {
        std::mt19937 rng(3);
        EncounterContext ctx;
        ctx.playerLevel = 5;
        ctx.global = [](int n) { return n == 1 ? 2 : n == 0 ? -600 : 0; };
        CHECK(conditionHolds("", ctx, rng));
        CHECK(conditionHolds("If(Player(Level) > 4)", ctx, rng));
        CHECK(!conditionHolds("If(Player(Level) < 4)", ctx, rng));
        CHECK(conditionHolds("If(Global(1) > 1) And If(Player(Level) < 7)", ctx, rng));
        CHECK(!conditionHolds("If(Global(1) > 1) And If(Player(Level) > 6) And If(Player(Level) < 13)", ctx, rng));
        CHECK(conditionHolds("If(Global(0) < -500)", ctx, rng));
        CHECK(!conditionHolds("If (Global(1) < 0)", ctx, rng));
        CHECK(conditionHolds("If(Global(386) == 0)", ctx, rng) && !conditionHolds("If(Global(386) == 1)", ctx, rng));
        int heads = 0;
        for (int k = 0; k < 1000; ++k) heads += conditionHolds("If(Rand(10%))", ctx, rng);
        CHECK(heads > 50 && heads < 150);
    }
    // maps.txt.
    CHECK(mapFileFor("[Map 000]\nlookup_name=Desert Encounter 1\nmap_name=desert1  ; x\n[Map 001]\n"
                     "lookup_name=Desert Encounter 10\nmap_name=desrt10\n",
                     "desert encounter 10") == "desrt10");
    // Placing: five raiders surround a player in the open, none on him or on each other, about 6 hexes out.
    {
        HexGrid g;
        EncounterGroup grp;
        grp.position = "surrounding";
        std::mt19937 rng(5);
        const int me = g.tileOf({100, 100});
        auto tiles = placeGroup(grp, 5, me, 6, [](int) { return true; }, rng);
        CHECK(tiles.size() == 5);
        for (size_t i = 0; i < tiles.size(); ++i) {
            const int d = g.distance(g.posOf(tiles[i]), g.posOf(me));
            CHECK(d >= 4 && d <= 8);
            for (size_t j = 0; j < i; ++j) CHECK(tiles[i] != tiles[j]);
        }
        grp.position = "wedge";
        grp.spacing = 2;
        tiles = placeGroup(grp, 4, me, 5, [](int) { return true; }, rng);
        CHECK(tiles.size() == 4 && g.distance(g.posOf(tiles[0]), g.posOf(me)) == 5);
        // Nowhere to stand: nobody placed.
        CHECK(placeGroup(grp, 3, me, 5, [](int) { return false; }, rng).empty());
    }
    // Diablo II's area level: the mean of each entry's mean monster level (raiders level 6, dogs level 2 here, about
    // 4.5), stretched to Diablo II's spread: low, as an early area's.
    {
        const EncounterTable* t = lib.table("DstN");
        CHECK(t);
        if (t) {
            auto levelOf = [](int pid) { return pid == 16777225 ? 2 : 6; };
            const int area = lib.areaLevel(*t, levelOf);
            CHECK(area >= 2 && area <= 8);
        }
    }
    if (failures) return 1;
    std::printf("encounters: ok\n");
    return 0;
}
