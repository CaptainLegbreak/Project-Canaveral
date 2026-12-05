// Checks sight range, facing, sneaking, darkness, walls, and the awareness meter's states.
#include "../src/perception.h"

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

static int walk(HexPos p, HexDir d, int n) {
    HexGrid g;
    return g.tileOf(g.step(p, d, n));
}

int main() {
    HexGrid g;
    const HexPos at{100, 100};
    Watcher w{g.tileOf(at), HexDir::E, 6};  // 30 hexes in front
    Target t{walk(at, HexDir::E, 20)};
    CHECK(visibility(w, t, nullptr, nullptr) > 0);
    t.tile = walk(at, HexDir::E, 31);
    CHECK(visibility(w, t, nullptr, nullptr) == 0);
    // Behind: about a third of the range.
    t.tile = walk(at, HexDir::W, 12);
    CHECK(visibility(w, t, nullptr, nullptr) == 0);
    t.tile = walk(at, HexDir::W, 10);
    CHECK(visibility(w, t, nullptr, nullptr) > 0);
    // Closer is clearer.
    Target nearT{walk(at, HexDir::E, 2)}, farT{walk(at, HexDir::E, 15)};
    CHECK(visibility(w, nearT, nullptr, nullptr) > visibility(w, farT, nullptr, nullptr));
    // A good sneak standing still in the dark is hard to see.
    Target s{walk(at, HexDir::E, 10), true, 120, false};
    LightMap night;
    night.ambient = kLightMin;
    night.added.assign(g.tileCount(), 0);
    CHECK(sightRange(w, s, &night) < 5.0f);
    CHECK(visibility(w, s, nullptr, &night) == 0);
    CHECK(sightRange(w, s, nullptr) < 10.0f);  // even in full light: 30 x 0.4 x 0.75
    // Night Vision sees further in the same dark.
    Watcher nv = w;
    nv.lightBonus = 2 * (kLightMax / 5);
    CHECK(sightRange(nv, s, &night) > sightRange(w, s, &night) * 1.3f);
    // The same sneak under a lamp is seen.
    night.added[s.tile] = kLightMax;
    CHECK(sightRange(w, s, &night) > sightRange(w, s, nullptr) * 0.99f);
    // A wall between them hides the target; a wall beside the line doesn't.
    LevelElevation le;
    le.present = true;
    le.block.assign(g.tileCount(), 0);
    Target t5{walk(at, HexDir::E, 5)};
    le.block[walk(at, HexDir::E, 3)] = kBlockMove | kBlockSight;
    CHECK(visibility(w, t5, &le, nullptr) == 0);
    le.block[walk(at, HexDir::E, 3)] = kBlockMove;  // blocks walking only: a low fence
    CHECK(visibility(w, t5, &le, nullptr) > 0);

    // Awareness: a glimpse makes it suspicious first, a clear view alerts it, and it stays alerted until calmed.
    AwarenessMeter m;
    m.update(0.1f, 0.0f, -1);
    CHECK(m.state() == Awareness::Unaware);
    for (int i = 0; i < 10; ++i) m.update(0.1f, 0.3f, 1234);
    CHECK(m.state() == Awareness::Suspicious);
    CHECK(m.lastSeenTile() == 1234);
    for (int i = 0; i < 10; ++i) m.update(0.1f, 1.0f, 1235);
    CHECK(m.state() == Awareness::Alerted);
    for (int i = 0; i < 100; ++i) m.update(0.1f, 0.0f, -1);
    CHECK(m.state() == Awareness::Alerted);
    m.calm();
    CHECK(m.state() == Awareness::Suspicious);
    for (int i = 0; i < 100; ++i) m.update(0.1f, 0.0f, -1);
    CHECK(m.state() == Awareness::Unaware);
    CHECK(m.lastSeenTile() == 1235);

    if (failures) return 1;
    std::printf("perception: ok\n");
    return 0;
}
