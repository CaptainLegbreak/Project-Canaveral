// Hearing and alarms for Canaveral's stealth (perception.h has sight and the awareness meter).
//
// A noise has a loudness in hexes. Sound spreads through the map like water: each open hex it passes costs one hex of
// loudness and each wall or piece of scenery it goes through costs three, so a shot behind a wall is heard closer than
// one in the open, and sound bends around corners. A watcher hears what reaches its hex, more of it the better its
// Perception, and turns toward it.
//
// An alerted watcher can shout for help: allies within earshot of the shout are alerted too and turn toward where it
// saw the target (the owner's "call for help / alarms"). Alarm boxes and sirens are louder shouts from scenery.
#pragma once

#include <vector>

#include "level.h"
#include "perception.h"

namespace canaveral {

enum class NoiseKind { SneakStep, Step, Run, Door, Melee, Gunshot, SilencedShot, Explosion, Shout, Siren };

// How far a noise of each kind carries, in hexes of open ground.
int noiseLoudness(NoiseKind kind);

struct Noise {
    int tile = -1;
    int loudness = 0;  // hexes
};

// How far sound has to travel from `tile` to every hex (1 per open hex, 3 per wall), per Fallout hex tile; -1 past
// `maxDistance`.
std::vector<int> soundDistance(int tile, int maxDistance, const LevelElevation* level);

// The farthest a noise carries for the keenest ear (Perception 10).
inline int maxReach(int loudness) { return loudness * 3 / 2; }

// How clearly a listener hears a noise that travelled `distance` (-1: not at all), 0..1. Perception scales the reach:
// 5 hears exactly the loudness, 1 about two thirds of it, 10 half again as far.
float hearing(int distance, int loudness, int perception);

struct Listener {
    int tile = -1;
    int perception = 5;
    int team = 0;
    AwarenessMeter* meter = nullptr;
};

// Makes a noise heard by every listener.
void broadcastNoise(const Noise& noise, const LevelElevation* level, std::vector<Listener>& listeners);

// The listener at `caller` (alerted, with a last-seen tile) shouts: its team's listeners that hear the shout are
// alerted toward that tile. Returns how many were newly alerted.
int raiseAlarm(const Listener& caller, const LevelElevation* level, std::vector<Listener>& listeners,
               NoiseKind kind = NoiseKind::Shout);

}  // namespace canaveral
