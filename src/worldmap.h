// The world map: Fallout 2's map of squares (data\worldmap.txt [Tile N] sections, 7 x 6 squares of 50 pixels each
// per tile, four tiles across) with each square's terrain, how often encounters come there in the morning, afternoon
// and night, and which encounter table it rolls; the places on it (data\city.txt: each area's name and position).
// Canaveral travels it the way Fallout does: the party walks a straight line at a pace the terrain sets, the clock runs
// while it walks, and each square it enters may stop it for an encounter rolled from that square's table.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "encounters.h"

namespace canaveral {

enum class Terrain { Desert, Mountain, City, Ocean };

struct WorldSquare {
    Terrain terrain = Terrain::Desert;
    int chance[3] = {0, 0, 0};  // percent per square entered: morning, afternoon, night
    std::string table;          // encounter table lookup name, empty: none
};

struct WorldArea {
    std::string name;
    int x = 0, y = 0;  // world map pixels
    bool startsKnown = false;
};

class WorldMap {
public:
    static constexpr int kSquarePixels = 50;
    static constexpr int kTileSquaresX = 7, kTileSquaresY = 6;

    bool parse(const std::string& worldmapTxt, const std::string& cityTxt);
    int width() const { return width_; }   // in squares
    int height() const { return height_; }
    const WorldSquare* square(int sx, int sy) const;
    const WorldSquare* squareAt(int px, int py) const { return square(px / kSquarePixels, py / kSquarePixels); }
    const WorldArea* area(const std::string& name) const;
    const std::vector<WorldArea>& areas() const { return areas_; }
    // Each tile's walk mask (worldmap.txt walk_mask_name, data\\<name>.msk): one bit per pixel, 1 where the party
    // can't walk (the sea). `read` fetches a mask file's bytes by its name; tiles without one are all walkable.
    int loadWalkMasks(const std::function<bool(const std::string& name, std::vector<uint8_t>* out)>& read);
    bool water(int px, int py) const;
    // A walkable way from one point to another around the sea: waypoints in pixels, ending at the goal (empty when
    // there is none). Straight when nothing is in the way.
    std::vector<std::pair<int, int>> route(int x0, int y0, int x1, int y1) const;
    // The terrain's travel cost (worldmap.txt terrain_types: Desert 1, Mountain 2): pace is divided by it.
    int cost(Terrain t) const { return costs_[int(t)]; }

private:
    int width_ = 0, height_ = 0;
    std::vector<WorldSquare> squares_;
    std::vector<WorldArea> areas_;
    int costs_[4] = {1, 2, 1, 1};
    int tilesAcross_ = 4;
    std::vector<std::string> maskNames_;            // by tile
    std::vector<std::vector<uint8_t>> masks_;       // by tile: 300 rows of 44 bytes
    bool clearLine(int x0, int y0, int x1, int y1) const;
};

// What happened on a journey.
struct JourneyStop {
    int minutes = 0;  // game minutes since setting out
    int x = 0, y = 0;  // where, in world map pixels
    std::string table;
    const EncounterEntry* encounter = nullptr;  // null: arrived
    bool unreachable = false;  // no way there on foot (the Enclave's oil rig): the party never set out
};

struct TravelOptions {
    float pixelsPerHour = 16.0f;  // on desert; Canaveral's pace: Arroyo to Klamath, mostly mountains, in about a day
    int startMinuteOfDay = 8 * 60;
    // An Outdoorsman check to slip past an encounter (Fallout 2 lets a good scout avoid some): percent, 0 = never.
    int avoidChance = 0;
};

// Walks from (x0,y0) to (x1,y1), around the sea when the walk masks are loaded. Every square entered rolls its chance for the time of day; on success the square's
// table is rolled (conditions through ctx) and the journey stops there. Returns where it stopped and when.
JourneyStop travel(const WorldMap& map, const EncounterLibrary& encounters, int x0, int y0, int x1, int y1,
                   const TravelOptions& opt, const EncounterContext& ctx, std::mt19937& rng);

// The time of day Fallout's encounter chances use: 0 morning (6:00-11:59), 1 afternoon (12:00-17:59), 2 night.
int dayPart(int minuteOfDay);

// Rolls an encounter table the way the world map does: d100 against the chances in order, skipping entries whose
// conditions fail; null when the roll lands on nothing (or only on a special encounter).
const EncounterEntry* rollTable(const EncounterTable& t, const EncounterContext& ctx, std::mt19937& rng);

}  // namespace canaveral
