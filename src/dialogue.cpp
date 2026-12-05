#include "dialogue.h"

#include <algorithm>
#include <cctype>

#include "protos.h"

namespace canaveral {

DialogueHost::DialogueHost(DatArchive& dat, std::vector<std::string> scriptNames, Special player, Skills skills)
    : dat_(dat), scriptNames_(std::move(scriptNames)), player_(player), skills_(std::move(skills)) {}

std::vector<std::pair<std::string, int32_t>> parseGameVariables(const std::string& text) {
    std::vector<std::pair<std::string, int32_t>> out;
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(p, e - p);
        p = e + 1;
        const size_t comment = line.find("//");
        if (comment != std::string::npos) line.resize(comment);
        const size_t assign = line.find(":=");
        if (assign == std::string::npos) continue;
        std::string name = line.substr(0, assign);
        while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back()))) name.pop_back();
        size_t a = 0;
        while (a < name.size() && std::isspace(static_cast<unsigned char>(name[a]))) ++a;
        out.push_back({name.substr(a), int32_t(std::atoi(line.c_str() + assign + 2))});
    }
    return out;
}

ConversationResult applyWorldEvents(const std::vector<WorldEvent>& events, Factions& factions, int playerFaction,
                                    int speakerFaction, Progress& progress, const Special& player) {
    ConversationResult r;
    for (const WorldEvent& e : events) {
        switch (e.kind) {
            case WorldEvent::Attack:
                r.fight = true;
                factions.provoke(speakerFaction, playerFaction);
                break;
            case WorldEvent::Experience:
                r.experience += e.value;
                r.levelsGained += progress.addExperience(e.value, player);
                break;
            case WorldEvent::Caps:
                if (e.who == kPlayerHandle) r.caps += e.value;
                break;
            case WorldEvent::ItemGiven: r.items[e.value] += e.count; break;
            case WorldEvent::ItemTaken:
                if (e.who == kSpeakerHandle) r.items[e.value] -= e.count;
                break;
            default: break;
        }
    }
    return r;
}

bool DialogueHost::loadGlobals() {
    std::vector<uint8_t> b;
    if (!dat_.read("DATA\\VAULT13.GAM", &b)) return false;
    const auto vars = parseGameVariables(std::string(b.begin(), b.end()));
    globalNames_.clear();
    for (size_t i = 0; i < vars.size(); ++i) {
        globalNames_.push_back(vars[i].first);
        global_[int(i)] = vars[i].second;
    }
    return !vars.empty();
}

std::string DialogueHost::message(int list, int number) {
    // List n is scripts.lst's line n (counting from 1): its dialogue file.
    auto it = lists_.find(list);
    if (it == lists_.end()) {
        std::map<int, std::string> msgs;
        if (list >= 1 && size_t(list) <= scriptNames_.size()) {
            std::string name = scriptNames_[size_t(list - 1)];
            const size_t dot = name.find('.');
            if (dot != std::string::npos) name.resize(dot);
            for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
            std::vector<uint8_t> b;
            if (dat_.read("TEXT\\ENGLISH\\DIALOG\\" + name + ".MSG", &b)) msgs = parseMessages(b);
        }
        it = lists_.emplace(list, std::move(msgs)).first;
    }
    auto m = it->second.find(number);
    return m == it->second.end() ? "" : m->second;
}

std::string DialogueHost::lineOf(ScriptVm& vm, const ScriptValue& list, const ScriptValue& msg) {
    if (msg.isString()) return vm.text(msg);
    return message(vm.number(list), vm.number(msg));
}

void DialogueHost::showAndChoose(ScriptVm& vm) {
    // Shows the reply and options; runs the chosen option; repeats while options keep coming.
    for (int guard = 0; guard < 100; ++guard) {
        if (!turn_.reply.empty()) transcript.push_back(turn_.reply);
        if (turn_.options.empty()) return;
        const int pick = chooser ? chooser(turn_) : 0;
        if (pick < 0 || size_t(pick) >= turn_.options.size()) return;
        const DialogueOption chosen = turn_.options[size_t(pick)];
        transcript.push_back("> " + chosen.text);
        turn_ = DialogueTurn{};
        if (chosen.procedure >= 0 && !vm.callProcedure(chosen.procedure)) return;
        if (turn_.reply.empty() && turn_.options.empty()) return;
    }
}

bool DialogueHost::call(ScriptVm& vm, uint16_t op, const std::vector<ScriptValue>& a, ScriptValue* r) {
    auto n = [&](size_t k) { return k < a.size() ? vm.number(a[k]) : 0; };
    switch (op) {
        case 0x80DE: started = true; return true;  // start_gdialog
        case 0x80DF: return true;                   // end_dialogue
        case 0x811C: turn_ = DialogueTurn{}; return true;  // gsay_start
        case 0x811D: showAndChoose(vm); turn_ = DialogueTurn{}; return true;  // gsay_end
        case 0x811E: turn_.reply = lineOf(vm, a[0], a[1]); return true;      // gsay_reply(list, msg)
        case 0x8120:  // gsay_message(list, msg, reaction): a line with no answers
            transcript.push_back(lineOf(vm, a[0], a[1]));
            return true;
        case 0x811F:  // gsay_option(list, msg, proc, reaction)
            turn_.options.push_back({lineOf(vm, a[0], a[1]), n(2), n(3)});
            return true;
        case 0x8121: {  // giq_option(iq, list, msg, proc, reaction): clever options need Intelligence, dim ones its lack
            const int iq = n(0), in = player_[Stat::Intelligence];
            if ((iq >= 0 && in >= iq) || (iq < 0 && in <= -iq)) turn_.options.push_back({lineOf(vm, a[1], a[2]), n(3), n(4)});
            return true;
        }
        case 0x8105: *r = ScriptValue::text(message(n(0), n(1))); return true;  // message_str(list, msg)
        case 0x80B8: case 0x810A: transcript.push_back("(" + vm.text(a.back()) + ")"); return true;  // display_msg, float_msg
        case 0x80C1: *r = ScriptValue::integer(local_[n(0)]); return true;
        case 0x80C2: local_[n(0)] = n(1); return true;
        case 0x80C3: *r = ScriptValue::integer(map_[n(0)]); return true;
        case 0x80C4: map_[n(0)] = n(1); return true;
        case 0x80C5: *r = ScriptValue::integer(global_[n(0)]); return true;
        case 0x80C6:
            if (global_[n(0)] != n(1)) events.push_back({WorldEvent::Global, n(0), n(1), 0});
            global_[n(0)] = n(1);
            return true;
        case 0x8143:  // attack_setup(attacker, victim): Fallout 2's usual way to start a fight
            events.push_back({WorldEvent::Attack, 0, 0, n(1) == kPlayerHandle ? kPlayerHandle : kSpeakerHandle});
            return true;
        case 0x80D0: case 0x80DD:  // attack(who, ...): the speaker turns on the player
            events.push_back({WorldEvent::Attack, 0, 0, n(0) == kPlayerHandle ? kPlayerHandle : kSpeakerHandle});
            return true;
        case 0x80A1: events.push_back({WorldEvent::Experience, n(0), 0, kPlayerHandle}); return true;  // give_exp_points
        case 0x80E0: events.push_back({WorldEvent::Reaction, n(0), 0, kSpeakerHandle}); return true;  // dialogue_reaction
        case 0x80B3: *r = ScriptValue::integer(0); return true;  // reaction_influence: neutral
        case 0x80ED: events.push_back({WorldEvent::Kill, 0, 0, n(0)}); return true;  // kill_critter
        case 0x8138: *r = ScriptValue::integer(n(0) == kPlayerHandle ? playerCaps : speakerCaps); return true;
        case 0x8139: {  // item_caps_adjust(who, amount)
            int& caps = n(0) == kPlayerHandle ? playerCaps : speakerCaps;
            caps = std::max(0, caps + n(1));
            events.push_back({WorldEvent::Caps, n(1), 0, n(0) == kPlayerHandle ? kPlayerHandle : kSpeakerHandle});
            *r = ScriptValue::integer(0);
            return true;
        }
        case 0x80B7: {  // create_object_sid(pid, tile, elevation, script): a new object's handle
            const int h = nextHandle_++;
            created_[h] = n(0);
            *r = ScriptValue::integer(h);
            return true;
        }
        case 0x8100: {  // obj_pid
            auto it = created_.find(n(0));
            *r = ScriptValue::integer(it != created_.end() ? it->second : 0);
            return true;
        }
        case 0x80D8:    // add_obj_to_inven(who, obj)
        case 0x8116: {  // add_mult_objs_to_inven(who, obj, count)
            auto it = created_.find(n(1));
            const int pid = it != created_.end() ? it->second : n(1);
            const int count = op == 0x8116 ? std::max(1, n(2)) : 1;
            events.push_back({n(0) == kPlayerHandle ? WorldEvent::ItemGiven : WorldEvent::ItemTaken, pid, count, n(0)});
            return true;
        }
        case 0x80B4: {  // random(min, max)
            std::uniform_int_distribution<int> d(std::min(n(0), n(1)), std::max(n(0), n(1)));
            *r = ScriptValue::integer(d(rng_));
            return true;
        }
        case 0x80BF: *r = ScriptValue::integer(1); return true;  // dude_obj
        case 0x80BC: *r = ScriptValue::integer(2); return true;  // self_obj
        case 0x80A6:  // get_pc_stat
        case 0x80CA: {  // get_critter_stat(who, stat)
            const int stat = op == 0x80A6 ? n(0) : n(1);
            *r = ScriptValue::integer(stat >= 0 && stat < kStatCount ? player_.values[size_t(stat)] : 0);
            return true;
        }
        case 0x80AA: {  // has_skill(who, skill)
            const int sk = n(1);
            *r = ScriptValue::integer(sk >= 0 && sk < kSkillCount ? skills_.value(static_cast<Skill>(sk)) : 0);
            return true;
        }
        case 0x80AC: {  // roll_vs_skill(who, skill, modifier): 2 success, 0 failure (no criticals here)
            const int sk = n(1);
            const int v = (sk >= 0 && sk < kSkillCount ? skills_.value(static_cast<Skill>(sk)) : 0) + n(2);
            std::uniform_int_distribution<int> d(1, 100);
            *r = ScriptValue::integer(d(rng_) <= v ? 2 : 0);
            return true;
        }
        case 0x80AE: {  // do_check(who, stat, modifier)
            const int st = n(1);
            const int v = (st >= 0 && st < kStatCount ? player_.values[size_t(st)] : 0) + n(2);
            std::uniform_int_distribution<int> d(1, 10);
            *r = ScriptValue::integer(d(rng_) <= v ? 2 : 0);
            return true;
        }
        case 0x80AF: *r = ScriptValue::integer(n(0) >= 2); return true;  // is_success
        case 0x80B0: *r = ScriptValue::integer(n(0) == 1 || n(0) == 3); return true;  // is_critical
        case 0x80A4: *r = ScriptValue::text(n(0) == 1 ? "Chosen One" : "them"); return true;  // obj_name
        default: return false;
    }
}

}  // namespace canaveral
