// A map brought to life by its own scripts: every scripted object on the map (doors, critters, containers, spatial
// triggers) and the map's script get a script VM, run their start procedure and map_enter_p_proc as the game does
// when the player arrives, and act on a small model of the map's objects: where each is, whether it is visible,
// open, locked or destroyed, plus the variables (local per script, map, global) and timers they set.
//
// It is the step between conversations and a full game loop: the scripts' effects are real and checkable (which
// objects a map hides or shows on arrival, which doors are locked, which timers start), while the game operations
// it doesn't model yet are left to their defaults.
#pragma once

#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "dat.h"
#include "falloutmap.h"
#include "mapobjects.h"
#include "scriptvm.h"

namespace canaveral {

struct WorldObject {
    MapObject object;       // as placed on the map
    int tile = -1, elevation = 0;
    bool visible = true, open = false, locked = false, destroyed = false, created = false;
    int scriptIndex = -1;   // line in scripts.lst, or -1
    std::vector<int32_t> localVars;
};

struct WorldTimer {
    int object = -1;
    int delay = 0;          // game ticks
    int param = 0;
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
    // Runs one procedure of one object's script (use_p_proc, talk_p_proc, ...); false if it has none or fails.
    bool runProcedure(int object, const std::string& procedure);

    std::vector<WorldObject>& objects() { return objects_; }
    const std::vector<std::string>& errors() const { return errors_; }
    const std::vector<WorldTimer>& timers() const { return timers_; }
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
    std::vector<std::string> errors_, messages_;
    std::map<uint16_t, int> unhandled_;
    std::map<std::string, std::pair<IntScript, std::vector<uint8_t>>> cache_;
    std::mt19937 rng_{2241};
};

}  // namespace canaveral
