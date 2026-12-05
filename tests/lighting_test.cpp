// Checks the light fade, the light stopping at a wall, and the hex lines it is traced along.
#include "../src/lighting.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c);     \
            ++failures;                                             \
        }                                                           \
    } while (0)

int main() {
    HexGrid g;
    // Lines: one hex per step, each next to the one before, from a to b.
    const int pairs[][2] = {{g.tileOf({100, 100}), g.tileOf({107, 96})}, {g.tileOf({50, 60}), g.tileOf({41, 75})},
                            {g.tileOf({10, 10}), g.tileOf({10, 10})}, {g.tileOf({20, 30}), g.tileOf({33, 30})}};
    for (auto& pr : pairs) {
        const auto line = hexLine(pr[0], pr[1]);
        CHECK(int(line.size()) == g.distance(g.posOf(pr[0]), g.posOf(pr[1])) + 1);
        CHECK(line.front() == pr[0] && line.back() == pr[1]);
        for (size_t i = 1; i < line.size(); ++i) CHECK(g.distance(g.posOf(line[i - 1]), g.posOf(line[i])) == 1);
    }

    // A lamp of full intensity and radius 3 at night.
    MapContents c;
    MapObject lamp;
    const HexPos at{100, 100};
    lamp.tile = g.tileOf(at);
    lamp.flags = int32_t(kObjLighting);
    lamp.lightIntensity = kLightMax;
    lamp.lightRadius = 3;
    c.objects[0].push_back(lamp);
    LightMap lm = computeLights(c, 0, nullptr, kLightMin);
    const int step = (kLightMax - 655) / 4;
    CHECK(lm.at(lamp.tile) == kLightMax);
    HexPos p = at;
    for (int d = 1; d <= 4; ++d) {
        p = g.neighbor(p, HexDir::E);
        const int want = d <= 3 ? std::max(kLightMax - d * step, kLightMin) : kLightMin;
        CHECK(lm.at(g.tileOf(p)) == want);
    }
    // Every hex within the radius is lit, none beyond it.
    int lit = 0;
    for (int t = 0; t < g.tileCount(); ++t) lit += lm.added[t] > 0;
    CHECK(lit == 37);

    // A wall two hexes west: lit itself, nothing behind it.
    LevelElevation le;
    le.present = true;
    le.block.assign(g.tileCount(), 0);
    const HexPos wall = g.neighbor(g.neighbor(at, HexDir::W), HexDir::W);
    le.block[g.tileOf(wall)] = kBlockMove | kBlockSight;
    lm = computeLights(c, 0, &le, kLightMin);
    CHECK(lm.added[g.tileOf(wall)] > 0);
    CHECK(lm.added[g.tileOf(g.neighbor(wall, HexDir::W))] == 0);
    CHECK(lm.added[g.tileOf(g.neighbor(at, HexDir::E))] > 0);

    // Unflagged or hidden lights give nothing.
    c.objects[0][0].flags = 0;
    lm = computeLights(c, 0, nullptr, 0);
    CHECK(lm.at(lamp.tile) == 0);

    if (failures) return 1;
    std::printf("lighting: ok\n");
    return 0;
}
