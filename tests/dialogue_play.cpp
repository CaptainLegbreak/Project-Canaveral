// Plays a conversation from the game's own script: runs the script's start-up code, then its talk_p_proc, choosing
// options as given (indices, comma separated; the first option after those run out), and prints what is said.
// Usage: dialogue_play <Fallout folder> <SCRIPT name, e.g. ACBRAHMN> [choices, e.g. 0,1,0] [Intelligence]
// With "all" as the script: runs every script's talk_p_proc and reports how many run through.
#include "../src/dialogue.h"
#include "../src/protos.h"

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <map>
#include <sstream>

using namespace canaveral;

// The games' text is Windows-1252 (curly quotes and dashes above 0x7F); the terminal wants UTF-8.
static std::string utf8(const std::string& s) {
    static const char* const high[32] = {"EUR", "", ",", "f", ",,", "...", "+", "++", "^", "%", "S", "<", "OE", "", "Z", "",
                                         "",       "'", "'",      "\"", "\"",    "*",   "-", "-",  "~", "TM", "s", ">", "oe", "", "z", "Y"};
    std::string out;
    for (unsigned char c : s) {
        if (c < 0x80) out += char(c);
        else if (c < 0xA0) {
            out += high[c - 0x80];
        } else {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        }
    }
    return out;
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    std::unique_ptr<DatArchive> dat;
    for (const char* f : {"MASTER.DAT", "master.dat"})
        if (!dat) dat = DatArchive::open(std::string(argv[1]) + "/" + f);
    if (!dat) return 1;
    std::vector<uint8_t> b;
    if (!dat->read("SCRIPTS\\SCRIPTS.LST", &b)) return 1;
    const std::vector<std::string> names = parseList(b);
    std::vector<int> choices;
    if (argc > 3) {
        std::stringstream ss(argv[3]);
        std::string tok;
        while (std::getline(ss, tok, ',')) choices.push_back(std::atoi(tok.c_str()));
    }
    Special pc;
    pc[Stat::Intelligence] = argc > 4 ? std::atoi(argv[4]) : 6;
    const bool all = std::string(argv[2]) == "all";
    int ran = 0, failed = 0, talked = 0, total = 0;
    std::map<std::string, int> errors;
    std::map<uint16_t, int> unhandled;
    std::map<int, int> eventCounts;
    for (const std::string& entry : names) {
        std::string name = entry.substr(0, entry.find('.'));
        for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
        if (!all && name != argv[2]) continue;
        std::vector<uint8_t> code;
        if (!dat->read("SCRIPTS\\" + name + ".INT", &code)) continue;
        IntScript s;
        if (!parseIntScript(code, &s) || !s.procedure("talk_p_proc")) continue;
        ++total;
        DialogueHost host(*dat, names, pc, Skills(pc));
        host.loadGlobals();
        size_t turn = 0;
        host.chooser = [&](const DialogueTurn& t) {
            if (all) return turn++ < 6 ? 0 : -1;
            const int c = turn < choices.size() ? choices[turn] : 0;
            ++turn;
            if (!all) {
                std::printf("   options:\n");
                for (size_t k = 0; k < t.options.size(); ++k) std::printf("     %zu. %s\n", k, utf8(t.options[k].text).c_str());
            }
            return c;
        };
        ScriptVm vm(s, code, &host);
        const bool ok = vm.initialise() && vm.callProcedure("talk_p_proc");
        for (auto& u : vm.unhandled()) unhandled[u.first] += u.second;
        if (ok) {
            ++ran;
            talked += !host.transcript.empty();
        } else {
            ++failed;
            errors[vm.error().substr(0, vm.error().find(" (at"))]++;
        }
        for (const WorldEvent& e : host.events) eventCounts[e.kind]++;
        if (!all) {
            static const char* kinds[] = {"attacks", "experience", "caps", "item to player", "item to speaker", "reaction",
                                          "kill", "global"};
            for (const WorldEvent& e : host.events)
                std::printf("  {%s %d%s}\n", kinds[e.kind], e.value, e.kind == WorldEvent::Global ? (" = " + std::to_string(e.count)).c_str() : "");
            for (const std::string& line : host.transcript) std::printf("%s\n", utf8(line).c_str());
            std::printf("[%s, %zu instructions]\n", ok ? "ran through" : vm.error().c_str(), vm.instructionsRun());
        }
    }
    if (all) {
        std::printf("%d scripts with talk_p_proc: %d ran through (%d said something), %d stopped\n", total, ran, talked, failed);
        for (auto& e : errors) std::printf("  %4d %s\n", e.second, e.first.c_str());
        std::printf("world events (taking first options): %d attacks, %d experience, %d caps, %d items, %d reactions, %d "
                    "globals changed\n",
                    eventCounts[WorldEvent::Attack], eventCounts[WorldEvent::Experience], eventCounts[WorldEvent::Caps],
                    eventCounts[WorldEvent::ItemGiven] + eventCounts[WorldEvent::ItemTaken], eventCounts[WorldEvent::Reaction],
                    eventCounts[WorldEvent::Global]);
        std::printf("game opcodes left to defaults (most used): ");
        std::vector<std::pair<int, uint16_t>> v;
        for (auto& u : unhandled) v.push_back({u.second, u.first});
        std::sort(v.rbegin(), v.rend());
        for (size_t k = 0; k < v.size() && k < 12; ++k) std::printf("%04X x%d  ", v[k].second, v[k].first);
        std::printf("\n");
    }
    return 0;
}
