// The world map read from hand-written worldmap.txt and city.txt in Fallout 2's format, and travel across it.
#include "../src/worldmap.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(x)                                                              \
    do {                                                                      \
        if (!(x)) {                                                           \
            std::printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #x); \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

int main() {
    // Two tiles across; tile 0 is desert with frequent encounters by day and none at night, tile 1 is mountains
    // with no encounters.
    std::string wm = "[Data]\nForced=100%\nFrequent=38%\nRare=4%\nNone=0%\nterrain_types=Desert:1, Mountain:2, City:1, Ocean:1\n"
                     "[Encounter: Rats]\ntype_00=ratio:100%, pid:16777227\n"
                     "[Encounter Table 0]\nlookup_name=DstN\nmaps=Desert Encounter 1\nenc_00=Chance:100%,Enc:(2-3) Rats AMBUSH Player\n"
                     "[Tile Data]\nnum_horizontal_tiles=2\n[Tile 0]\n";
    for (int x = 0; x < 7; ++x)
        for (int y = 0; y < 6; ++y)
            wm += std::to_string(x) + "_" + std::to_string(y) + "=Desert,No_Fill,Forced,Forced,None,DstN\n";
    wm += "[Tile 1]\n";
    for (int x = 0; x < 7; ++x)
        for (int y = 0; y < 6; ++y)
            wm += std::to_string(x) + "_" + std::to_string(y) + "=Mountain,No_Fill,Rare,Rare,Rare\n";
    const std::string city = "[Area 00]\narea_name=Arroyo\nworld_pos=25,25 ; west\nstart_state=On\n"
                             "[Area 01]\narea_name=Klamath\nworld_pos=625,25\nstart_state=Off\n";
    WorldMap map;
    CHECK(map.parse(wm, city));
    CHECK(map.width() == 14 && map.height() == 6);
    CHECK(map.square(0, 0) && map.square(0, 0)->terrain == Terrain::Desert && map.square(0, 0)->chance[0] == 100 &&
          map.square(0, 0)->chance[2] == 0 && map.square(0, 0)->table == "DstN");
    CHECK(map.square(8, 3) && map.square(8, 3)->terrain == Terrain::Mountain && map.square(8, 3)->chance[1] == 4 &&
          map.square(8, 3)->table.empty());
    CHECK(map.cost(Terrain::Mountain) == 2 && !map.square(14, 0));
    const WorldArea* a = map.area("arroyo");
    CHECK(a && a->x == 25 && a->y == 25 && a->startsKnown && !map.area("Klamath")->startsKnown);
    CHECK(dayPart(8 * 60) == 0 && dayPart(13 * 60) == 1 && dayPart(23 * 60) == 2 && dayPart(3 * 60) == 2);

    EncounterLibrary enc;
    CHECK(enc.parse(wm));
    EncounterContext ctx;
    std::mt19937 rng(1);
    TravelOptions opt;
    // By day the first desert square entered stops the party for the rats.
    JourneyStop s = travel(map, enc, 25, 25, 625, 25, opt, ctx, rng);
    CHECK(s.encounter && s.table == "DstN" && s.x >= 50 && s.x < 100 && s.minutes > 0);
    // At night the desert is quiet; the mountains (no table) never stop it; the mountain half takes twice as long.
    opt.startMinuteOfDay = 22 * 60;
    opt.pixelsPerHour = 1000.0f;  // the whole way inside the night
    s = travel(map, enc, 25, 25, 625, 25, opt, ctx, rng);
    CHECK(!s.encounter && s.x == 625 && s.y == 25);
    const int desertMinutes = travel(map, enc, 25, 25, 325, 25, opt, ctx, rng).minutes;
    const int mountainMinutes = travel(map, enc, 375, 25, 675, 25, opt, ctx, rng).minutes;
    CHECK(mountainMinutes >= 2 * desertMinutes - 2 && mountainMinutes <= 2 * desertMinutes + 2);
    // A scout who always slips past never stops.
    opt.startMinuteOfDay = 8 * 60;
    opt.pixelsPerHour = 10.0f;
    opt.avoidChance = 100;
    CHECK(!travel(map, enc, 25, 25, 325, 25, opt, ctx, rng).encounter);
    if (failures) return 1;
    std::printf("worldmap: ok\n");
    return 0;
}
