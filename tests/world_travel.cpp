// Travels Fallout 2's world map from your install: from one place to another, stopping for every encounter the
// squares roll on the way (the party is assumed to come through each and walk on), with the game clock.
// Usage: world_travel <Fallout 2 folder> <from area> <to area> [player level, default 4] [seed] [Outdoorsman avoid %]
#include "../src/dat.h"
#include "../src/dialogue.h"
#include "../src/worldmap.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>

using namespace canaveral;

static std::string readText(DatArchive& d, const char* path) {
    std::vector<uint8_t> b;
    return d.read(path, &b) ? std::string(b.begin(), b.end()) : std::string();
}

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    auto master = DatArchive::open(std::string(argv[1]) + "/master.dat");
    if (!master) master = DatArchive::open(std::string(argv[1]) + "/MASTER.DAT");
    if (!master) return 1;
    const std::string wm = readText(*master, "DATA\\WORLDMAP.TXT");
    WorldMap map;
    EncounterLibrary enc;
    if (!map.parse(wm, readText(*master, "DATA\\CITY.TXT")) || !enc.parse(wm)) {
        std::printf("cannot read the world map\n");
        return 1;
    }
    const int masks = map.loadWalkMasks([&](const std::string& name, std::vector<uint8_t>* out) {
        std::string upper = name;
        for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
        return master->read("DATA\\" + upper + ".MSK", out);
    });
    const WorldArea* from = map.area(argv[2]);
    const WorldArea* to = map.area(argv[3]);
    if (!from || !to) {
        std::printf("no such place\n");
        return 1;
    }
    std::vector<int> globals;
    for (const auto& [name, value] : parseGameVariables(readText(*master, "DATA\\VAULT13.GAM"))) globals.push_back(value);
    EncounterContext ctx;
    ctx.playerLevel = argc > 4 ? std::atoi(argv[4]) : 4;
    ctx.global = [&globals](int n) { return n >= 0 && n < int(globals.size()) ? globals[size_t(n)] : 0; };
    std::mt19937 rng(argc > 5 ? unsigned(std::atoi(argv[5])) : 1u);
    TravelOptions opt;
    opt.avoidChance = argc > 6 ? std::atoi(argv[6]) : 0;
    const auto way = map.route(from->x, from->y, to->x, to->y);
    std::printf("%dx%d squares, %d walk masks, %zu places; %s (%d,%d) to %s (%d,%d), %zu waypoints\n", map.width(),
                map.height(), masks, map.areas().size(),
                from->name.c_str(), from->x, from->y, to->name.c_str(), to->x, to->y, way.size());
    int x = from->x, y = from->y, clock = opt.startMinuteOfDay, encounters = 0;
    for (int leg = 0; leg < 50; ++leg) {
        opt.startMinuteOfDay = clock;
        const JourneyStop s = travel(map, enc, x, y, to->x, to->y, opt, ctx, rng);
        if (s.unreachable) {
            std::printf("no way to %s on foot\n", to->name.c_str());
            return 0;
        }
        clock += s.minutes;
        const int day = clock / 1440 + 1, hh = (clock % 1440) / 60, mm = clock % 60;
        if (!s.encounter) {
            std::printf("day %d %02d:%02d: arrived at %s after %d encounters\n", day, hh, mm, to->name.c_str(), encounters);
            return 0;
        }
        ++encounters;
        std::printf("day %d %02d:%02d at (%d,%d), %s:", day, hh, mm, s.x, s.y, s.table.c_str());
        for (const EncounterPart& p : s.encounter->parts) std::printf(" %d-%d %s", p.minCount, p.maxCount, p.group.c_str());
        std::printf("%s\n", s.encounter->ambush ? " (ambush)" : s.encounter->fighting ? " (fighting each other)" : "");
        x = s.x;
        y = s.y;
        clock += 30;  // the encounter itself
    }
    return 0;
}
