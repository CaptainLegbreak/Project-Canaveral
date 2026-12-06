// Draws a Fallout Tactics mission map (.mis) from its tiles, in Tactics' drawing order (tactics.h), to a PPM.
// Usage: tactics_map <Tactics core folder> <mission path inside a .bos, e.g. campaigns/missions/core/mission01.mis>
//        <out.ppm> [scale down, default 2] [cutaway: "auto" puts the player inside the largest roofed building ("wall": behind a tall wall; "walkin": walking in, twelve frames on a sheet) and
//        draws the area around them twice, as drawn plainly and with the cutaway (roof off, walls in front faded)]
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
    std::vector<TacticsTileType> types(map.tiles.size(), TacticsTileType::Unknown);
    int missing = 0;
    for (size_t i = 0; i < map.tiles.size(); ++i) {
        std::string name = map.tiles[i];
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : name) if (c == '\\') c = '/';
        TacticsTile t;
        if (tiles->read(name, &b) && parseTacticsTile(b, name, &t, &err) && !t.invisible) {
            art[i] = std::make_unique<RgbaImage>(drawTacticsTile(t));
            types[i] = t.type;
        }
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
    const std::string mode = argc > 5 ? argv[5] : "";
    const bool cut = mode == "auto" || mode == "wall" || mode == "walkin";
    if (cut) {
        const TacticsOccluders occ = buildTacticsOccluders(map, types);
        // The largest roof; the player stands at its middle on the highest floor below it.
        int best = -1;
        size_t most = 0;
        for (size_t k = 0; k < occ.members.size(); ++k)
            if (occ.members[k].size() > most) most = occ.members[k].size(), best = int(k);
        if (best < 0) {
            std::printf("no roofs\n");
            return 1;
        }
        const TacticsBox& rb = occ.bounds[size_t(best)];
        const int cx = (rb.x + rb.ex) / 2, cz = (rb.z + rb.ez) / 2;
        int ground = 0;
        for (const TacticsMap::Placed& p : map.placed)
            if (p.box.x <= cx && cx < p.box.ex && p.box.z <= cz && cz < p.box.ez && p.box.ey <= rb.y)
                ground = std::max(ground, p.box.ey);
        TacticsBox spectator{cx - 2, ground, cz - 2, cx + 2, ground + 9, cz + 2};
        if (mode == "wall") {
            // "wall": the player outside, just behind the middle of the longest tall wall running along x.
            int bestLen = 0;
            for (const TacticsMap::Placed& p : map.placed) {
                if (types[size_t(p.tile)] != TacticsTileType::Wall || p.box.y > 10 || p.box.ey - p.box.y < 12 || p.box.ez - p.box.z > 3)
                    continue;
                // Join the wall pieces in a row along x at this z.
                int len = 0;
                for (const TacticsMap::Placed& q : map.placed)
                    if (types[size_t(q.tile)] == TacticsTileType::Wall && q.box.z == p.box.z && q.box.y == p.box.y &&
                        std::abs(q.box.x - p.box.x) < 30)
                        len += q.box.ex - q.box.x;
                if (len > bestLen) {
                    bestLen = len;
                    spectator = {p.box.x, p.box.y, p.box.z - 6, p.box.x + 4, p.box.y + 9, p.box.z - 2};
                }
            }
            std::printf("the player behind a wall at %d, %d, %d\n", spectator.x, spectator.y, spectator.z);
        }
        std::printf("%zu roofed occluders; the player under the largest (%zu tiles) at %d, %d, %d\n",
                    occ.members.size(), most, cx, ground, cz);
        if (mode == "walkin") {
            // "walkin": twelve frames a tenth of a second apart, the player walking from in front of the building to
            // its middle, the cutaway fading as they go (TacticsFader); a 4 x 3 sheet at half size.
            const TacticsBox inside = spectator;
            const int startZ = rb.ez + 24;
            TacticsFader fader;
            const int W = 560, H = 400, cols = 4;
            std::vector<uint8_t> rgb(size_t(W / 2) * cols * size_t(H / 2) * 3 * 3);
            const int sheetW = W / 2 * cols;
            for (int f = 0; f < 12; ++f) {
                const float t = std::min(1.0f, f / 8.0f);
                TacticsBox sp = inside;
                const int z = int(startZ + (inside.z - startZ) * t);
                sp.z = z, sp.ez = z + 4;
                if (z > rb.ez) sp.y = 0, sp.ey = 9;  // outside: on the ground
                fader.step(tacticsCutaway(map, types, buildTacticsOccluders(map, types), sp), 0.1f);
                RgbaImage mk;
                int ax, ay, bx2, by2, tx, ty, lx, ly;
                tacticsWorldToScreen(sp.x, sp.ey, sp.ez, &ax, &ay);
                tacticsWorldToScreen(sp.ex, sp.y, sp.z, &bx2, &by2);
                tacticsWorldToScreen(sp.x, sp.ey, sp.z, &tx, &ty);
                tacticsWorldToScreen(sp.ex, sp.y, sp.ez, &lx, &ly);
                mk.left = std::min(ax, bx2), mk.top = ty, mk.width = std::max(ax, bx2) - mk.left, mk.height = ly - ty;
                mk.pixels.assign(size_t(mk.width) * mk.height, Rgba{220, 40, 40, 255});
                std::vector<TacticsSceneItem> items;
                size_t k = 0;
                for (size_t i = 0; i < map.placed.size(); ++i) {
                    if (!art[size_t(map.placed[i].tile)]) continue;
                    TacticsSceneItem it = scene[k++];
                    it.alpha = fader.at(i);
                    it.inHole = fader.inHole[i];
                    items.push_back(it);
                }
                items.push_back({sp, &mk, mk.left, mk.top});
                int vx, vy;
                tacticsWorldToScreen((inside.x + inside.ex) / 2, 0, (inside.z + startZ) / 2, &vx, &vy);
                RgbaImage view;
                view.left = vx - W / 2, view.top = vy - H / 2 - 40, view.width = W, view.height = H;
                view.pixels.assign(size_t(W) * H, Rgba{0, 0, 0, 255});
                const TacticsSeeThrough hole{mk.left + mk.width / 2, mk.top + mk.height / 2, 70};
                drawTacticsScene(view, items, &hole);
                const int px = f % cols * (W / 2), py = f / cols * (H / 2);
                for (int y = 0; y < H / 2; ++y)
                    for (int x = 0; x < W / 2; ++x) {
                        const Rgba a = view.pixels[size_t(y * 2) * W + x * 2], b2 = view.pixels[size_t(y * 2 + 1) * W + x * 2 + 1];
                        uint8_t* o = &rgb[(size_t(py + y) * sheetW + px + x) * 3];
                        o[0] = uint8_t((a.r + b2.r) / 2), o[1] = uint8_t((a.g + b2.g) / 2), o[2] = uint8_t((a.b + b2.b) / 2);
                    }
            }
            std::FILE* f = std::fopen(argv[3], "wb");
            if (!f) return 1;
            std::fprintf(f, "P6\n%d %d\n255\n", sheetW, H / 2 * 3);
            std::fwrite(rgb.data(), 1, size_t(sheetW) * (H / 2 * 3) * 3, f);
            std::fclose(f);
            return 0;
        }
        // The player: a red pillar the size of their box.
        static RgbaImage marker;
        int ax, ay, bx2, by2, tx, ty;
        tacticsWorldToScreen(spectator.x, spectator.ey, spectator.ez, &ax, &ay);
        tacticsWorldToScreen(spectator.ex, spectator.y, spectator.z, &bx2, &by2);
        tacticsWorldToScreen(spectator.x, spectator.ey, spectator.z, &tx, &ty);
        int lx, ly;
        tacticsWorldToScreen(spectator.ex, spectator.y, spectator.ez, &lx, &ly);
        marker.left = std::min(ax, bx2), marker.top = ty;
        marker.width = std::max(ax, bx2) - marker.left, marker.height = ly - ty;
        marker.pixels.assign(size_t(marker.width) * marker.height, Rgba{220, 40, 40, 255});
        const std::vector<uint8_t> alpha = tacticsCutaway(map, types, occ, spectator);
        int hiddenTiles = 0, faded = 0;
        for (uint8_t a : alpha) hiddenTiles += a == 0, faded += a == kTacticsFaded;
        std::printf("cutaway: %d tiles cut away, %d faded\n", hiddenTiles, faded);
        // Two panels around the player: plain, then with the cutaway.
        const int W = 640, H = 440;
        std::vector<uint8_t> rgb(size_t(W) * 2 * H * 3);
        for (int panel = 0; panel < 2; ++panel) {
            std::vector<TacticsSceneItem> items;
            size_t k = 0;
            for (size_t i = 0; i < map.placed.size(); ++i) {
                if (!art[size_t(map.placed[i].tile)]) continue;
                TacticsSceneItem it = scene[k++];
                if (panel == 1) it.alpha = alpha[i], it.inHole = alpha[i] == kTacticsFaded;
                items.push_back(it);
            }
            items.push_back({spectator, &marker, marker.left, marker.top});
            RgbaImage view;
            view.left = marker.left - W / 2, view.top = marker.top - H / 2;
            view.width = W, view.height = H;
            view.pixels.assign(size_t(W) * H, Rgba{0, 0, 0, 255});
            // The see-through circle round the player's middle.
            const TacticsSeeThrough hole{marker.left + marker.width / 2, marker.top + marker.height / 2, 70};
            drawTacticsScene(view, items, panel == 1 ? &hole : nullptr);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    const Rgba p = view.pixels[size_t(y) * W + x];
                    uint8_t* o = &rgb[(size_t(y) * W * 2 + panel * W + x) * 3];
                    o[0] = p.r, o[1] = p.g, o[2] = p.b;
                }
        }
        std::FILE* f = std::fopen(argv[3], "wb");
        if (!f) return 1;
        std::fprintf(f, "P6\n%d %d\n255\n", W * 2, H);
        std::fwrite(rgb.data(), 1, rgb.size(), f);
        std::fclose(f);
        return 0;
    }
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
