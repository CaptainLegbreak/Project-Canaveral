#include "noise.h"

#include <algorithm>

namespace canaveral {

int noiseLoudness(NoiseKind kind) {
    switch (kind) {
        case NoiseKind::SneakStep: return 1;
        case NoiseKind::Step: return 3;
        case NoiseKind::Run: return 7;
        case NoiseKind::Door: return 8;
        case NoiseKind::Melee: return 8;
        case NoiseKind::Gunshot: return 30;
        case NoiseKind::SilencedShot: return 5;
        case NoiseKind::Explosion: return 45;
        case NoiseKind::Shout: return 15;
        case NoiseKind::Siren: return 60;
    }
    return 0;
}

std::vector<int> soundDistance(int tile, int maxDistance, const LevelElevation* level) {
    HexGrid g;
    std::vector<int> dist(g.tileCount(), -1);
    if (!g.validTile(tile) || maxDistance < 0) return dist;
    // Buckets by distance: steps cost 1 or 3, so this is Dijkstra without a heap.
    std::vector<std::vector<int>> buckets(maxDistance + 1);
    dist[tile] = 0;
    buckets[0].push_back(tile);
    for (int d = 0; d <= maxDistance; ++d) {
        for (size_t i = 0; i < buckets[d].size(); ++i) {
            const int t = buckets[d][i];
            if (dist[t] != d) continue;  // reached sooner another way
            for (int dir = 0; dir < kHexDirCount; ++dir) {
                const HexPos p = g.neighbor(g.posOf(t), static_cast<HexDir>(dir));
                if (!g.contains(p)) continue;
                const int n = g.tileOf(p);
                const int nd = d + ((level && (level->block[n] & kBlockSight)) ? 3 : 1);
                if (nd > maxDistance || (dist[n] >= 0 && dist[n] <= nd)) continue;
                dist[n] = nd;
                buckets[nd].push_back(n);
            }
        }
    }
    return dist;
}

float hearing(int distance, int loudness, int perception) {
    if (distance < 0 || loudness <= 0) return 0.0f;
    const float reach = loudness * (0.5f + 0.1f * std::clamp(perception, 1, 10));
    if (distance >= reach) return 0.0f;
    return 1.0f - distance / reach;
}

void broadcastNoise(const Noise& noise, const LevelElevation* level, std::vector<Listener>& listeners) {
    const std::vector<int> dist = soundDistance(noise.tile, maxReach(noise.loudness), level);
    for (Listener& l : listeners) {
        if (!l.meter || l.tile < 0 || size_t(l.tile) >= dist.size()) continue;
        const float s = hearing(dist[l.tile], noise.loudness, l.perception);
        if (s > 0) l.meter->hear(s, noise.tile);
    }
}

int raiseAlarm(const Listener& caller, const LevelElevation* level, std::vector<Listener>& listeners, NoiseKind kind) {
    if (!caller.meter || caller.meter->state() != Awareness::Alerted) return 0;
    const int loudness = noiseLoudness(kind);
    const std::vector<int> dist = soundDistance(caller.tile, maxReach(loudness), level);
    int alerted = 0;
    for (Listener& l : listeners) {
        if (!l.meter || l.meter == caller.meter || l.team != caller.team) continue;
        if (l.tile < 0 || size_t(l.tile) >= dist.size() || hearing(dist[l.tile], loudness, l.perception) <= 0) continue;
        if (l.meter->state() != Awareness::Alerted) ++alerted;
        l.meter->alarm(caller.meter->lastSeenTile());
    }
    return alerted;
}

}  // namespace canaveral
