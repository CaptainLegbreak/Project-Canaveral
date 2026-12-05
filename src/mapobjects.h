// The rest of a Fallout map file after the tiles: the script lists, then every object on each elevation (walls,
// scenery, items, critters, exit grids), each with its inventory.
//
// What follows an object's common fields depends on its prototype: critters carry combat data, hit points, radiation
// and poison; items and scenery carry a few more fields depending on their kind (a weapon's ammo, a door's state, a
// ladder's destination), which is read from the prototype file. ProtoKinds looks those kinds up.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "dat.h"
#include "falloutmap.h"

namespace canaveral {

enum class ObjType : int { Item = 0, Critter = 1, Scenery = 2, Wall = 3, Tile = 4, Misc = 5 };
inline ObjType pidType(int32_t pid) { return static_cast<ObjType>((uint32_t(pid) >> 24) & 0xF); }
inline ObjType fidType(int32_t fid) { return static_cast<ObjType>((uint32_t(fid) >> 24) & 0xF); }

enum class ItemKind : int { Armor = 0, Container = 1, Drug = 2, Weapon = 3, Ammo = 4, Misc = 5, Key = 6 };
enum class SceneryKind : int { Door = 0, Stairs = 1, Elevator = 2, LadderUp = 3, LadderDown = 4, Generic = 5 };

struct MapScript {
    int32_t sid = 0;  // top byte: 0 system, 1 spatial, 2 timed, 3 item, 4 critter
    int32_t builtTile = -1;  // spatial scripts: where they sit and how far they reach
    int32_t radius = 0;
    int32_t time = 0;  // timed scripts
    int32_t flags = 0;
    int32_t scriptIndex = -1;  // line in scripts.lst
    int32_t ownerId = -1;
    int32_t localVarsOffset = 0;
    int32_t localVarsCount = 0;
};

struct MapObject {
    int32_t id = 0;
    int32_t tile = -1;     // hex tile number (-1 inside an inventory)
    int32_t x = 0, y = 0;  // pixel offset within the hex
    int32_t sx = 0, sy = 0;
    int32_t frame = 0;
    int32_t rotation = 0;
    int32_t fid = 0;  // art: type in the top byte, the art list index in the low 12 bits
    int32_t flags = 0;
    int32_t elevation = 0;
    int32_t pid = 0;  // prototype: type in the top byte, the list index (from 1) in the low 24 bits
    int32_t cid = 0;
    int32_t lightRadius = 0;
    int32_t lightIntensity = 0;
    int32_t sid = -1;  // script id, or -1
    // Not from the map file: a 256-entry palette remap the renderer draws the object's art through (a unique's
    // finish, itemlook.h), or none. The caller keeps it alive while drawing.
    const uint8_t* remap = nullptr;
    int32_t scriptIndex = 0;

    // Critters
    int32_t aiPacket = 0;
    int32_t team = 0;
    int32_t hp = 0;
    int32_t radiation = 0;
    int32_t poison = 0;
    // Items and scenery: the kind-specific values, in file order (ammo count and type, charges, key code, door
    // flags, destinations, ...)
    std::vector<int32_t> extra;

    struct Held;
    std::vector<Held> inventory;
};

struct MapObject::Held {
    int32_t quantity = 0;
    MapObject object;
};

struct MapContents {
    std::vector<MapScript> scripts;
    std::vector<MapObject> objects[FalloutMap::kElevations];
    size_t endOffset = 0;  // where reading stopped; the file's end for a complete map
};

// Looks up an item's or a piece of scenery's kind from its prototype file (proto\items\items.lst and
// proto\scenery\scenery.lst name the .PRO files; the kind is the ninth 32-bit value of the file). Caches lookups.
class ProtoKinds {
public:
    explicit ProtoKinds(DatArchive* dat);
    // -1 when the prototype is missing.
    int kindOf(int32_t pid);
    // A wall's or scenery's extended flags (which decide how it turns see-through around the player); 0 if unknown.
    uint32_t extendedFlagsOf(int32_t pid);

private:
    bool readProto(int type, int index, std::vector<uint8_t>* out);
    DatArchive* dat_;
    std::vector<std::string> items_, scenery_, walls_;
    std::vector<int> itemKinds_, sceneryKinds_;
    std::map<int32_t, uint32_t> extFlags_;
};

// Reads the scripts and objects that follow the tiles parsed by parseMapTiles.
bool parseMapContents(const std::vector<uint8_t>& data, const FalloutMap& map, ProtoKinds& kinds, MapContents* out,
                      std::string* error = nullptr);

}  // namespace canaveral
