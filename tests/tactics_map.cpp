// Draws a Fallout Tactics mission map (.mis) from its tiles, in Tactics' drawing order (tactics.h), to a PPM.
// Usage: tactics_map <Tactics core folder> <mission path inside a .bos, e.g. campaigns/missions/core/mission01.mis>
//        <out.ppm> [scale down, default 2]
#include "../src/tactics.h"
#include "../src/ziparchive.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    const std::string core = argv[1];
    std::string mission = argv[2];
    for (char& c : mission) c = char(std::tolower(static_cast<unsigned char>(c)));
    const int shrink = argc > 4 ? std::max(1, std::atoi(argv[4])) : 2;
    std::string err;
    // The mission can be in any of the mission archives.
    std::vector<uint8_t> b;
    bool found = false;
    for (const char* bos : {"mis-core_A.bos", "mis-core_B.bos", "mis-core_C.bos", "mis-core_D.bos", "mis-core_E.bos",
                            "Mis-Main_0.bos", "mis-tutor_A.bos"}) {
        auto z = ZipArchive::open(core + "/" + bos, &err);
        if (z && z->read(mission, &b)) {
            found = true;
            break;
        }
    }
    if (!found) {
        std::printf("%s: not found\n", mission.c_str());
        return 1;
    }
    TacticsMap map;
    if (!parseTacticsMap(b, &map, &err)) {
        std::printf("%s: %s\n", mission.c_str(), err.c_str());
        return 1;
    }
    auto tiles = ZipArchive::open(core + "/tiles_0.bos", &err);
    if (!tiles) return 1;
    std::vector<std::unique_ptr<RgbaImage>> art(map.tiles.size());
    int missing = 0;
    for (size_t i = 0; i < map.tiles.size(); ++i) {
        std::string name = map.tiles[i];
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : name) if (c == '\\') c = '/';
        TacticsTile t;
        if (tiles->read(name, &b) && parseTacticsTile(b, name, &t, &err) && !t.invisible)
            art[i] = std::make_unique<RgbaImage>(drawTacticsTile(t));
        else if (!tiles->read(name, &b))
            ++missing;
    }
    std::vector<TacticsSceneItem> scene;
    int minX = INT32_MAX, minY = INT32_MAX, maxX = INT32_MIN, maxY = INT32_MIN;
    for (const TacticsMap::Placed& p : map.placed) {
        const RgbaImage* img = art[size_t(p.tile)].get();
        if (!img) continue;
        int sx = 0, sy = 0;
        tacticsWorldToScreen(p.box.x, p.box.y, p.box.z, &sx, &sy);
        TacticsSceneItem it{p.box, img, sx + img->left, sy + img->top};
        minX = std::min(minX, it.x), minY = std::min(minY, it.y);
        maxX = std::max(maxX, it.x + img->width), maxY = std::max(maxY, it.y + img->height);
        scene.push_back(it);
    }
    std::printf("%s: %zu tile kinds (%d missing), %zu placed, %zu drawn, %d x %d x %d units, %d x %d pixels\n",
                mission.c_str(), map.tiles.size(), missing, map.placed.size(), scene.size(), map.sizeX, map.sizeY,
                map.sizeZ, maxX - minX, maxY - minY);
    if (scene.empty()) return 1;
    RgbaImage out;
    out.left = minX, out.top = minY;
    out.width = maxX - minX, out.height = maxY - minY;
    out.pixels.assign(size_t(out.width) * out.height, Rgba{0, 0, 0, 255});
    drawTacticsScene(out, scene);
    const int W = out.width / shrink, H = out.height / shrink;
    std::vector<uint8_t> rgb(size_t(W) * H * 3);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            int r = 0, g = 0, bl = 0;
            for (int dy = 0; dy < shrink; ++dy)
                for (int dx = 0; dx < shrink; ++dx) {
                    const Rgba p = out.pixels[size_t(y * shrink + dy) * out.width + x * shrink + dx];
                    r += p.r, g += p.g, bl += p.b;
                }
            const int n = shrink * shrink;
            uint8_t* o = &rgb[(size_t(y) * W + x) * 3];
            o[0] = uint8_t(r / n), o[1] = uint8_t(g / n), o[2] = uint8_t(bl / n);
        }
    std::FILE* f = std::fopen(argv[3], "wb");
    if (!f) return 1;
    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    return 0;
}
