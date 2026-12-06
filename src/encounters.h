// Fallout 2's random encounters (data\worldmap.txt in master.dat). The world map rolls an encounter table for the
// square the player crosses; an entry names one or more encounter groups ("(2-5) Raiders AND (1-3) Dogs") and the
// group says which critters come, in what proportions, what they carry and how they stand around the player. Random
// encounter maps (Desert Encounter 1 and the rest) hold no critters of their own: these tables fill them.
// Canaveral reads them to fill its own encounters the same way; conditions on the player and the world (If(...)) are
// kept as text and checked by the caller.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace canaveral {

struct EncounterItem {
    int pid = 0;
    int minCount = 1, maxCount = 1;
    bool wielded = false;
};

// One kind of critter in a group (a "type_NN" line).
struct EncounterCritter {
    int pid = 0;
    int ratio = -1;         // percent of the group; -1: exactly one comes whatever the group's size (a leader)
    bool dead = false;      // lies dead on the map (a victim the group left behind)
    int script = -1;        // its script, a line of scripts.lst
    int distance = -1;      // hexes from the player, when the line fixes it
    std::string condition;  // If(...) text, empty when it always comes
    std::vector<EncounterItem> items;
};

struct EncounterGroup {
    std::string name;
    std::vector<EncounterCritter> critters;
    std::string position = "surrounding";  // surrounding, wedge, straight_line, double_line, cone, huddle
    int spacing = 1, distance = -1;        // hexes between them; from the player (-1: from Perception)
    int team = -1;
};

// One possible group in an encounter table entry.
struct EncounterPart {
    int minCount = 1, maxCount = 1;
    std::string group;
};

struct EncounterEntry {
    int chance = 0;  // percent
    std::vector<EncounterPart> parts;
    bool ambush = false;  // the groups are hostile to the player ("AMBUSH Player"); else they mind their business
    bool fighting = false;  // the groups fight each other ("FIGHTING")
    bool special = false;
    std::string condition;
};

struct EncounterTable {
    std::string name;  // lookup_name
    std::vector<std::string> maps;
    std::vector<EncounterEntry> entries;
};

// A critter to place: who it is, what it carries and whether it is already dead.
struct SpawnedCritter {
    int pid = 0;
    bool dead = false;
    int script = -1;
    int distance = -1;
    std::vector<std::pair<int, int>> items;  // pid, count
    int wieldedPid = -1;
};

// What a condition reads: the player's level and the game's global variables.
struct EncounterContext {
    int playerLevel = 1;
    std::function<int(int)> global;  // empty: every global is 0
};

// Fallout's If(...) conditions, joined by And: If(Player(Level) > 4), If(Global(1) > 1), If(Rand(10%)).
// An empty condition holds; one it can't read holds too (the line comes, as most do).
bool conditionHolds(const std::string& condition, const EncounterContext& ctx, std::mt19937& rng);

// data\maps.txt: the map file (without .MAP) for a map's lookup name ("Desert Encounter 1" -> "desert1").
std::string mapFileFor(const std::string& mapsTxt, const std::string& lookupName);

// Where a group stands around the player: hexes `distance` away for "surrounding", else bunched `spacing` apart
// in one direction (wedge, lines, cone, huddle). `open` says which hexes can be stood on; taken hexes aren't reused.
std::vector<int> placeGroup(const EncounterGroup& g, int count, int playerTile, int distance,
                            const std::function<bool(int)>& open, std::mt19937& rng);

class EncounterLibrary {
public:
    bool parse(const std::string& text);
    const EncounterGroup* group(const std::string& name) const;
    const EncounterTable* table(const std::string& lookupName) const;
    const std::vector<EncounterTable>& tables() const { return tables_; }
    size_t groupCount() const { return groups_.size(); }
    // Diablo II's area level for a table (the owner's ruling: monsters are Diablo II's): every monster met through
    // it fights at this level whatever its own. The mean over the table's entries of each entry's mean monster level,
    // stretched to Diablo II's spread (balance.h's stretchAreaLevel); `levelOf` gives a critter prototype's own level,
    // from its experience. 1 when the table has no critters.
    int areaLevel(const EncounterTable& t, const std::function<int(int pid)>& levelOf) const;

    // Fills a group of `count` critters: the leaders (no ratio) and the dead first, then the rest by ratio.
    // `allowed` decides each line's condition (an empty condition is always allowed).
    template <class Allowed>
    std::vector<SpawnedCritter> roll(const EncounterGroup& g, int count, std::mt19937& rng, Allowed allowed) const {
        std::vector<SpawnedCritter> out;
        std::vector<const EncounterCritter*> byRatio;
        int total = 0;
        for (const EncounterCritter& c : g.critters) {
            if (!c.condition.empty() && !allowed(c.condition)) continue;
            if (c.ratio < 0 || c.dead) out.push_back(spawn(c, rng));
            else if (c.ratio > 0) {
                byRatio.push_back(&c);
                total += c.ratio;
            }
        }
        // Only critters count toward the group's size: a line may also leave an item or scenery (a Xander root).
        int living = 0;
        for (const SpawnedCritter& s : out) living += !s.dead && (uint32_t(s.pid) >> 24) == 1;
        for (int guard = 0; living < count && total > 0 && guard < 4 * count + 8; ++guard) {
            int r = std::uniform_int_distribution<int>(1, total)(rng);
            for (const EncounterCritter* c : byRatio)
                if ((r -= c->ratio) <= 0) {
                    out.push_back(spawn(*c, rng));
                    living += (uint32_t(c->pid) >> 24) == 1;
                    break;
                }
        }
        return out;
    }

    static SpawnedCritter spawn(const EncounterCritter& c, std::mt19937& rng);

private:
    std::vector<EncounterGroup> groups_;
    std::map<std::string, size_t> byName_;  // lower case
    std::vector<EncounterTable> tables_;
};

}  // namespace canaveral
