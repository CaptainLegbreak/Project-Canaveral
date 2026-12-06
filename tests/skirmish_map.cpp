// Runs raiders against geckos on a real map: the raiders start at the map's entrance, the geckos a walk away, and the
// map's walls, scenery and lights (at the given ambient) shape who sees and hears whom. Prints the fight's log and a
// summary over many seeds.
// Usage: skirmish_map <Fallout folder> <MAP> [ambient 0..65536] [seeds] [enemy critter name, e.g. Radscorpion]
// Raiders and the enemy come from the install's critter prototypes when it has them.
#include "../src/dat.h"
#include "../src/loadout.h"
#include "../src/monsters.h"
#include "../src/pathing.h"
#include "../src/skirmish.h"

#include <cstdio>
#include <cstdlib>
#include <deque>

using namespace canaveral;

static std::unique_ptr<DatArchive> openMaster(const std::string& dir) {
    for (const char* f : {"MASTER.DAT", "master.dat"}) {
        auto dat = DatArchive::open(dir + "/" + f);
        if (dat) return dat;
    }
    return nullptr;
}

// Walkable hexes by walking distance from `start`.
static std::vector<int> walkDistances(const LevelElevation& le, int start) {
    HexGrid g;
    std::vector<int> d(g.tileCount(), -1);
    std::deque<int> q{start};
    d[start] = 0;
    while (!q.empty()) {
        const int t = q.front();
        q.pop_front();
        for (int k = 0; k < kHexDirCount; ++k) {
            const HexPos p = g.neighbor(g.posOf(t), static_cast<HexDir>(k));
            if (!g.contains(p)) continue;
            const int n = g.tileOf(p);
            if (d[n] >= 0 || (le.block[n] & kBlockMove)) continue;
            d[n] = d[t] + 1;
            q.push_back(n);
        }
    }
    return d;
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    auto dat = openMaster(argv[1]);
    if (!dat) return 1;
    const int ambient = argc > 3 ? std::atoi(argv[3]) : kLightMax;
    const int seeds = argc > 4 ? std::atoi(argv[4]) : 50;
    std::vector<uint8_t> bytes;
    FalloutMap map;
    MapContents contents;
    ProtoKinds kinds(dat.get());
    if (!dat->read(std::string("MAPS\\") + argv[2], &bytes) || !parseMapTiles(bytes, &map) ||
        !parseMapContents(bytes, map, kinds, &contents)) {
        std::printf("cannot read %s\n", argv[2]);
        return 1;
    }
    const Level level = buildLevel(map, contents);
    // The raiders' kit from the install's own prototypes, where it has them.
    ItemLibrary items;
    items.load(*dat);
    const ItemProto* pistol = items.byName("10mm Pistol");
    const ItemProto* ammo = items.byName("10mm JHP");
    const ItemProto* leather = items.byName("Leather Armor");
    const ItemProto* stim = items.byName("Stimpak");
    const ItemProto* buffout = items.byName("Buffout");
    const ItemProto* frag = items.byName("Grenade (Frag)");
    if (!frag) frag = items.byName("Frag Grenade");
    CritterLibrary crits;
    crits.load(*dat);
    const CritterProto* raiderProto = crits.byName("Raider");
    const CritterProto* enemyProto = argc > 5 ? crits.byName(argv[5]) : nullptr;
    if (argc > 5 && !enemyProto) std::printf("no critter named %s; using the built-in gecko\n", argv[5]);
    std::printf("kit from the install: %s, %s, %s, %s, %s, %s\n", pistol ? "pistol" : "-", ammo ? "JHP" : "-",
                leather ? "leather armor" : "-", stim ? "stimpak" : "-", buffout ? "buffout" : "-", frag ? "frag" : "-");
    const int e = level.entranceElevation;
    const LevelElevation& le = level.elevations[e];
    const LightMap light = computeLights(contents, e, &le, ambient);
    const auto dist = walkDistances(le, level.entranceTile);
    // Raiders on the entrance and a hex beside it; geckos together about 20 hexes' walk away.
    std::vector<int> near, far;
    for (int t = 0; t < int(dist.size()); ++t) {
        if (dist[t] >= 1 && dist[t] <= 2) near.push_back(t);
        if (dist[t] >= 20 && dist[t] <= 21) far.push_back(t);
    }
    if (near.empty() || far.size() < 3) {
        std::printf("no room around the entrance\n");
        return 1;
    }
    std::vector<int> pack{far[0]};
    HexGrid g;
    for (int t : far)
        if (pack.size() < 3 && g.distance(g.posOf(t), g.posOf(pack[0])) <= 3 && t != pack[0]) pack.push_back(t);
    while (pack.size() < 3) pack.push_back(far[pack.size()]);

    int finished = 0, raiderWins = 0, geckoWins = 0;
    float totalTime = 0;
    for (int seed = 1; seed <= seeds; ++seed) {
        Factions f = Factions::canaveralDefaults();
        Skirmish s(le, f, unsigned(seed));
        std::mt19937 monsterRng{unsigned(seed)};
        s.setLight(&light);
        auto raider = [&](const char* name, int tile) {
            Critter c;
            c.name = name;
            c.faction = f.find("Raiders");
            c.tile = tile;
            c.special[Stat::Agility] = 6;
            c.special[Stat::Perception] = 6;
            c.maxHitPoints = c.hitPoints = 45;
            c.armorClass = 10;
            c.threshold[0] = 2;
            c.resistance[0] = 20;
            c.weapon = {"10mm pistol", 5, 12, 12, true, 1.2f, Skill::SmallGuns};
            c.skillBonus = 40;
            c.packet.usesGrenades = c.packet.usesChems = true;
            c.packet.preferredRange = 6;
            if (raiderProto) {
                const std::string nm = c.name;
                const int faction = c.faction, at = c.tile;
                // A gunner monster (monsters.h): set stats, nothing carried.
                c = makeMonster(*raiderProto, MonsterClass::Gunner, monsterRng);
                c.name = nm;
                c.faction = faction;
                c.tile = at;
                c.packet.usesGrenades = c.packet.usesChems = false;
                c.packet.stimpakAtHealthPercent = 0;
                c.packet.preferredRange = 6;
                return c;
            }
            c.stimpaks = c.grenades = c.chems = 1;
            if (pistol) c.weapon = weaponFrom(*pistol, ammo);
            if (leather) wearArmor(c, *leather);
            if (stim) c.stimpak = stim->drug;
            if (buffout) c.chem = buffout->drug;
            if (frag) c.grenade = weaponFrom(*frag);
            return c;
        };
        s.add(raider("Raider Jo", level.entranceTile));
        s.add(raider("Raider Mag", near[0]));
        for (int k = 0; k < 3; ++k) {
            Critter c;
            c.name = "Gecko " + std::to_string(k + 1);
            c.faction = f.find("Wildlife");
            c.tile = pack[k];
            c.special[Stat::Agility] = 7;
            c.special[Stat::Strength] = 3;
            c.maxHitPoints = c.hitPoints = 21;
            c.armorClass = 12;
            c.weapon = {"bite", 2, 5, 1, false, 0.8f, Skill::Unarmed};
            c.packet.fleeAtHealthPercent = 20;
            c.packet.callsForHelp = c.packet.fleesWhenOutmatched = false;
            c.secondsPerHex = 0.25f;
            if (enemyProto) {
                Critter e2 = makeMonster(*enemyProto, monsterClassFor(*enemyProto), monsterRng);
                e2.name = enemyProto->name + " " + std::to_string(k + 1);
                e2.faction = c.faction;
                e2.tile = c.tile;
                e2.packet = c.packet;
                c = e2;
            }
            s.add(c);
        }
        totalTime += s.run(300.0f);
        if (s.sidesStanding() <= 1) ++finished;
        int raiders = 0, geckos = 0;
        for (const Critter& c : s.critters())
            if (c.alive() && !c.escaped()) (c.name.compare(0, 7, "Raider ") == 0 ? raiders : geckos)++;
        raiderWins += raiders > 0 && geckos == 0;
        geckoWins += geckos > 0 && raiders == 0;
        if (seed == 1) {
            std::printf("%s, ambient %d, entrance %d: fight 1 (%.1f s)\n", argv[2], ambient, level.entranceTile, s.time());
            for (const auto& ev : s.log()) std::printf("  %6.2f %s\n", ev.time, ev.text.c_str());
        }
    }
    std::printf("%d fights: %d finished (average %.1f s), raiders won %d, geckos won %d, %d unresolved\n", seeds, finished,
                totalTime / seeds, raiderWins, geckoWins, seeds - finished);
    return 0;
}
