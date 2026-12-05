#include "mapobjects.h"

namespace canaveral {

namespace {

struct Reader {
    const std::vector<uint8_t>& d;
    size_t p = 0;
    bool ok = true;
    int32_t i32() {
        if (p + 4 > d.size()) {
            ok = false;
            p = d.size();
            return 0;
        }
        const uint32_t v = (uint32_t(d[p]) << 24) | (uint32_t(d[p + 1]) << 16) | (uint32_t(d[p + 2]) << 8) | d[p + 3];
        p += 4;
        return int32_t(v);
    }
};

constexpr int kScriptTypes = 5;
constexpr int kScriptsPerBlock = 16;

bool readScript(Reader& r, MapScript* s) {
    s->sid = r.i32();
    r.i32();  // next in list (unused on load)
    switch ((uint32_t(s->sid) >> 24) & 0xFF) {
        case 1:  // spatial
            s->builtTile = r.i32();
            s->radius = r.i32();
            break;
        case 2:  // timed
            s->time = r.i32();
            break;
        default:
            break;
    }
    s->flags = r.i32();
    s->scriptIndex = r.i32();
    r.i32();  // program pointer, meaningless on disk
    s->ownerId = r.i32();
    s->localVarsOffset = r.i32();
    s->localVarsCount = r.i32();
    for (int i = 0; i < 8; ++i) r.i32();  // run-time state saved with the script
    return r.ok;
}

bool readObject(Reader& r, const FalloutMap& map, ProtoKinds& kinds, MapObject* o, int depth, std::string* error) {
    if (depth > 16) {
        if (error) *error = "inventory nested too deep";
        return false;
    }
    o->id = r.i32();
    o->tile = r.i32();
    o->x = r.i32();
    o->y = r.i32();
    o->sx = r.i32();
    o->sy = r.i32();
    o->frame = r.i32();
    o->rotation = r.i32();
    o->fid = r.i32();
    o->flags = r.i32();
    o->elevation = r.i32();
    o->pid = r.i32();
    o->cid = r.i32();
    o->lightRadius = r.i32();
    o->lightIntensity = r.i32();
    r.i32();  // outline colour, not kept
    o->sid = r.i32();
    o->scriptIndex = r.i32();
    const int32_t held = r.i32();
    r.i32();  // inventory capacity
    r.i32();  // inventory pointer, meaningless on disk
    if (!r.ok) {
        if (error) *error = "object cut short";
        return false;
    }
    const ObjType type = pidType(o->pid);
    if (type == ObjType::Critter) {
        r.i32();  // reaction to the player
        r.i32();  // damage last turn
        r.i32();  // combat manoeuvre
        r.i32();  // action points left
        r.i32();  // combat results
        o->aiPacket = r.i32();
        o->team = r.i32();
        r.i32();  // who hit me
        o->hp = r.i32();
        o->radiation = r.i32();
        o->poison = r.i32();
    } else {
        r.i32();  // flags updated by scripts
        int extra = 0;
        if (type == ObjType::Item) {
            switch (static_cast<ItemKind>(kinds.kindOf(o->pid))) {
                case ItemKind::Weapon: extra = 2; break;
                case ItemKind::Ammo:
                case ItemKind::Misc:
                case ItemKind::Key: extra = 1; break;
                default: break;
            }
            if (kinds.kindOf(o->pid) < 0) {
                if (error) *error = "item prototype missing";
                return false;
            }
        } else if (type == ObjType::Scenery) {
            const int kind = kinds.kindOf(o->pid);
            if (kind < 0) {
                if (error) *error = "scenery prototype missing";
                return false;
            }
            switch (static_cast<SceneryKind>(kind)) {
                case SceneryKind::Door: extra = 1; break;
                case SceneryKind::Stairs:
                case SceneryKind::Elevator: extra = 2; break;
                case SceneryKind::LadderUp:
                case SceneryKind::LadderDown: extra = map.isFallout2() ? 2 : 1; break;
                default: break;
            }
        } else if (type == ObjType::Misc) {
            const int index = o->pid & 0xFFFFFF;
            if (index >= 0x10 && index <= 0x17) extra = 4;  // exit grids: map, tile, elevation, rotation
        }
        for (int i = 0; i < extra; ++i) o->extra.push_back(r.i32());
    }
    if (!r.ok || held < 0 || held > 100000) {
        if (error) *error = "object data cut short";
        return false;
    }
    for (int i = 0; i < held; ++i) {
        MapObject::Held h;
        h.quantity = r.i32();
        if (!readObject(r, map, kinds, &h.object, depth + 1, error)) return false;
        o->inventory.push_back(std::move(h));
    }
    return true;
}

}  // namespace

ProtoKinds::ProtoKinds(DatArchive* dat) : dat_(dat) {
    std::vector<uint8_t> b;
    if (dat_->read("PROTO\\ITEMS\\ITEMS.LST", &b)) items_ = parseList(b);
    if (dat_->read("PROTO\\SCENERY\\SCENERY.LST", &b)) scenery_ = parseList(b);
    if (dat_->read("PROTO\\WALLS\\WALLS.LST", &b)) walls_ = parseList(b);
    itemKinds_.assign(items_.size(), -2);
    sceneryKinds_.assign(scenery_.size(), -2);
}

int ProtoKinds::kindOf(int32_t pid) {
    const ObjType type = pidType(pid);
    std::vector<std::string>* names;
    std::vector<int>* kinds;
    const char* dir;
    if (type == ObjType::Item) {
        names = &items_;
        kinds = &itemKinds_;
        dir = "PROTO\\ITEMS\\";
    } else if (type == ObjType::Scenery) {
        names = &scenery_;
        kinds = &sceneryKinds_;
        dir = "PROTO\\SCENERY\\";
    } else {
        return -1;
    }
    const int index = (pid & 0xFFFFFF) - 1;
    if (index < 0 || index >= int(names->size())) return -1;
    int& k = (*kinds)[index];
    if (k == -2) {
        std::vector<uint8_t> b;
        k = -1;
        if (dat_->read(std::string(dir) + (*names)[index], &b) && b.size() >= 36)
            k = int32_t((uint32_t(b[32]) << 24) | (uint32_t(b[33]) << 16) | (uint32_t(b[34]) << 8) | b[35]);
    }
    return k;
}

bool ProtoKinds::readProto(int type, int index, std::vector<uint8_t>* out) {
    const std::vector<std::string>* names = type == int(ObjType::Item)      ? &items_
                                            : type == int(ObjType::Scenery) ? &scenery_
                                            : type == int(ObjType::Wall)    ? &walls_
                                                                            : nullptr;
    static const char* dirs[] = {"PROTO\\ITEMS\\", "", "PROTO\\SCENERY\\", "PROTO\\WALLS\\"};
    if (!names || index < 0 || index >= int(names->size())) return false;
    return dat_->read(std::string(dirs[type]) + (*names)[size_t(index)], out);
}

uint32_t ProtoKinds::extendedFlagsOf(int32_t pid) {
    auto it = extFlags_.find(pid);
    if (it != extFlags_.end()) return it->second;
    std::vector<uint8_t> b;
    uint32_t v = 0;
    // pid, message, art, light distance, light intensity, flags, then the extended flags.
    if (readProto(int(pidType(pid)), (pid & 0xFFFFFF) - 1, &b) && b.size() >= 28)
        v = (uint32_t(b[24]) << 24) | (uint32_t(b[25]) << 16) | (uint32_t(b[26]) << 8) | b[27];
    extFlags_[pid] = v;
    return v;
}

bool parseMapContents(const std::vector<uint8_t>& data, const FalloutMap& map, ProtoKinds& kinds, MapContents* out,
                      std::string* error) {
    Reader r{data};
    r.p = map.scriptsOffset;
    MapContents c;
    for (int type = 0; type < kScriptTypes; ++type) {
        const int32_t count = r.i32();
        if (!r.ok || count < 0 || count > 100000) {
            if (error) *error = "bad script list";
            return false;
        }
        const int blocks = (count + kScriptsPerBlock - 1) / kScriptsPerBlock;
        for (int b = 0; b < blocks; ++b) {
            std::vector<MapScript> block(kScriptsPerBlock);
            for (MapScript& s : block)
                if (!readScript(r, &s)) {
                    if (error) *error = "script list cut short";
                    return false;
                }
            const int32_t used = r.i32();
            r.i32();  // next block, meaningless on disk
            for (int i = 0; i < used && i < kScriptsPerBlock; ++i) c.scripts.push_back(block[i]);
        }
    }
    r.i32();  // total object count
    for (int e = 0; e < FalloutMap::kElevations; ++e) {
        const int32_t count = r.i32();
        if (!r.ok || count < 0 || count > 1000000) {
            if (error) *error = "bad object count";
            return false;
        }
        for (int i = 0; i < count; ++i) {
            MapObject o;
            if (!readObject(r, map, kinds, &o, 0, error)) return false;
            o.elevation = e;
            c.objects[e].push_back(std::move(o));
        }
    }
    c.endOffset = r.p;
    *out = std::move(c);
    return true;
}

}  // namespace canaveral
