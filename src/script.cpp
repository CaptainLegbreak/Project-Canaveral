#include "script.h"

#include <algorithm>

namespace canaveral {

namespace {

struct Be {
    const std::vector<uint8_t>& d;
    size_t p = 0;
    bool ok = true;
    int32_t i32() {
        if (p + 4 > d.size()) {
            ok = false;
            return 0;
        }
        const uint32_t v = (uint32_t(d[p]) << 24) | (uint32_t(d[p + 1]) << 16) | (uint32_t(d[p + 2]) << 8) | d[p + 3];
        p += 4;
        return int32_t(v);
    }
};

// A block of length-prefixed names: its byte size, then the names; offsets count from the size field and point at a
// name's first character. Returns false past the end.
bool readNames(Be& r, std::map<int32_t, std::string>* out) {
    const size_t base = r.p;
    const int32_t size = r.i32();
    if (!r.ok) return false;
    if (size == -1) return true;  // none
    if (size < 0 || r.p + size_t(size) > r.d.size()) return false;
    const size_t end = r.p + size_t(size);
    while (r.p + 2 <= end) {
        const size_t len = (size_t(r.d[r.p]) << 8) | r.d[r.p + 1];
        r.p += 2;
        if (r.p + len > end) return false;
        std::string s(reinterpret_cast<const char*>(&r.d[r.p]), len);
        const size_t nul = s.find('\0');
        if (nul != std::string::npos) s.resize(nul);
        (*out)[int32_t(r.p - base)] = s;
        r.p += len;
    }
    r.p = end;
    return true;
}

}  // namespace

const ScriptProcedure* IntScript::procedure(const std::string& name) const {
    for (const ScriptProcedure& p : procedures)
        if (p.name == name) return &p;
    return nullptr;
}

bool parseIntScript(const std::vector<uint8_t>& data, IntScript* out, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    Be r{data};
    r.p = 42;
    const int32_t count = r.i32();
    if (!r.ok || count < 0 || count > 10000) return fail("bad procedure count");
    IntScript s;
    s.size = data.size();
    std::vector<int32_t> nameOffsets;
    for (int32_t i = 0; i < count; ++i) {
        ScriptProcedure p;
        nameOffsets.push_back(r.i32());
        p.flags = r.i32();
        p.time = r.i32();
        p.condition = r.i32();
        p.body = r.i32();
        p.arguments = r.i32();
        s.procedures.push_back(p);
    }
    if (!r.ok) return fail("procedure table past the end");
    if (!readNames(r, &s.identifiers)) return fail("bad identifier block");
    // A marker, then the strings (or a second marker when there are none).
    const int32_t marker = r.i32();
    if (!r.ok || marker != -1) return fail("no marker after the identifiers");
    if (!readNames(r, &s.strings)) return fail("bad string block");
    s.codeStart = r.p;
    for (size_t i = 0; i < s.procedures.size(); ++i) {
        auto it = s.identifiers.find(nameOffsets[i]);
        if (it == s.identifiers.end()) return fail("procedure name outside the identifiers");
        s.procedures[i].name = it->second;
        // A procedure declared but never written (in a handful of the games' scripts) has no body: mark it so.
        if (s.procedures[i].body < 0 || size_t(s.procedures[i].body) >= data.size()) s.procedures[i].body = -1;
    }
    *out = std::move(s);
    return true;
}

std::vector<ScriptOp> decodeScript(const std::vector<uint8_t>& data, size_t start, size_t end) {
    std::vector<ScriptOp> ops;
    size_t p = start;
    end = std::min(end, data.size());
    while (p + 2 <= end) {
        ScriptOp op;
        op.offset = p;
        op.opcode = uint16_t((data[p] << 8) | data[p + 1]);
        p += 2;
        // Pushes carry a 32-bit value: 0xC001 an integer, 0xA001 a float, 0x9001 a string or identifier offset.
        if (op.opcode == 0xC001 || op.opcode == 0xA001 || op.opcode == 0x9001) {
            if (p + 4 > end) break;
            op.operand = int32_t((uint32_t(data[p]) << 24) | (uint32_t(data[p + 1]) << 16) | (uint32_t(data[p + 2]) << 8) |
                                 data[p + 3]);
            op.hasOperand = true;
            p += 4;
        }
        ops.push_back(op);
    }
    return ops;
}

}  // namespace canaveral
