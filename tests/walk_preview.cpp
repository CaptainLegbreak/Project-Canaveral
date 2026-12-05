// Walks a critter around a hexagon (a few hexes in each of the six directions) on a Fallout map and writes every
// frame, checking each one for problems first: the sprite must exist, sit within one hex of its tile, and never jump
// more than a few pixels between frames.
// Usage: walk_preview <Fallout folder> <MAP> <out folder> <critter base, e.g. HMJMPS> <start tile> [steps per side]
#include "../src/maprender.h"
#include "../src/walker.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace canaveral;

static std::unique_ptr<DatArchive> openEither(const std::string& dir, const char* a, const char* b) {
    auto d = DatArchive::open(dir + "/" + a);
    return d ? std::move(d) : DatArchive::open(dir + "/" + b);
}

int main(int argc, char** argv) {
    if (argc < 6) return 2;
    auto master = openEither(argv[1], "MASTER.DAT", "master.dat");
    auto critters = openEither(argv[1], "CRITTER.DAT", "critter.dat");
    const std::string outDir = argv[3];
    const std::string base = argv[4];
    int startTile = std::atoi(argv[5]);  // -1: the map's entrance
    const int side = argc > 6 ? std::atoi(argv[6]) : 3;

    std::vector<uint8_t> bytes;
    FalloutMap map;
    MapContents contents;
    ProtoKinds kinds(master.get());
    if (!master->read(std::string("MAPS\\") + argv[2], &bytes) || !parseMapTiles(bytes, &map) ||
        !parseMapContents(bytes, map, kinds, &contents))
        return 1;
    if (startTile < 0) startTile = map.entranceTile;
    Frm walk;
    if (!critters->read("ART\\CRITTERS\\" + base + "AB.FRM", &bytes) || !parseFrm(bytes, &walk)) {
        std::printf("no walk animation for %s\n", base.c_str());
        return 1;
    }
    std::array<Rgb, 256> pal;
    master->read("COLOR.PAL", &bytes);
    parsePalette(bytes, &pal);

    // The map once, with roofs off so the walker stays visible.
    MapRenderer r(master.get(), critters.get());
    RenderOptions opt;
    opt.roofs = false;
    Image mapImg = r.render(map, contents, 0, opt);
    const int minX = mapImg.origin.x, minY = mapImg.origin.y;
    HexGrid grid;
    Walker w(grid, grid.posOf(startTile), HexDir::NE);
    std::vector<HexDir> route;
    for (int d = 0; d < kHexDirCount; ++d)
        for (int i = 0; i < side; ++i) route.push_back(static_cast<HexDir>((d + 1) % kHexDirCount));
    w.setRoute(route);

    // Crop window around the walk.
    const ScreenPos c0 = grid.centerOnScreen(w.pos());
    const int cropW = 400, cropH = 300;
    int frames = 0, problems = 0, lastX = 0, lastY = 0, lastRot = -1;
    while (w.walking() && frames < 2000) {
        w.advance(walk);
        const auto& fr = walk.directions[static_cast<int>(w.facing())][w.frame()];
        ScreenPos c = grid.centerOnScreen(w.pos());
        const int rot = static_cast<int>(w.facing());
        c.x += walk.shiftX[rot] + w.offsetX();
        c.y += walk.shiftY[rot] + w.offsetY();
        // Checks.
        const ScreenPos step = hexStepOnScreen(w.facing());
        if (std::abs(w.offsetX()) > std::abs(step.x) + 16 || std::abs(w.offsetY()) > std::abs(step.y) + 12) {
            ++problems;
            std::printf("frame %d: offset %d,%d past a hex\n", frames, w.offsetX(), w.offsetY());
        }
        // A turn swaps to the new direction's sprite and shift, so allow it a larger move.
        const int limit = (lastRot >= 0 && lastRot != rot) ? 24 : 12;
        if (frames > 0 && (std::abs(c.x - lastX) > limit || std::abs(c.y - lastY) > limit)) {
            ++problems;
            std::printf("frame %d: jumped %d,%d\n", frames, c.x - lastX, c.y - lastY);
        }
        if (fr.width == 0 || fr.height == 0) {
            ++problems;
            std::printf("frame %d: empty sprite\n", frames);
        }
        lastX = c.x;
        lastY = c.y;
        lastRot = rot;
        // Draw: crop of the map plus the walker.
        Image out;
        out.width = cropW;
        out.height = cropH;
        out.rgb.assign(size_t(cropW) * cropH * 3, 0);
        const int ox = c0.x - cropW / 2 - minX, oy = c0.y - cropH / 2 - minY;
        for (int y = 0; y < cropH; ++y)
            for (int x = 0; x < cropW; ++x) {
                const int sx = x + ox, sy = y + oy;
                if (sx < 0 || sy < 0 || sx >= mapImg.width || sy >= mapImg.height) continue;
                for (int k = 0; k < 3; ++k)
                    out.rgb[(size_t(y) * cropW + x) * 3 + k] = mapImg.rgb[(size_t(sy) * mapImg.width + sx) * 3 + k];
            }
        const int left = c.x - fr.width / 2 - (c0.x - cropW / 2), top = c.y - fr.height + 1 - (c0.y - cropH / 2);
        for (int j = 0; j < fr.height; ++j)
            for (int i = 0; i < fr.width; ++i) {
                const uint8_t p = fr.pixels[size_t(j) * fr.width + i];
                const int x = left + i, y = top + j;
                if (!p || x < 0 || y < 0 || x >= cropW || y >= cropH) continue;
                uint8_t* o = &out.rgb[(size_t(y) * cropW + x) * 3];
                o[0] = pal[p].r;
                o[1] = pal[p].g;
                o[2] = pal[p].b;
            }
        char name[64];
        std::snprintf(name, sizeof name, "/walk_%04d.ppm", frames);
        writePpm(out, outDir + name);
        ++frames;
    }
    const HexPos end = w.pos();
    std::printf("%d frames, %zu steps, ended at %d,%d (started %d,%d), %d problems, %d fps\n", frames, route.size(),
                end.x, end.y, grid.posOf(startTile).x, grid.posOf(startTile).y, problems, walk.fps);
    return problems ? 1 : 0;
}
