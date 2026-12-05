// Runs Fallout's compiled scripts: the stack machine their .int files are written for. Values are integers, floats
// and strings on a data stack; a second stack holds return addresses and saved frames. Procedures are called with
// their arguments on the data stack and keep their locals there, above a frame base; globals sit below a base set
// when the script starts. The instruction set's own operations (arithmetic, comparisons, jumps, calls, variables)
// run here; the game's operations (0x80A1 and up: dialogue, objects, skills, variables, ...) go to a host, and the
// ones a host doesn't take still use their stack arguments and leave a 0 where they return a value, so a script
// runs through.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "script.h"

namespace canaveral {

struct ScriptValue {
    enum Type : uint16_t { Int = 0xC001, Float = 0xA001, StaticString = 0x9001, String = 0x9801 };
    uint16_t type = Int;
    int32_t i = 0;  // integers, and static strings' offsets
    float f = 0;
    std::string s;  // dynamic strings

    static ScriptValue integer(int32_t v) { return {Int, v}; }
    static ScriptValue text(std::string v) {
        ScriptValue r;
        r.type = String;
        r.s = std::move(v);
        return r;
    }
    bool isString() const { return type == StaticString || type == String; }
};

class ScriptVm;

// The game side: handles game opcodes. Returns false when it doesn't handle one.
class ScriptHost {
public:
    virtual ~ScriptHost() = default;
    virtual bool call(ScriptVm& vm, uint16_t opcode, const std::vector<ScriptValue>& args, ScriptValue* result) = 0;
};

class ScriptVm {
public:
    ScriptVm(const IntScript& script, const std::vector<uint8_t>& code, ScriptHost* host);

    // Runs the start-up code (globals). False on an error (see error()).
    bool initialise();
    // Calls a procedure by name or index and runs it to its end. False on an error or when it doesn't exist.
    bool callProcedure(const std::string& name);
    bool callProcedure(int index);

    // A global variable's value (0 when out of range).
    ScriptValue global(int index) const {
        const size_t at = base_ + size_t(index);
        return index >= 0 && at < data_.size() ? data_[at] : ScriptValue::integer(0);
    }

    // Text of a value (static strings looked up in the script's string table).
    std::string text(const ScriptValue& v) const;
    int32_t number(const ScriptValue& v) const;

    // Variables scripts share by name (exported by one, used by others): a shared table, 0 until set.
    void setExternals(std::map<std::string, ScriptValue>* table) { externals_ = table; }

    const std::string& error() const { return error_; }
    const IntScript& script() const { return script_; }
    size_t instructionsRun() const { return executed_; }
    // Opcodes the host didn't handle, with how often they ran.
    const std::vector<std::pair<uint16_t, int>>& unhandled() const { return unhandled_; }

private:
    bool run();
    bool step();
    ScriptValue pop();
    void push(ScriptValue v) { data_.push_back(std::move(v)); }
    ScriptValue rpop();
    bool fail(const std::string& why);
    bool gameOpcode(uint16_t op);

    const IntScript& script_;
    const std::vector<uint8_t>& code_;
    ScriptHost* host_;
    std::vector<ScriptValue> data_, returns_;
    size_t ip_ = 0, frame_ = 0, base_ = 0;
    bool exited_ = false, returned_ = false;
    std::string error_;
    size_t executed_ = 0;
    std::vector<std::pair<uint16_t, int>> unhandled_;
    std::map<uint16_t, int> loopOps_;  // game opcodes in the current run, to name a runaway loop's cause
    std::map<std::string, ScriptValue> ownExternals_;
    std::map<std::string, ScriptValue>* externals_ = &ownExternals_;
    std::string identifier(int32_t offset) const;
};

}  // namespace canaveral
