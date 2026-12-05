// A map living on its own: arrives, lets its scripts run game time, and draws a game-sized window over the entrance
// five times a second, with every object where the scripts have put it (critters walking their scripted routes,
// hidden ones gone). Checks each frame for missing art.
// Usage: town_preview <Fallout folder> <MAP> <out dir> [seconds] [WxH] [entrance|follow]
// "follow" (the default) moves the window to where critters are walking, easing toward the nearest walker.
#include "../src/level.h"
#include "../src/maprender.h"
#include "../src/roofs.h"
#include "../src/scriptworld.h"

#include <cstdio>
#include <cstdlib>

using namespace canaveral;

static std::unique_ptr<DatArchive> openEither(const std::string& dir, const char* a, const char* b) {
    auto d = DatArchive::open(dir + "/" + a);
    return d ? std::move(d) : DatArchive::open(dir + "/" + b);
}

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    auto master = openEither(argv[1], "MASTER.DAT", "master.dat");
    auto critters = openEither(argv[1], "CRITTER.DAT", "critter.dat");
    if (!master || !critters) return 1;
    const int seconds = argc > 4 ? std::atoi(argv[4]) : 20;
    int W = 640, H = 380;
    if (argc > 5) std::sscanf(argv[5], "%dx%d", &W, &H);
    std::vector<uint8_t> bytes;
    FalloutMap map;
    MapContents contents;
    ProtoKinds kinds(master.get());
    if (!master->read(std::string("MAPS\\") + argv[2], &bytes) || !parseMapTiles(bytes, &map) ||
        !parseMapContents(bytes, map, kinds, &contents))
        return 1;
    const int e = map.entranceElevation;
    ScriptWorld world(*master, map, contents);
    const int scripts = world.enterMap();
    MapRenderer r(master.get(), critters.get());
    RenderOptions opt;
    opt.hiddenRoofs = hiddenRoofs(map, e, map.entranceTile);
    HexGrid g;
    const bool follow = !(argc > 6 && std::string(argv[6]) == "entrance");
    ScreenPos cam = g.centerOnScreen(g.posOf(map.entranceTile));
    bool placed = false;
    std::vector<int> startTiles;
    for (const WorldObject& o : world.objects()) startTiles.push_back(o.tile);
    int frames = 0, missing = 0, walkingFrames = 0, throughWalls = 0;
    const Level level = buildLevel(map, contents);
    for (int f = 0; f < seconds * 5; ++f) {
        if (f) world.advance(2);
        MapContents scene;
        int walking = 0;
        for (const WorldObject& o : world.objects()) {
            if (o.destroyed || !o.visible || o.elevation != e || o.object.fid == 0) continue;
            MapObject m = o.object;
            m.tile = o.tile;
            m.flags &= ~0x01;
            if (pidType(m.pid) == ObjType::Critter && o.walkTo >= 0) {
                // Walking: the walk animation, facing the way it goes.
                ++walking;
                m.fid = int32_t((uint32_t(m.fid) & ~0x00FF0000u) | (1u << 16));
                const int next = o.pathAt < o.path.size() ? o.path[o.pathAt] : o.walkTo;
                if (g.validTile(next) && next != o.tile) m.rotation = int(g.direction(g.posOf(o.tile), g.posOf(next)));
                m.frame = (f * 2) % 8;
            }
            scene.objects[e].push_back(m);
        }
        walkingFrames += walking > 0;
        // Nobody may stand in a wall, fence or scenery that blocks walking (unless a script put it there).
        for (size_t i = 0; i < world.objects().size() && i < startTiles.size(); ++i) {
            const WorldObject& o = world.objects()[i];
            if (pidType(o.object.pid) != ObjType::Critter || o.tile == startTiles[i] || o.elevation != e || !g.validTile(o.tile))
                continue;
            throughWalls += (level.elevations[e].block[o.tile] & kBlockMove) != 0;
        }
        if (follow) {
            // The walker nearest the window's middle; jump to the first one, then ease.
            int best = -1, bestD = 1 << 30;
            for (const WorldObject& o : world.objects()) {
                if (o.walkTo < 0 || o.elevation != e || !o.visible || o.destroyed) continue;
                const ScreenPos p = g.centerOnScreen(g.posOf(o.tile));
                const int d = std::abs(p.x - cam.x) + std::abs(p.y - cam.y);
                if (d < bestD) {
                    bestD = d;
                    best = o.tile;
                }
            }
            if (best >= 0) {
                // Seen from inside: the roof over the walker goes, as it would over the player.
                opt.hiddenRoofs = hiddenRoofs(map, e, best);
                const ScreenPos p = g.centerOnScreen(g.posOf(best));
                if (!placed) cam = p;
                cam.x += (p.x - cam.x) / 6;
                cam.y += (p.y - cam.y) / 6;
                placed = true;
            }
        }
        opt.view = {cam.x - W / 2, cam.y - H / 2, W, H};
        Image img = r.render(map, scene, e, opt);
        missing += r.missingArt();
        char name[512];
        std::snprintf(name, sizeof name, "%s/t%04d.ppm", argv[3], frames++);
        writePpm(img, name);
    }
    int moved = 0;
    for (size_t i = 0; i < world.objects().size() && i < startTiles.size(); ++i)
        moved += pidType(world.objects()[i].object.pid) == ObjType::Critter && world.objects()[i].tile != startTiles[i];
    std::printf("%s: %d scripts ran on arrival; %d s of game time: %d critters moved, %d frames with someone walking, %d "
                "critter-frames inside something that blocks walking; %d frames, %d objects without art, %zu script "
                "errors\n",
                argv[2], scripts, seconds, moved, walkingFrames, throughWalls, frames, missing, world.errors().size());
    return 0;
}
