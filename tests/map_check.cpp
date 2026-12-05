// Reads every map in a Fallout install and, if asked, draws one elevation's floors and roofs to a PPM image.
// Usage: map_check <Fallout folder> [<map name, e.g. ARROYO.MAP> <out.ppm> [elevation] [roofs 0/1]]
#include "../src/dat.h"
#include "../src/falloutmap.h"
#include "../src/frm.h"
#include "../src/mapobjects.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <map>
#include <string>

using namespace canaveral;

static std::unique_ptr<DatArchive> openMaster(const std::string& dir) {
    for (const char* f : {"MASTER.DAT", "master.dat"}) {
        auto dat = DatArchive::open(dir + "/" + f);
        if (dat) return dat;
    }
    return nullptr;
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    auto dat = openMaster(argv[1]);
    if (!dat) {
        std::printf("no master.dat in %s\n", argv[1]);
        return 1;
    }
    std::vector<uint8_t> bytes;
    if (!dat->read("ART\\TILES\\TILES.LST", &bytes)) {
        std::printf("no TILES.LST\n");
        return 1;
    }
    const std::vector<std::string> tiles = parseList(bytes);
    int maps = 0, bad = 0, badTiles = 0, badObjects = 0;
    size_t objects = 0, scripts = 0;
    ProtoKinds kinds(dat.get());
    for (const std::string& name : dat->names()) {
        if (name.compare(0, 5, "MAPS\\") != 0 || name.size() < 4 || name.compare(name.size() - 4, 4, ".MAP") != 0)
            continue;
        ++maps;
        FalloutMap m;
        std::string err;
        if (!dat->read(name, &bytes) || !parseMapTiles(bytes, &m, &err)) {
            if (++bad <= 5) std::printf("  %s: %s\n", name.c_str(), err.c_str());
            continue;
        }
        for (int e = 0; e < FalloutMap::kElevations; ++e)
            for (const MapSquare& s : m.squares[e])
                if (s.floor >= tiles.size() || s.roof >= tiles.size()) ++badTiles;
        MapContents c;
        if (!parseMapContents(bytes, m, kinds, &c, &err)) {
            if (++badObjects <= 5) std::printf("  %s objects: %s\n", name.c_str(), err.c_str());
            continue;
        }
        if (c.endOffset != bytes.size() && ++badObjects <= 5)
            std::printf("  %s: %zu bytes left over\n", name.c_str(), bytes.size() - c.endOffset);
        scripts += c.scripts.size();
        for (auto& list : c.objects) objects += list.size();
    }
    std::printf("  %zu scripts, %zu objects; %d maps whose objects don't read\n", scripts, objects, badObjects);
    std::printf("%s: %d maps, %d that don't read, %d squares naming a tile past TILES.LST (%zu tiles)\n", argv[1], maps,
                bad, badTiles, tiles.size());
    if (argc < 4) return bad || badTiles ? 1 : 0;

    // Draw one elevation.
    const std::string mapName = std::string("MAPS\\") + argv[2];
    const int elevation = argc > 4 ? std::atoi(argv[4]) : 0;
    const bool roofs = argc > 5 ? std::atoi(argv[5]) != 0 : true;
    FalloutMap m;
    if (!dat->read(mapName, &bytes) || !parseMapTiles(bytes, &m) || !m.hasElevation[elevation]) {
        std::printf("cannot draw %s elevation %d\n", mapName.c_str(), elevation);
        return 1;
    }
    std::array<Rgb, 256> pal;
    dat->read("COLOR.PAL", &bytes);
    parsePalette(bytes, &pal);
    std::map<int, Frm> cache;
    auto art = [&](int id) -> const Frm* {
        if (id <= 1) return nullptr;  // empty
        auto it = cache.find(id);
        if (it != cache.end()) return it->second.framesPerDirection ? &it->second : nullptr;
        Frm f;
        std::vector<uint8_t> b;
        if (!(dat->read("ART\\TILES\\" + tiles[id], &b) && parseFrm(b, &f))) f = Frm();
        return (cache[id] = f).framesPerDirection ? &cache[id] : nullptr;
    };
    // Bounds of everything drawn.
    int minX = INT_MAX, minY = INT_MAX, maxX = INT_MIN, maxY = INT_MIN;
    const auto& sq = m.squares[elevation];
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 100; ++x) {
            const MapSquare& s = sq[y * 100 + x];
            for (int layer = 0; layer < (roofs ? 2 : 1); ++layer) {
                const Frm* f = art(layer ? s.roof : s.floor);
                if (!f) continue;
                const ScreenPos p = layer ? roofToScreen(x, y) : floorToScreen(x, y);
                const FrmFrame& fr = f->directions[0][0];
                minX = std::min(minX, p.x);
                minY = std::min(minY, p.y);
                maxX = std::max(maxX, p.x + fr.width);
                maxY = std::max(maxY, p.y + fr.height);
            }
        }
    if (minX > maxX) {
        std::printf("nothing to draw\n");
        return 1;
    }
    const int W = maxX - minX, H = maxY - minY;
    std::vector<uint8_t> img(size_t(W) * H * 3, 0);
    for (int layer = 0; layer < (roofs ? 2 : 1); ++layer)
        for (int y = 0; y < 100; ++y)
            for (int x = 99; x >= 0; --x) {  // Fallout draws columns from the right of the screen... left to right
                const MapSquare& s = sq[y * 100 + x];
                const Frm* f = art(layer ? s.roof : s.floor);
                if (!f) continue;
                const ScreenPos p = layer ? roofToScreen(x, y) : floorToScreen(x, y);
                const FrmFrame& fr = f->directions[0][0];
                for (int j = 0; j < fr.height; ++j)
                    for (int i = 0; i < fr.width; ++i) {
                        const uint8_t c = fr.pixels[size_t(j) * fr.width + i];
                        if (!c) continue;
                        uint8_t* o = &img[(size_t(p.y - minY + j) * W + (p.x - minX + i)) * 3];
                        o[0] = pal[c].r;
                        o[1] = pal[c].g;
                        o[2] = pal[c].b;
                    }
            }
    std::FILE* out = std::fopen(argv[3], "wb");
    std::fprintf(out, "P6\n%d %d\n255\n", W, H);
    std::fwrite(img.data(), 1, img.size(), out);
    std::fclose(out);
    std::printf("drew %s elevation %d: %dx%d, %zu tile images\n", argv[2], elevation, W, H, cache.size());
    return 0;
}
