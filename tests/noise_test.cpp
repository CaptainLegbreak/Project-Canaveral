// Checks how far noises carry, walls muffling them, sound going around corners, hearing never alerting on its own,
// and alarms reaching only the caller's team within earshot.
#include "../src/noise.h"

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
    const HexPos at{100, 100};
    auto east = [&](int n) { return g.tileOf(g.step(at, HexDir::E, n)); };
    // Open ground: distance is hex distance.
    auto dist = soundDistance(g.tileOf(at), 20, nullptr);
    CHECK(dist[east(7)] == 7);
    CHECK(dist[east(21)] == -1);
    // Average ears hear exactly the loudness, keen ears further, poor ears less.
    CHECK(hearing(7, 8, 5) > 0 && hearing(8, 8, 5) == 0);
    CHECK(hearing(11, 8, 10) > 0);
    CHECK(hearing(6, 8, 1) == 0);

    // A wall across the way: through it costs 3, so it muffles.
    LevelElevation le;
    le.present = true;
    le.block.assign(g.tileCount(), 0);
    le.block[east(3)] = kBlockMove | kBlockSight;
    dist = soundDistance(g.tileOf(at), 20, &le);
    CHECK(dist[east(3)] == 2 + 3);  // two open hexes, then 3 into the wall
    CHECK(dist[east(5)] <= 6);      // around a single wall hex is only one longer
    // A long wall: through it.
    for (int y = 0; y < 200; ++y) {
        HexPos p = g.step(at, HexDir::E, 3);
        p.y = y;
        le.block[g.tileOf(p)] = kBlockMove | kBlockSight;
    }
    dist = soundDistance(g.tileOf(at), 20, &le);
    CHECK(dist[east(5)] == 7);

    // Hearing makes a watcher suspicious and points it at the noise, but never alerts it.
    AwarenessMeter a, b, c;
    std::vector<Listener> ls{{east(5), 5, 1, &a}, {east(40), 5, 1, &b}, {east(10), 5, 2, &c}};
    for (int i = 0; i < 5; ++i) broadcastNoise({g.tileOf(at), noiseLoudness(NoiseKind::Gunshot)}, nullptr, ls);
    CHECK(a.state() == Awareness::Suspicious && a.lastSeenTile() == g.tileOf(at));
    CHECK(b.state() == Awareness::Unaware);  // 40 hexes: past a gunshot's 30
    // A sneaking step next to a guard goes unheard past a hex.
    AwarenessMeter d;
    std::vector<Listener> guard{{east(2), 5, 1, &d}};
    broadcastNoise({g.tileOf(at), noiseLoudness(NoiseKind::SneakStep)}, nullptr, guard);
    CHECK(d.state() == Awareness::Unaware && d.lastSeenTile() == -1);

    // An alarm: the alerted caller's team within earshot is alerted toward the last-seen tile; other teams aren't.
    AwarenessMeter caller;
    caller.update(1.0f, 1.0f, 4242);
    CHECK(caller.state() == Awareness::Alerted);
    AwarenessMeter ally1, ally2, rival;
    std::vector<Listener> group{{g.tileOf(at), 5, 1, &caller}, {east(10), 5, 1, &ally1}, {east(30), 5, 1, &ally2},
                                {east(5), 5, 2, &rival}};
    CHECK(raiseAlarm(group[0], nullptr, group) == 1);
    CHECK(ally1.state() == Awareness::Alerted && ally1.lastSeenTile() == 4242);
    CHECK(ally2.state() == Awareness::Unaware);  // a shout carries 15
    CHECK(rival.state() == Awareness::Unaware);
    CHECK(raiseAlarm(group[0], nullptr, group, NoiseKind::Siren) == 1);
    CHECK(ally2.state() == Awareness::Alerted);

    if (failures) return 1;
    std::printf("noise: ok\n");
    return 0;
}
