// Fallout's compiled scripts (scripts\*.int, named in scripts.lst): the procedures every object's behaviour and every
// conversation run through. This reads a script's layout: its procedures (start, talk_p_proc, critter_p_proc, the
// dialogue nodes, ...) with where their code begins, the identifiers (procedure and variable names) and the string
// constants. Running the code comes later (an interpreter for its stack machine); this is the map of it.
//
// The file is big-endian: 42 bytes of start-up code, the procedure table (a count, then 24 bytes each: name, flags,
// time, condition, body, argument count), the identifiers and the strings (each a length-prefixed block of
// length-prefixed names, offsets pointing at a name's first character), then the code.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace canaveral {

struct ScriptProcedure {
    std::string name;
    int32_t flags = 0;       // timed, conditional, imported, exported, critical, pure, inline
    int32_t time = 0;
    int32_t condition = 0;   // code offset of a condition, for conditional procedures
    int32_t body = 0;        // code offset where the procedure starts; -1: declared but never written
    int32_t arguments = 0;
};

struct IntScript {
    std::vector<ScriptProcedure> procedures;
    std::map<int32_t, std::string> identifiers;  // by offset, as the code refers to them
    std::map<int32_t, std::string> strings;
    size_t codeStart = 0;    // first byte after the tables
    size_t size = 0;

    const ScriptProcedure* procedure(const std::string& name) const;
};

bool parseIntScript(const std::vector<uint8_t>& data, IntScript* out, std::string* error = nullptr);

// One instruction: an opcode (0x8000 and up), and the value that follows the push opcodes.
struct ScriptOp {
    size_t offset = 0;
    uint16_t opcode = 0;
    int32_t operand = 0;     // for pushes of integers, floats (raw bits) and string or identifier offsets
    bool hasOperand = false;
};

// Decodes the instructions from `start` until the next procedure's code or the end of the file.
std::vector<ScriptOp> decodeScript(const std::vector<uint8_t>& data, size_t start, size_t end);

}  // namespace canaveral
