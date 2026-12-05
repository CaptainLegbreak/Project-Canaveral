// Fallout's AI packets (data\ai.txt in master.dat): how each kind of critter fights. A critter prototype names its
// packet by number; the packet says when it runs away, whether it uses chems and area attacks (grenades, bursts),
// what distance it keeps, how willing it is to take bad shots, and which lines of combatai.msg it shouts while it
// runs, moves, attacks, misses and gets hit. Canaveral turns a packet into its own AiPacket (ai.h) and uses the
// lines as barks, part of telegraphing what enemies are about to do.
#pragma once

#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "ai.h"
#include "dat.h"

namespace canaveral {

struct MessageRange {
    int start = 0, end = -1;  // inclusive; end < start: none
};

struct FalloutAiPacket {
    std::string name;
    int number = -1;
    int maxDistance = 0;      // hexes it keeps fighting within
    int minToHit = 0;         // won't attack with a lower chance
    int minHitPoints = 0;     // Fallout 1: runs away below this many hit points
    int aggression = 0;       // 0..100
    std::string runAwayMode;  // Fallout 2: none, coward, finger_hurts, bleeding, not_feeling_good, tourniquet, never
    std::string disposition;  // none, custom, coward, defensive, aggressive, berserk
    std::string distance;     // stay_close, charge, snipe, on_your_own, stay
    std::string chemUse;      // clean, stims_when_hurt_little, stims_when_hurt_lots, sometimes, anytime, always
    std::string areaAttack;   // always, sometimes, be_sure, be_careful, be_absolutely_sure, no_pref
    std::string hurtTooMuch;  // crippled, blind, crippled_legs, crippled_arms (comma separated)
    MessageRange run, move, attack, miss;
};

class AiPacketLibrary {
public:
    bool load(DatArchive& dat);  // data\ai.txt, and text\english\game\combatai.msg for the lines
    bool parse(const std::string& aiTxt);
    const FalloutAiPacket* byNumber(int number) const;
    size_t size() const { return packets_.size(); }
    void setMessages(std::map<int, std::string> m) { messages_ = std::move(m); }

    // A random line from a range ("" when the range is empty or the lines are missing).
    std::string line(const MessageRange& r, std::mt19937& rng) const;

private:
    std::map<int, FalloutAiPacket> packets_;
    std::map<int, std::string> messages_;
};

// Canaveral's packet for a critter with this Fallout packet and maximum hit points.
AiPacket toAiPacket(const FalloutAiPacket& p, int maxHitPoints);

}  // namespace canaveral
