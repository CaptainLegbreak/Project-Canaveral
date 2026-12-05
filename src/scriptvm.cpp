#include "scriptvm.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>

#include "scriptops.h"

namespace canaveral {

namespace {

constexpr size_t kReturnToCaller = 24;  // the start-up code's "drop the result, restore and exit"
constexpr size_t kStepLimit = 5000000;  // a runaway script stops here

const GameOpcodeInfo* gameInfo(uint16_t op) {
    for (const GameOpcodeInfo& g : kGameOpcodes)
        if (g.opcode == op) return &g;
    return nullptr;
}

}  // namespace

ScriptVm::ScriptVm(const IntScript& script, const std::vector<uint8_t>& code, ScriptHost* host)
    : script_(script), code_(code), host_(host) {}

bool ScriptVm::fail(const std::string& why) {
    char where[64];
    std::snprintf(where, sizeof where, " (at %zu)", ip_);
    error_ = why + where;
    return false;
}

ScriptValue ScriptVm::pop() {
    if (data_.empty()) {
        fail("data stack underflow");
        return {};
    }
    ScriptValue v = std::move(data_.back());
    data_.pop_back();
    return v;
}

ScriptValue ScriptVm::rpop() {
    if (returns_.empty()) {
        fail("return stack underflow");
        return {};
    }
    ScriptValue v = std::move(returns_.back());
    returns_.pop_back();
    return v;
}

std::string ScriptVm::text(const ScriptValue& v) const {
    if (v.type == ScriptValue::String) return v.s;
    if (v.type == ScriptValue::StaticString) {
        auto it = script_.strings.find(v.i);
        return it != script_.strings.end() ? it->second : std::string();
    }
    if (v.type == ScriptValue::Float) {
        char b[32];
        std::snprintf(b, sizeof b, "%.5f", v.f);
        return b;
    }
    return std::to_string(v.i);
}

std::string ScriptVm::identifier(int32_t offset) const {
    auto it = script_.identifiers.find(offset);
    return it != script_.identifiers.end() ? it->second : std::string();
}

int32_t ScriptVm::number(const ScriptValue& v) const {
    if (v.type == ScriptValue::Float) return int32_t(v.f);
    if (v.isString()) return std::atoi(text(v).c_str());
    return v.i;
}

bool ScriptVm::initialise() {
    ip_ = 0;
    exited_ = returned_ = false;
    if (!run()) return false;
    exited_ = false;  // the start-up code ends the program; procedures are called into it afterwards
    return true;
}

bool ScriptVm::callProcedure(const std::string& name) {
    for (size_t i = 0; i < script_.procedures.size(); ++i)
        if (script_.procedures[i].name == name) return callProcedure(int(i));
    error_ = "no procedure " + name;
    return false;
}

bool ScriptVm::callProcedure(int index) {
    if (index < 0 || size_t(index) >= script_.procedures.size() || script_.procedures[size_t(index)].body < 0)
        return fail("no such procedure");
    // As the game does: save where we are and a return into the start-up code, push the three saved words and the
    // argument count, and run the procedure until it returns.
    const size_t savedIp = ip_;
    const bool savedReturned = returned_;
    returns_.push_back(ScriptValue::integer(int32_t(ip_)));
    returns_.push_back(ScriptValue::integer(int32_t(kReturnToCaller)));
    for (int k = 0; k < 3; ++k) push(ScriptValue::integer(0));
    push(ScriptValue::integer(0));
    ip_ = size_t(script_.procedures[size_t(index)].body);
    returned_ = false;
    const bool ok = run();
    returned_ = savedReturned;
    if (ok && ip_ != savedIp) ip_ = savedIp;
    return ok;
}

bool ScriptVm::run() {
    loopOps_.clear();
    size_t steps = 0;  // per run: a runaway loop stops, a long-lived script doesn't
    while (!exited_ && !returned_) {
        ++executed_;
        if (++steps > kStepLimit) {
            // Name the game opcodes the loop keeps calling: usually one the host doesn't answer yet.
            std::vector<std::pair<int, uint16_t>> top;
            for (auto& g : loopOps_) top.push_back({g.second, g.first});
            std::sort(top.rbegin(), top.rend());
            std::string why = "step limit reached; looping on";
            char b[32];
            for (size_t k = 0; k < top.size() && k < 3; ++k) {
                std::snprintf(b, sizeof b, " %04X", top[k].second);
                why += b;
            }
            loopOps_.clear();
            return fail(why);
        }
        if (!step()) return false;
        if (!error_.empty()) return false;
    }
    return true;
}

bool ScriptVm::gameOpcode(uint16_t op) {
    ++loopOps_[op];
    const GameOpcodeInfo* info = gameInfo(op);
    if (!info) return fail("unknown opcode " + std::to_string(op));
    std::vector<ScriptValue> args(info->arguments);
    for (int k = int(info->arguments) - 1; k >= 0; --k) args[size_t(k)] = pop();
    ScriptValue result = ScriptValue::integer(0);
    bool handled = host_ && host_->call(*this, op, args, &result);
    if (!error_.empty()) return false;
    if (!handled) {
        bool found = false;
        for (auto& u : unhandled_)
            if (u.first == op) {
                ++u.second;
                found = true;
            }
        if (!found) unhandled_.push_back({op, 1});
    }
    if (info->returns) push(result);
    return true;
}

bool ScriptVm::step() {
    if (ip_ + 2 > code_.size()) return fail("ran off the end of the code");
    const uint16_t op = uint16_t((code_[ip_] << 8) | code_[ip_ + 1]);
    ip_ += 2;
    if (op == ScriptValue::Int || op == ScriptValue::Float || op == ScriptValue::StaticString) {
        if (ip_ + 4 > code_.size()) return fail("push past the end");
        const int32_t v =
            int32_t((uint32_t(code_[ip_]) << 24) | (uint32_t(code_[ip_ + 1]) << 16) | (uint32_t(code_[ip_ + 2]) << 8) | code_[ip_ + 3]);
        ip_ += 4;
        ScriptValue x;
        x.type = op;
        x.i = v;
        if (op == ScriptValue::Float) std::memcpy(&x.f, &v, 4);
        push(x);
        return true;
    }
    if (op < 0x8000) return fail("not an opcode");
    auto binary = [&](auto f) {
        const ScriptValue b = pop(), a = pop();
        push(f(a, b));
    };
    auto isFloat = [](const ScriptValue& v) { return v.type == ScriptValue::Float; };
    auto asFloat = [&](const ScriptValue& v) { return isFloat(v) ? v.f : float(number(v)); };
    auto compare = [&](const ScriptValue& a, const ScriptValue& b) -> int {
        if (a.isString() && b.isString()) return text(a).compare(text(b));
        if (isFloat(a) || isFloat(b)) {
            const float x = asFloat(a), y = asFloat(b);
            return x < y ? -1 : x > y ? 1 : 0;
        }
        const int32_t x = number(a), y = number(b);
        return x < y ? -1 : x > y ? 1 : 0;
    };
    auto arith = [&](const ScriptValue& a, const ScriptValue& b, char o) -> ScriptValue {
        if (o == '+' && (a.isString() || b.isString())) return ScriptValue::text(text(a) + text(b));
        if (isFloat(a) || isFloat(b)) {
            ScriptValue r;
            r.type = ScriptValue::Float;
            const float x = asFloat(a), y = asFloat(b);
            r.f = o == '+' ? x + y : o == '-' ? x - y : o == '*' ? x * y : (y != 0 ? x / y : 0);
            return r;
        }
        const int32_t x = number(a), y = number(b);
        switch (o) {
            case '+': return ScriptValue::integer(x + y);
            case '-': return ScriptValue::integer(x - y);
            case '*': return ScriptValue::integer(x * y);
            case '/': return ScriptValue::integer(y ? x / y : 0);
            default: return ScriptValue::integer(y ? x % y : 0);
        }
    };
    auto truth = [&](const ScriptValue& v) { return isFloat(v) ? v.f != 0 : v.type == ScriptValue::String ? !v.s.empty() : v.i != 0; };
    switch (op) {
        case 0x8000: case 0x8002: case 0x8003: case 0x804A: case 0x804B: return true;  // no-op, critical sections
        case 0x8004: ip_ = size_t(number(pop())); return true;  // jump
        case 0x8005: {  // call
            const int32_t index = number(pop());
            if (index < 0 || size_t(index) >= script_.procedures.size()) return fail("call to a bad procedure");
            const ScriptProcedure& p = script_.procedures[size_t(index)];
            if (p.flags & 0x04) return fail("call to an imported procedure " + p.name);
            if (p.body < 0) return fail("call to an empty procedure " + p.name);
            ip_ = size_t(p.body);
            return true;
        }
        case 0x8006: case 0x8007: pop(); pop(); return true;  // call_at, call_when: timed calls, not run here
        case 0x8008: case 0x8009: case 0x800A: case 0x800B: pop(); return true;  // callstart, exec, spawn, fork
        case 0x800C: push(rpop()); return true;  // A_TO_D
        case 0x800D: returns_.push_back(pop()); return true;  // D_TO_A
        case 0x800E: case 0x8010: exited_ = true; return true;  // exit, exit_prog
        case 0x800F: return true;  // detach
        case 0x8011: exited_ = true; return true;  // stop_prog
        case 0x8012: {  // fetch_global
            const size_t at = base_ + size_t(number(pop()));
            if (at >= data_.size()) return fail("global out of range");
            push(data_[at]);
            return true;
        }
        case 0x8013: {  // store_global
            const size_t at = base_ + size_t(number(pop()));
            ScriptValue v = pop();
            if (at >= data_.size()) return fail("global out of range");
            data_[at] = std::move(v);
            return true;
        }
        case 0x8014: {  // fetch_external
            const std::string name = identifier(number(pop()));
            auto it = externals_->find(name);
            push(it != externals_->end() ? it->second : ScriptValue::integer(0));
            return true;
        }
        case 0x8015: {  // store_external
            const std::string name = identifier(number(pop()));
            (*externals_)[name] = pop();
            return true;
        }
        case 0x8016: pop(); return true;  // export_var
        case 0x8017: pop(); pop(); return true;  // export_proc
        case 0x8018: {  // swap
            ScriptValue b = pop(), a = pop();
            push(b);
            push(a);
            return true;
        }
        case 0x8019: {  // swapa
            ScriptValue b = rpop(), a = rpop();
            returns_.push_back(b);
            returns_.push_back(a);
            return true;
        }
        case 0x801A: pop(); return true;
        case 0x801B: {
            ScriptValue v = pop();
            push(v);
            push(v);
            return true;
        }
        case 0x801C: ip_ = size_t(number(rpop())); return true;  // pop_return
        case 0x801D: ip_ = size_t(number(rpop())); returned_ = true; return true;  // pop_exit
        case 0x801E: rpop(); return true;  // pop_address
        case 0x801F: pop(); pop(); pop(); return true;  // pop_flags
        case 0x8020: pop(); pop(); pop(); ip_ = size_t(number(rpop())); return true;
        case 0x8021: pop(); pop(); pop(); ip_ = size_t(number(rpop())); returned_ = true; return true;
        case 0x8025: {  // pop_flags_return_val_exit
            ScriptValue v = pop();
            pop(); pop(); pop();
            ip_ = size_t(number(rpop()));
            returned_ = true;
            push(v);
            return true;
        }
        case 0x8027: pop(); pop(); return true;  // check_arg_count
        case 0x8028: {  // lookup_string_proc
            const std::string name = text(pop());
            int32_t index = -1;
            for (size_t k = 0; k < script_.procedures.size(); ++k)
                if (script_.procedures[k].name == name) index = int32_t(k);
            push(ScriptValue::integer(index));
            return true;
        }
        case 0x8029: frame_ = size_t(number(rpop())); return true;  // pop_base
        case 0x802A: while (data_.size() > frame_) data_.pop_back(); return true;  // pop_to_base
        case 0x802B: {  // push_base
            const int32_t n = number(pop());
            returns_.push_back(ScriptValue::integer(int32_t(frame_)));
            if (n < 0 || size_t(n) > data_.size()) return fail("bad frame size");
            frame_ = data_.size() - size_t(n);
            return true;
        }
        case 0x802C: base_ = data_.size(); return true;  // set_global
        case 0x802D: {  // fetch_proc_address
            const int32_t index = number(pop());
            if (index < 0 || size_t(index) >= script_.procedures.size()) return fail("bad procedure");
            push(ScriptValue::integer(script_.procedures[size_t(index)].body));
            return true;
        }
        case 0x802E: pop(); return true;  // dump
        case 0x802F: {  // if: the condition, then where to go when it is false
            const ScriptValue c = pop();
            const ScriptValue to = pop();
            if (!truth(c)) ip_ = size_t(number(to));
            return true;
        }
        case 0x8030: {  // while: jumps out when false, leaving the address otherwise
            const ScriptValue c = pop();
            if (!truth(c)) ip_ = size_t(number(pop()));
            return true;
        }
        case 0x8031: {  // store
            const size_t at = frame_ + size_t(number(pop()));
            ScriptValue v = pop();
            if (at >= data_.size()) return fail("local out of range");
            data_[at] = std::move(v);
            return true;
        }
        case 0x8032: {  // fetch
            const size_t at = frame_ + size_t(number(pop()));
            if (at >= data_.size()) return fail("local out of range");
            push(data_[at]);
            return true;
        }
        case 0x8033: binary([&](auto& a, auto& b) { return ScriptValue::integer(compare(a, b) == 0); }); return true;
        case 0x8034: binary([&](auto& a, auto& b) { return ScriptValue::integer(compare(a, b) != 0); }); return true;
        case 0x8035: binary([&](auto& a, auto& b) { return ScriptValue::integer(compare(a, b) <= 0); }); return true;
        case 0x8036: binary([&](auto& a, auto& b) { return ScriptValue::integer(compare(a, b) >= 0); }); return true;
        case 0x8037: binary([&](auto& a, auto& b) { return ScriptValue::integer(compare(a, b) < 0); }); return true;
        case 0x8038: binary([&](auto& a, auto& b) { return ScriptValue::integer(compare(a, b) > 0); }); return true;
        case 0x8039: binary([&](auto& a, auto& b) { return arith(a, b, '+'); }); return true;
        case 0x803A: binary([&](auto& a, auto& b) { return arith(a, b, '-'); }); return true;
        case 0x803B: binary([&](auto& a, auto& b) { return arith(a, b, '*'); }); return true;
        case 0x803C: binary([&](auto& a, auto& b) { return arith(a, b, '/'); }); return true;
        case 0x803D: binary([&](auto& a, auto& b) { return arith(a, b, '%'); }); return true;
        case 0x803E: binary([&](auto& a, auto& b) { return ScriptValue::integer(truth(a) && truth(b)); }); return true;
        case 0x803F: binary([&](auto& a, auto& b) { return ScriptValue::integer(truth(a) || truth(b)); }); return true;
        case 0x8040: binary([&](auto& a, auto& b) { return ScriptValue::integer(number(a) & number(b)); }); return true;
        case 0x8041: binary([&](auto& a, auto& b) { return ScriptValue::integer(number(a) | number(b)); }); return true;
        case 0x8042: binary([&](auto& a, auto& b) { return ScriptValue::integer(number(a) ^ number(b)); }); return true;
        case 0x8043: push(ScriptValue::integer(~number(pop()))); return true;
        case 0x8044: push(ScriptValue::integer(int32_t(std::floor(asFloat(pop()))))); return true;
        case 0x8045: push(ScriptValue::integer(!truth(pop()))); return true;
        case 0x8046: {
            ScriptValue v = pop();
            if (isFloat(v)) v.f = -v.f;
            else v = ScriptValue::integer(-number(v));
            push(v);
            return true;
        }
        case 0x8047: case 0x8048: pop(); return true;  // wait, cancel
        case 0x8049: return true;                      // cancel_all
        default: break;
    }
    if (op >= 0x80A1) return gameOpcode(op);
    return fail("unsupported opcode " + std::to_string(op));
}

}  // namespace canaveral
