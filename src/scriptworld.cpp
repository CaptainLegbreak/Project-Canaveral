#include "scriptworld.h"

#include <algorithm>
#include <cctype>

#include "dialogue.h"
#include "pathing.h"
#include "protos.h"

namespace canaveral {

constexpr int64_t kMorning = 8 * 60 * 600;  // the first day starts at 8:00 (game ticks)
constexpr int kTicksPerWalkStep = 4;        // a hex every 0.4 s walking,
constexpr int kTicksPerRunStep = 2;         // every 0.2 s running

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

ScriptWorld::ScriptWorld(DatArchive& dat, const FalloutMap& map, const MapContents& contents)
    : dat_(dat), map_(map), level_(buildLevel(map, contents)) {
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
    if (handle == kPlayer) return playerIndex_ >= 0 ? &objects_[size_t(playerIndex_)] : nullptr;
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
            // Once per map: some maps name scripts the game never shipped.
            if (missing_.insert(name).second) errors_.push_back(name + ": cannot read");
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

void ScriptWorld::addPlayer(int tile, int elevation, int32_t fid, const Special& special, const Skills& skills) {
    WorldObject p;
    p.object.pid = int32_t(1u << 24);
    p.object.fid = fid;
    p.object.tile = p.tile = tile;
    p.elevation = p.object.elevation = elevation;
    p.object.rotation = 2;
    p.created = true;
    objects_.push_back(p);
    playerIndex_ = int(objects_.size()) - 1;
    playerSpecial_ = special;
    std::vector<uint8_t> b;
    dialogue_ = std::make_unique<DialogueHost>(dat_, scriptNames_, special, skills);
    dialogue_->started = false;
}

void ScriptWorld::walk(int handle, int tile) {
    WorldObject* o = objectAt(handle);
    if (!o || !HexGrid().validTile(tile) || tile == o->tile) return;
    o->walkTo = tile;
    o->path.clear();
    o->pathAt = 0;
    o->stepSize = o->stepTicks = 4;
}

std::vector<std::string> ScriptWorld::talk(int handle, std::function<int(const DialogueTurn&)> chooser,
                                           std::vector<WorldEvent>* events) {
    if (!dialogue_) dialogue_ = std::make_unique<DialogueHost>(dat_, scriptNames_, playerSpecial_, Skills(playerSpecial_));
    dialogue_->chooser = std::move(chooser);
    dialogue_->transcript.clear();
    dialogue_->events.clear();
    talking_ = true;
    runProcedure(handle, "talk_p_proc");
    talking_ = false;
    if (events) *events = dialogue_->events;
    return dialogue_->transcript;
}

int ScriptWorld::advance(int ticks) {
    int ran = 0;
    const int64_t end = time_ + std::max(0, ticks);
    while (time_ < end) {
        const int64_t step = std::min<int64_t>(10, end - time_);  // a second at a time
        time_ += step;
        // Timers due by now, oldest first (a timer's procedure may set new ones).
        for (size_t k = 0; k < timers_.size(); ++k) {
            if (timers_[k].fired || timers_[k].due > time_) continue;
            timers_[k].fired = true;
            fixedParam_ = timers_[k].param;
            ran += runProcedure(timers_[k].object, "timed_event_p_proc");
        }
        // Walks: a hex at a time toward the target, around walls when the level says where they are.
        for (WorldObject& o : objects_) {
            if (o.walkTo < 0 || o.destroyed) continue;
            o.stepTicks -= int(step);
            while (o.stepTicks <= 0 && o.walkTo >= 0) {
                HexGrid g;
                if (o.tile == o.walkTo || !g.validTile(o.tile)) {
                    o.walkTo = -1;
                    break;
                }
                // The way around walls, found when the walk starts or its target changes.
                if (o.pathAt >= o.path.size() || o.path.back() != o.walkTo) {
                    const LevelElevation& le = level_.elevations[std::clamp(o.elevation, 0, FalloutMap::kElevations - 1)];
                    o.path = le.present ? findPath(le, o.tile, o.walkTo, 200) : std::vector<int>{};
                    o.pathAt = 0;
                    if (o.path.empty()) {
                        // No way there (fenced in, or the target itself is blocked): stand still. Never through a wall.
                        o.walkTo = -1;
                        break;
                    }
                }
                o.tile = o.path[o.pathAt++];
                o.stepTicks += o.stepSize;
                if (o.tile == o.walkTo) o.walkTo = -1;
            }
        }
        // Heartbeats.
        for (size_t i = 0; i < objects_.size(); ++i) {
            const WorldObject& o = objects_[i];
            if (o.scriptIndex < 0 || o.destroyed || pidType(o.object.pid) != ObjType::Critter) continue;
            ran += runProcedure(kFirstObject + int(i), "critter_p_proc");
        }
    }
    return ran;
}

bool ScriptWorld::use(int handle) {
    WorldObject* o = objectAt(handle);
    if (!o || o->destroyed) return false;
    overridden_ = false;
    const bool scripted = runProcedure(handle, "use_p_proc");
    if (overridden_) return scripted;
    if (pidType(o->object.pid) == ObjType::Scenery && !o->locked) {
        o->open = !o->open;
        return true;
    }
    return scripted;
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
        case 0x80CE:    // animate_move_obj_to_tile(obj, tile, flags)
        case 0x8113:    // reg_anim_obj_move_to_tile(obj, tile, delay)
        case 0x8114:    // reg_anim_obj_run_to_tile(obj, tile, delay)
            // The critter starts walking there; game time moves it a hex at a time, and it is busy until it arrives.
            if (WorldObject* o = obj(0); o && HexGrid().validTile(n(1)) && n(1) != o->tile) {
                o->walkTo = n(1);
                o->stepSize = o->stepTicks = op == 0x8114 ? kTicksPerRunStep : kTicksPerWalkStep;
            }
            return true;
        case 0x80E7: *r = ScriptValue::integer(obj(0) && obj(0)->walkTo >= 0); return true;  // anim_busy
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
        case 0x80F0: {  // add_timer_event(obj, delay, param)
            WorldTimer tm;
            tm.object = n(0) >= ScriptWorld::kFirstObject ? n(0) : self_;
            tm.delay = n(1);
            tm.param = n(2);
            tm.due = w_.time_ + std::max(0, n(1));
            w_.timers_.push_back(tm);
            return true;
        }
        case 0x80F1:  // rm_timer_event(obj)
            for (WorldTimer& tm : w_.timers_)
                if (tm.object == n(0)) tm.fired = true;
            return true;
        case 0x8143:  // attack_setup(attacker, victim)
            w_.attacks_.push_back({n(0), n(1)});
            if (w_.dialogue_ && w_.talking_) w_.dialogue_->call(vm, op, a, r);
            return true;
        case 0x80D0: case 0x80DD:  // attack(who, ...): self attacks `who`
            w_.attacks_.push_back({self_, n(0)});
            if (w_.dialogue_ && w_.talking_) w_.dialogue_->call(vm, op, a, r);
            return true;
        case 0x80F7: *r = ScriptValue::integer(w_.fixedParam_); return true;  // fixed_param
        case 0x80B9: w_.overridden_ = true; return true;                       // script_overrides
        case 0x80EA: *r = ScriptValue::integer(int32_t(w_.time_ + kMorning)); return true;  // game_time
        case 0x80EB: *r = ScriptValue::integer(int32_t((w_.time_ + kMorning) / 10)); return true;
        case 0x80F6: {  // game_time_hour: hours and minutes as HHMM
            const int64_t minutes = (w_.time_ + kMorning) / 600 % (24 * 60);
            *r = ScriptValue::integer(int32_t(minutes / 60 * 100 + minutes % 60));
            return true;
        }
        case 0x80F2: *r = ScriptValue::integer(n(0) * 10); return true;  // game_ticks(seconds)
        case 0x80B8: case 0x8154: w_.messages_.push_back(vm.text(a[0])); return true;    // display_msg, debug_msg
        case 0x810A: w_.messages_.push_back(vm.text(a[1])); return true;                 // float_msg(who, text, colour)
        case 0x80B4: {  // random(min, max), from the world's seeded generator so runs repeat
            std::uniform_int_distribution<int> d(std::min(n(0), n(1)), std::max(n(0), n(1)));
            *r = ScriptValue::integer(d(w_.rng_));
            return true;
        }
        default:
            // Conversations, stats, skills and the rest the dialogue host knows.
            return w_.dialogue_ && w_.dialogue_->call(vm, op, a, r);
    }
}

}  // namespace canaveral
