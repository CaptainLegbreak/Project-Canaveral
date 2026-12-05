// A map brought to life by its own scripts: every scripted object on the map (doors, critters, containers, spatial
// triggers) and the map's script get a script VM, run their start procedure and map_enter_p_proc as the game does
// when the player arrives, and act on a small model of the map's objects: where each is, whether it is visible,
// open, locked or destroyed, plus the variables (local per script, map, global) and timers they set.
//
// It is the step between conversations and a full game loop: the scripts' effects are real and checkable (which
// objects a map hides or shows on arrival, which doors are locked, which timers start), while the game operations
// it doesn't model yet are left to their defaults.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "dat.h"
#include "falloutmap.h"
#include "level.h"
#include "mapobjects.h"
#include "dialogue.h"
#include "scriptvm.h"

namespace canaveral {

struct WorldObject {
    MapObject object;       // as placed on the map
    int tile = -1, elevation = 0;
    bool visible = true, open = false, locked = false, destroyed = false, created = false;
    int scriptIndex = -1;   // line in scripts.lst, or -1
    int walkTo = -1;        // where a scripted walk is taking it (-1: standing)
    std::vector<int> path;  // the way there, around walls, and how far along it
    size_t pathAt = 0;
    int stepTicks = 0;      // game ticks until its next step
    int stepSize = 4;       // game ticks a step takes (walking or running)
    std::vector<int32_t> localVars;
};

struct WorldTimer {
    int object = -1;
    int delay = 0;          // game ticks (tenths of a second) from when it was set
    int param = 0;
    int64_t due = 0;        // the game time it fires at
    bool fired = false;
};

class ScriptWorld {
public:
    static constexpr int kPlayer = 1;
    static constexpr int kFirstObject = 100;  // object handles: kFirstObject + index

    ScriptWorld(DatArchive& dat, const FalloutMap& map, const MapContents& contents);
    ~ScriptWorld();

    // Runs every script's start and map_enter_p_proc, the map's script first. Returns how many scripts ran
    // through; problems are in errors().
    int enterMap();
    // Lets game time pass (in game ticks, ten a second): timers that come due run their object's
    // timed_event_p_proc with their parameter, and every scripted critter's critter_p_proc runs once a second, as
    // its heartbeat. Returns how many procedures ran.
    int advance(int ticks);
    // The player uses an object (a door, a container, a switch): its use_p_proc runs, and unless the script takes
    // over (script_overrides), a door opens or closes, if it isn't locked. Returns false when nothing happens.
    bool use(int object);
    int64_t gameTime() const { return time_; }

    // Puts the player on the map at `tile`, drawn with critter art `fid`; scripts see it as dude_obj (handle kPlayer).
    void addPlayer(int tile, int elevation, int32_t fid, const Special& special, const Skills& skills);
    // Starts a walk (the player's or a critter's), around walls; it happens as game time passes.
    void walk(int object, int tile);
    // Talks to an object with a talk_p_proc: the conversation runs from its script, `chooser` picking the player's
    // answers. Returns what was said (empty when it has nothing to say), and its effects on the world.
    std::vector<std::string> talk(int object, std::function<int(const DialogueTurn&)> chooser,
                                  std::vector<WorldEvent>* events = nullptr);

    // Runs one procedure of one object's script (use_p_proc, talk_p_proc, ...); false if it has none or fails.
    bool runProcedure(int object, const std::string& procedure);

    std::vector<WorldObject>& objects() { return objects_; }
    // An object by handle (kPlayer, or kFirstObject + index); null if none. Valid until objects are added.
    WorldObject* object(int handle) { return objectAt(handle); }
    const std::vector<std::string>& errors() const { return errors_; }
    const std::vector<WorldTimer>& timers() const { return timers_; }
    // Fights scripts start (attacker, victim), outside conversations too: a critter_p_proc that attacks the player
    // when a hostility flag is set, say.
    const std::vector<std::pair<int, int>>& attacks() const { return attacks_; }
    const std::vector<std::string>& messages() const { return messages_; }
    std::map<int, int32_t>& globals() { return globals_; }
    std::map<int, int32_t>& mapVars() { return mapVars_; }
    const std::map<uint16_t, int>& unhandled() const { return unhandled_; }
    int scriptsLoaded() const { return int(vms_.size()); }

private:
    friend class WorldHost;
    struct Running;
    Running* scriptFor(int object);
    WorldObject* objectAt(int handle);

    DatArchive& dat_;
    const FalloutMap& map_;
    std::vector<std::string> scriptNames_;
    std::vector<WorldObject> objects_;
    std::map<int, std::unique_ptr<Running>> vms_;  // by object handle; the map's script under 0
    std::map<int, int32_t> globals_, mapVars_;
    std::map<std::string, ScriptValue> externals_;
    std::vector<WorldTimer> timers_;
    std::vector<std::pair<int, int>> attacks_;
    std::vector<std::string> errors_, messages_;
    std::map<uint16_t, int> unhandled_;
    std::map<std::string, std::pair<IntScript, std::vector<uint8_t>>> cache_;
    std::mt19937 rng_{2241};
    int playerIndex_ = -1;
    Special playerSpecial_;
    std::unique_ptr<DialogueHost> dialogue_;  // conversations, stats and skills
    bool talking_ = false;
    Level level_;
    std::set<std::string> missing_;
    int64_t time_ = 0;       // game ticks since arrival, from the morning of the first day
    int fixedParam_ = 0;     // the parameter of the timer being run
    bool overridden_ = false;
};

}  // namespace canaveral
