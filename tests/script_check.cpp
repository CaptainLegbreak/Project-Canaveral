// Reads every compiled script in an install and checks its layout: procedure table, names, strings, and that every
// procedure's code decodes to known kinds of instruction up to the next. With a script name, lists its procedures and
// how many lines its dialogue file has.
// Usage: script_check <Fallout folder> [SCRIPT name, e.g. ACDOG]
#include "../src/dat.h"
#include "../src/protos.h"
#include "../src/script.h"

#include <algorithm>
#include <cstdio>

using namespace canaveral;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::unique_ptr<DatArchive> dat;
    for (const char* f : {"MASTER.DAT", "master.dat"})
        if (!dat) dat = DatArchive::open(std::string(argv[1]) + "/" + f);
    if (!dat) return 1;
    int scripts = 0, bad = 0, badOps = 0, bodiless = 0;
    size_t procs = 0, talk = 0, ops = 0;
    std::vector<uint8_t> b;
    for (const std::string& name : dat->names()) {
        if (name.compare(0, 8, "SCRIPTS\\") != 0 || name.size() < 4 || name.compare(name.size() - 4, 4, ".INT") != 0) continue;
        ++scripts;
        IntScript s;
        std::string err;
        if (!dat->read(name, &b) || !parseIntScript(b, &s, &err)) {
            if (++bad <= 5) std::printf("  %s: %s\n", name.c_str(), err.c_str());
            continue;
        }
        procs += s.procedures.size();
        for (const auto& p : s.procedures)
            if (p.body < 0 && ++bodiless <= 5) std::printf("  %s: %s has no body\n", name.c_str(), p.name.c_str());
        talk += s.procedure("talk_p_proc") != nullptr;
        // Decode each procedure up to the next one's start.
        std::vector<int32_t> starts;
        for (const auto& p : s.procedures)
            if (p.body >= 0) starts.push_back(p.body);
        std::sort(starts.begin(), starts.end());
        for (size_t i = 0; i < starts.size(); ++i) {
            const size_t end = i + 1 < starts.size() ? size_t(starts[i + 1]) : b.size();
            if (size_t(starts[i]) < s.codeStart) continue;  // the unnamed placeholder
            for (const ScriptOp& op : decodeScript(b, size_t(starts[i]), end)) {
                ++ops;
                if (op.opcode < 0x8000) ++badOps;
            }
        }
        if (argc > 2 && name == std::string("SCRIPTS\\") + argv[2] + ".INT") {
            std::printf("%s: %zu procedures, %zu identifiers, %zu strings, code from %zu\n", name.c_str(),
                        s.procedures.size(), s.identifiers.size(), s.strings.size(), s.codeStart);
            for (const auto& p : s.procedures)
                std::printf("  %-28s body %6d  args %d  flags %x\n", p.name.c_str(), p.body, p.arguments, p.flags);
            std::vector<uint8_t> m;
            if (dat->read(std::string("TEXT\\ENGLISH\\DIALOG\\") + argv[2] + ".MSG", &m)) {
                const auto msgs = parseMessages(m);
                std::printf("  dialogue: %zu lines", msgs.size());
                if (!msgs.empty()) std::printf(", first: \"%s\"", msgs.begin()->second.c_str());
                std::printf("\n");
            }
        }
    }
    std::printf("%s: %d scripts, %d that don't read; %zu procedures, %zu with talk_p_proc; %zu instructions, %d not "
                "opcodes\n",
                argv[1], scripts, bad, procs, talk, ops, badOps);
    return bad ? 1 : 0;
}
