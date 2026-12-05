#include "perception.h"

#include <algorithm>

namespace canaveral {

namespace {

// How much of the range a facing leaves: in front, to the sides, behind.
float facingFactor(const Watcher& w, int targetTile) {
    HexGrid g;
    if (targetTile == w.tile) return 1.0f;
    const int dir = int(g.direction(g.posOf(w.tile), g.posOf(targetTile)));
    int diff = std::abs(dir - int(w.facing));
    diff = std::min(diff, kHexDirCount - diff);
    return diff == 0 ? 1.0f : diff == 1 ? 0.75f : 0.35f;
}

}  // namespace

float sightRange(const Watcher& w, const Target& t, const LightMap* light) {
    float range = 5.0f * std::clamp(w.perception, 1, 10);
    range *= facingFactor(w, t.tile);
    if (t.sneaking) {
        float f = std::clamp(1.0f - t.sneakSkill / 200.0f, 0.2f, 1.0f);
        if (!t.moving) f *= 0.75f;
        range *= f;
    }
    if (light) {
        // Full light: the whole range; the night's ambient minimum: half of it.
        const float lit = float(std::min(kLightMax, light->at(t.tile) + w.lightBonus) - kLightMin) / float(kLightMax - kLightMin);
        range *= 0.5f + 0.5f * std::clamp(lit, 0.0f, 1.0f);
    }
    return range;
}

float visibility(const Watcher& w, const Target& t, const LevelElevation* level, const LightMap* light) {
    HexGrid g;
    if (!g.validTile(w.tile) || !g.validTile(t.tile)) return 0.0f;
    const int d = g.distance(g.posOf(w.tile), g.posOf(t.tile));
    const float range = sightRange(w, t, light);
    if (d > range) return 0.0f;
    if (level && d > 1) {
        const std::vector<int> line = hexLine(w.tile, t.tile);
        for (size_t i = 1; i + 1 < line.size(); ++i) {
            // A line can graze the edge of the grid: off the map nothing is seen through.
            if (!g.validTile(line[i]) || size_t(line[i]) >= level->block.size()) return 0.0f;
            if (level->block[size_t(line[i])] & kBlockSight) return 0.0f;
        }
    }
    // Clear up close, fading toward the edge of the range (never below a glimpse while inside it).
    return std::clamp(1.0f - float(d) / (range + 1.0f), 0.05f, 1.0f);
}

void AwarenessMeter::update(float dt, float visibility, int seenTile) {
    if (visibility > 0) {
        level_ += visibility * kFillPerSecond * dt;
        lastSeen_ = seenTile;
    } else {
        level_ -= kDrainPerSecond * dt;
    }
    level_ = std::clamp(level_, 0.0f, 1.0f);
    if (level_ >= 1.0f) state_ = Awareness::Alerted;
    else if (state_ != Awareness::Alerted) state_ = level_ >= kSuspicious ? Awareness::Suspicious : Awareness::Unaware;
}

void AwarenessMeter::hear(float strength, int noiseTile) {
    if (strength <= 0) return;
    lastSeen_ = noiseTile;
    if (state_ == Awareness::Alerted) return;
    level_ = std::min(level_ + strength * kHearGain, kHearCap);
    state_ = level_ >= kSuspicious ? Awareness::Suspicious : Awareness::Unaware;
}

void AwarenessMeter::alarm(int tile) {
    level_ = 1.0f;
    state_ = Awareness::Alerted;
    lastSeen_ = tile;
}

void AwarenessMeter::calm() {
    state_ = Awareness::Suspicious;
    level_ = kSuspicious;
}

}  // namespace canaveral
