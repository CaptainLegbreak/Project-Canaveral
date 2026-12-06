// Draws one elevation of a Fallout map with its floors, objects and roofs.
// Usage: map_preview <Fallout folder> <MAP name, e.g. ARVILLAG.MAP> <out.ppm> [elevation] [roofs 0/1]
//        [player tile: stands the Vault Dweller there and hides the roof over him, as the game does]
//        [WxH: draw only a game-sized window centred on the player, or "full"]
//        [ambient light 0..65536: lights the map with its lamps and fires; 16384 is night]
//        [see-through: "egg" (Fallout's), or a radius for Canaveral's soft circle; then a roof strength 0..128 for
//        the roof over him partway through fading]
#include "../src/level.h"
#include "../src/maprender.h"
#include "../src/roofs.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace canaveral;

static std::unique_ptr<DatArchive> openEither(const std::string& dir, const char* a, const char* b) {
    auto d = DatArchive::open(dir + "/" + a);
    return d ? std::move(d) : DatArchive::open(dir + "/" + b);
}

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    auto master = openEither(argv[1], "MASTER.DAT", "master.dat");
    auto critters = openEither(argv[1], "CRITTER.DAT", "critter.dat");
    if (!master) return 1;
    const int elevation = argc > 4 ? std::atoi(argv[4]) : 0;
    std::vector<uint8_t> bytes;
    FalloutMap map;
    MapContents contents;
    ProtoKinds kinds(master.get());
    std::string err;
    if (!master->read(std::string("MAPS\\") + argv[2], &bytes) || !parseMapTiles(bytes, &map, &err) ||
        !parseMapContents(bytes, map, kinds, &contents, &err)) {
        std::printf("cannot read %s: %s\n", argv[2], err.c_str());
        return 1;
    }
    MapRenderer r(master.get(), critters.get());
    RenderOptions opt;
    opt.roofs = argc > 5 ? std::atoi(argv[5]) != 0 : true;
    if (argc > 6) {
        const int tile = std::atoi(argv[6]);
        opt.hiddenRoofs = hiddenRoofs(map, elevation, tile);
        opt.eggTile = tile;
        if (argc > 9 && std::string(argv[9]) != "egg") opt.seeThroughRadius = std::atoi(argv[9]);
        if (argc > 10) opt.hiddenRoofAlpha = std::atoi(argv[10]);
        opt.protos = &kinds;
        // The player: the Vault Dweller's art from the critter list.
        std::vector<uint8_t> lst;
        if (critters && critters->read("ART\\CRITTERS\\CRITTERS.LST", &lst)) {
            const auto names = parseList(lst);
            for (size_t i = 0; i < names.size(); ++i)
                if (names[i].compare(0, 6, "hmjmps") == 0 || names[i].compare(0, 6, "HMJMPS") == 0) {
                    MapObject p;
                    p.tile = tile;
                    p.fid = int32_t((1u << 24) | uint32_t(i));
                    p.pid = int32_t(1u << 24);
                    p.rotation = 2;
                    contents.objects[elevation].push_back(p);
                    break;
                }
        }
        // A seventh argument WxH draws only the game's window around the player (640x380 is Fallout's at 640x480).
        if (argc > 7) {
            int w = 0, h = 0;
            if (std::sscanf(argv[7], "%dx%d", &w, &h) == 2) opt.view = viewCenteredOn(tile, w, h);
        }
        int hidden = 0;
        for (bool b : opt.hiddenRoofs) hidden += b;
        std::printf("player on tile %d: %d roof squares hidden\n", tile, hidden);
    }
    Level level;
    LightMap light;
    if (argc > 8) {
        level = buildLevel(map, contents);
        light = computeLights(contents, elevation, &level.elevations[elevation], std::atoi(argv[8]));
        opt.light = &light;
        int lamps = 0;
        for (const MapObject& o : contents.objects[elevation]) lamps += o.lightIntensity > 0 && (o.flags & kObjLighting);
        std::printf("%d lights\n", lamps);
    }
    Image img = r.render(map, contents, elevation, opt);
    writePpm(img, argv[3]);
    if (argc > 6) {
        HexGrid g;
        const ScreenPos c = g.centerOnScreen(g.posOf(std::atoi(argv[6])));
        std::printf("player at pixel %d,%d\n", c.x - img.origin.x, c.y - img.origin.y);
    }
    std::printf("%s elevation %d: %dx%d, %zu objects, %d without art\n", argv[2], elevation, img.width, img.height,
                contents.objects[elevation].size(), r.missingArt());
    for (const MapObject& o : contents.objects[elevation])
        for (int32_t fid : r.missingFids())
            if (o.fid == fid) {
                std::printf("  no art: fid 0x%08x pid 0x%08x tile %d\n", unsigned(o.fid), unsigned(o.pid), o.tile);
                break;
            }
    return 0;
}
