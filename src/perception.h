// Who sees whom: Canaveral's stealth (the owner's choice: full stealth, enemies telegraph what they notice).
//
// Sight follows Fallout's ingredients: Perception sets the range (5 hexes per point), a critter sees best in front of
// it, walls and scenery that stop light stop sight, and a sneaking target is harder to see the better their Sneak
// skill. Canaveral adds darkness: a target standing in a dim hex can be seen from only part of the range (down to half
// in the dark of night), which is what makes the lighting matter.
//
// Seeing is not knowing: each watcher has an awareness meter that fills while it sees the target (faster the clearer
// the view) and drains while it doesn't. Half full, the watcher turns suspicious, which the game shows (a "?" and a
// look toward the last place it saw something) so the player can back off; full, it is alerted and fights or raises
// the alarm, and stays alerted until the AI calms it down.
#pragma once

#include "level.h"
#include "lighting.h"

namespace canaveral {

struct Watcher {
    int tile = -1;
    HexDir facing = HexDir::NE;
    int perception = 5;  // 1..10
    int lightBonus = 0;  // Night Vision: the dark looks this much brighter to it (lighting.h units)
};

struct Target {
    int tile = -1;
    bool sneaking = false;
    int sneakSkill = 0;  // percent, 0..300
    bool moving = false;
};

// How clearly the watcher sees the target, from 0 (not at all) to 1 (right in front, close and lit).
// `level` gives what blocks sight (null: nothing); `light` the hexes' light (null: full light).
float visibility(const Watcher& w, const Target& t, const LevelElevation* level, const LightMap* light);

// The farthest the watcher could see this target, in hexes, before walls are considered.
float sightRange(const Watcher& w, const Target& t, const LightMap* light);

enum class Awareness { Unaware, Suspicious, Alerted };

class AwarenessMeter {
public:
    static constexpr float kSuspicious = 0.5f;
    static constexpr float kFillPerSecond = 2.5f;   // at visibility 1: alerted in 0.4 s
    static constexpr float kDrainPerSecond = 0.15f;
    static constexpr float kHearGain = 0.6f;   // a clear noise: suspicious at once
    static constexpr float kHearCap = 0.95f;

    // Advances by dt seconds with this frame's visibility; `seenTile` is the target's tile when visible.
    void update(float dt, float visibility, int seenTile);
    // A noise reached the watcher with this strength (0..1, from noise.h): it fills the meter and points the watcher at
    // the noise. Hearing alone never alerts: it stops just short, so an unseen player can still slip away.
    void hear(float strength, int noiseTile);
    // An ally's alarm: alerted at once, looking toward where the ally saw the target.
    void alarm(int tile);
    // The AI calms an alerted watcher (search over): back to suspicious with the meter half full.
    void calm();

    Awareness state() const { return state_; }
    float level() const { return level_; }
    int lastSeenTile() const { return lastSeen_; }

private:
    float level_ = 0;
    Awareness state_ = Awareness::Unaware;
    int lastSeen_ = -1;
};

}  // namespace canaveral
