#include "scriptworld.h"

#include <algorithm>
#include <cctype>

#include "dialogue.h"
#include "protos.h"

namespace canaveral {

class WorldHost : public ScriptHost {
public:
    WorldHost(ScriptWorld& w, int self) : w_(w), self_(self) {}
    bool call(ScriptVm& vm, uint16_t op, const std::vector<ScriptValue>& a, ScriptValue* r) override;

private:
    ScriptWorld& w_;
    int self_;
};

struct ScriptWorld::Running {
    const IntScript* script;
    const std::vector<uint8_t>* code;
    std::unique_ptr<WorldHost> host;
    std::unique_ptr<ScriptVm> vm;
    std::string name;
};

ScriptWorld::ScriptWorld(DatArchive& dat, const FalloutMap& map, const MapContents& contents) : dat_(dat), map_(map) {
    std::vector<uint8_t> b;
    if (dat.read("SCRIPTS\\SCRIPTS.LST", &b)) scriptNames_ = parseList(b);
    if (dat.read("DATA\\VAULT13.GAM", &b)) {
        const auto vars = parseGameVariables(std::string(b.begin(), b.end()));
        for (size_t i = 0; i < vars.size(); ++i) globals_[int(i)] = vars[i].second;
    }
    for (size_t i = 0; i < map.globalVars.size(); ++i) mapVars_[int(i)] = map.globalVars[i];
    std::map<int32_t, const MapScript*> bySid;
    for (const MapScript& s : contents.scripts) bySid[s.sid] = &s;
    for (int e = 0; e < FalloutMap::kElevations; ++e)
        for (const MapObject& o : contents.objects[e]) {
            WorldObject w;
            w.object = o;
            w.tile = o.tile;
            w.elevation = e;
            w.visible = !(o.flags & 0x01);
            auto it = bySid.find(o.sid);
            if (o.sid != -1 && it != bySid.end()) {
                w.scriptIndex = it->second->scriptIndex;
                for (int k = 0; k < it->second->localVarsCount; ++k) {
                    const size_t at = size_t(it->second->localVarsOffset + k);
                    w.localVars.push_back(at < map.localVars.size() ? map.localVars[at] : 0);
                }
            }
            objects_.push_back(std::move(w));
        }
}

ScriptWorld::~ScriptWorld() = default;

WorldObject* ScriptWorld::objectAt(int handle) {
    const int i = handle - kFirstObject;
    return i >= 0 && size_t(i) < objects_.size() ? &objects_[size_t(i)] : nullptr;
}

ScriptWorld::Running* ScriptWorld::scriptFor(int handle) {
    auto it = vms_.find(handle);
    if (it != vms_.end()) return it->second.get();
    int index = -1;
    if (handle == 0) index = map_.scriptIndex - 1;  // the map header counts scripts from 1
    else if (WorldObject* o = objectAt(handle)) index = o->scriptIndex;
    if (index < 0 || size_t(index) >= scriptNames_.size()) return nullptr;
    std::string name = scriptNames_[size_t(index)];
    name = name.substr(0, name.find('.'));
    for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
    auto c = cache_.find(name);
    if (c == cache_.end()) {
        std::vector<uint8_t> code;
        IntScript s;
        if (!dat_.read("SCRIPTS\\" + name + ".INT", &code) || !parseIntScript(code, &s)) {
            errors_.push_back(name + ": cannot read");
            return nullptr;
        }
        c = cache_.emplace(name, std::make_pair(std::move(s), std::move(code))).first;
    }
    auto run = std::make_unique<Running>();
    run->script = &c->second.first;
    run->code = &c->second.second;
    run->host = std::make_unique<WorldHost>(*this, handle);
    run->vm = std::make_unique<ScriptVm>(*run->script, *run->code, run->host.get());
    run->vm->setExternals(&externals_);
    run->name = name;
    if (!run->vm->initialise()) {
        errors_.push_back(name + ": " + run->vm->error());
        return nullptr;
    }
    return (vms_[handle] = std::move(run)).get();
}

bool ScriptWorld::runProcedure(int handle, const std::string& procedure) {
    Running* r = scriptFor(handle);
    if (!r || !r->script->procedure(procedure) || r->script->procedure(procedure)->body < 0) return false;
    const bool ok = r->vm->callProcedure(procedure);
    if (!ok) errors_.push_back(r->name + " " + procedure + ": " + r->vm->error());
    return ok;
}

int ScriptWorld::enterMap() {
    int ran = 0;
    std::vector<int> handles{0};
    for (size_t i = 0; i < objects_.size(); ++i)
        if (objects_[i].scriptIndex >= 0) handles.push_back(kFirstObject + int(i));
    for (int h : handles) {
        if (!scriptFor(h)) continue;
        const size_t before = errors_.size();
        runProcedure(h, "start");
        runProcedure(h, "map_enter_p_proc");
        ran += errors_.size() == before;
    }
    for (auto& v : vms_)
        for (auto& u : v.second->vm->unhandled()) unhandled_[u.first] += 0;  // which ones, not how often
    return ran;
}

bool WorldHost::call(ScriptVm& vm, uint16_t op, const std::vector<ScriptValue>& a, ScriptValue* r) {
    auto n = [&](size_t k) { return k < a.size() ? vm.number(a[k]) : 0; };
    auto obj = [&](size_t k) { return w_.objectAt(n(k)); };
    WorldObject* self = w_.objectAt(self_);
    switch (op) {
        case 0x80BC: *r = ScriptValue::integer(self_); return true;            // self_obj
        case 0x80BF: *r = ScriptValue::integer(ScriptWorld::kPlayer); return true;  // dude_obj
        case 0x80BD: case 0x80BE: case 0x80C0: *r = ScriptValue::integer(0); return true;  // source/target/used-with
        case 0x80C1: {  // local_var
            const int i = n(0);
            *r = ScriptValue::integer(self && i >= 0 && size_t(i) < self->localVars.size() ? self->localVars[size_t(i)] : 0);
            return true;
        }
        case 0x80C2:
            if (self && n(0) >= 0) {
                if (size_t(n(0)) >= self->localVars.size()) self->localVars.resize(size_t(n(0)) + 1, 0);
                self->localVars[size_t(n(0))] = n(1);
            }
            return true;
        case 0x80C3: *r = ScriptValue::integer(w_.mapVars_[n(0)]); return true;
        case 0x80C4: w_.mapVars_[n(0)] = n(1); return true;
        case 0x80C5: *r = ScriptValue::integer(w_.globals_[n(0)]); return true;
        case 0x80C6: w_.globals_[n(0)] = n(1); return true;
        case 0x8100: *r = ScriptValue::integer(obj(0) ? obj(0)->object.pid : 0); return true;  // obj_pid
        case 0x80C8: *r = ScriptValue::integer(obj(0) ? int(pidType(obj(0)->object.pid)) : -1); return true;  // obj_type
        case 0x80D4: *r = ScriptValue::integer(obj(0) ? obj(0)->tile : -1); return true;  // tile_num
        case 0x80EC: *r = ScriptValue::integer(obj(0) ? obj(0)->elevation : 0); return true;  // elevation
        case 0x80E3: if (WorldObject* o = obj(0)) o->visible = n(1) == 0; return true;  // set_obj_visibility(obj, hidden)
        case 0x80F4: if (WorldObject* o = obj(0)) o->destroyed = true; return true;     // destroy_object
        case 0x80D5: {  // tile_num_in_direction(tile, direction, distance)
            HexGrid g;
            if (!g.validTile(n(0))) {
                *r = ScriptValue::integer(-1);
                return true;
            }
            const HexPos p = g.step(g.posOf(n(0)), static_cast<HexDir>(((n(1) % 6) + 6) % 6), std::max(0, n(2)));
            *r = ScriptValue::integer(g.tileOf(p));
            return true;
        }
        case 0x80CF: {  // tile_in_tile_rect(upper left, upper right, lower left, lower right, tile)
            HexGrid g;
            int minX = 1 << 30, maxX = -1, minY = 1 << 30, maxY = -1;
            for (int k = 0; k < 4; ++k) {
                if (!g.validTile(n(size_t(k)))) continue;
                const HexPos p = g.posOf(n(size_t(k)));
                minX = std::min(minX, p.x);
                maxX = std::max(maxX, p.x);
                minY = std::min(minY, p.y);
                maxY = std::max(maxY, p.y);
            }
            const HexPos t = g.posOf(std::max(0, n(4)));
            *r = ScriptValue::integer(g.validTile(n(4)) && t.x >= minX && t.x <= maxX && t.y >= minY && t.y <= maxY);
            return true;
        }
        case 0x814C: {  // rotation_to_tile(from, to)
            HexGrid g;
            *r = ScriptValue::integer(g.validTile(n(0)) && g.validTile(n(1)) && n(0) != n(1)
                                          ? int(g.direction(g.posOf(n(0)), g.posOf(n(1))))
                                          : 0);
            return true;
        }
        case 0x80D2: {  // tile_distance(tile, tile)
            HexGrid g;
            *r = ScriptValue::integer(g.validTile(n(0)) && g.validTile(n(1)) ? g.distance(g.posOf(n(0)), g.posOf(n(1))) : 9999);
            return true;
        }
        case 0x80D3: {  // tile_distance_objs(obj, obj)
            HexGrid g;
            WorldObject *x = obj(0), *y = obj(1);
            *r = ScriptValue::integer(x && y && g.validTile(x->tile) && g.validTile(y->tile)
                                          ? g.distance(g.posOf(x->tile), g.posOf(y->tile))
                                          : 9999);
            return true;
        }
        case 0x80B6:  // move_to(obj, tile, elevation)
            if (WorldObject* o = obj(0)) {
                o->tile = n(1);
                o->elevation = n(2);
            }
            *r = ScriptValue::integer(0);
            return true;
        case 0x80B7: {  // create_object_sid(pid, tile, elevation, sid)
            WorldObject o;
            o.object.pid = n(0);
            o.tile = o.object.tile = n(1);
            o.elevation = n(2);
            o.created = true;
            w_.objects_.push_back(o);
            *r = ScriptValue::integer(ScriptWorld::kFirstObject + int(w_.objects_.size()) - 1);
            return true;
        }
        case 0x8130: *r = ScriptValue::integer(obj(0) && obj(0)->open); return true;     // obj_is_open
        case 0x8131: if (WorldObject* o = obj(0)) o->open = true; return true;
        case 0x8132: if (WorldObject* o = obj(0)) o->open = false; return true;
        case 0x812D: *r = ScriptValue::integer(obj(0) && obj(0)->locked); return true;   // obj_is_locked
        case 0x812E: if (WorldObject* o = obj(0)) o->locked = true; return true;
        case 0x812F: if (WorldObject* o = obj(0)) o->locked = false; return true;
        case 0x80F0: w_.timers_.push_back({self_, n(1), n(2)}); return true;              // add_timer_event(obj, time, param)
        case 0x80B8: case 0x8154: w_.messages_.push_back(vm.text(a[0])); return true;    // display_msg, debug_msg
        case 0x810A: w_.messages_.push_back(vm.text(a[1])); return true;                 // float_msg(who, text, colour)
        case 0x80B4: {  // random(min, max), from the world's seeded generator so runs repeat
            std::uniform_int_distribution<int> d(std::min(n(0), n(1)), std::max(n(0), n(1)));
            *r = ScriptValue::integer(d(w_.rng_));
            return true;
        }
        default: return false;
    }
}

}  // namespace canaveral
