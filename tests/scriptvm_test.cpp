// Builds a small compiled script by hand, laid out as the games' are (start-up code, procedure table, identifiers,
// strings, code), and checks the VM runs it: globals set up at start, a procedure's frame, arithmetic, a branch,
// a static string, and a game opcode answered by the host or defaulted when it isn't.
#include "../src/dialogue.h"
#include "../src/scriptvm.h"

#include <cstdio>

using namespace canaveral;

static int failures = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c);     \
            ++failures;                                             \
        }                                                           \
    } while (0)

struct Code {
    std::vector<uint8_t> b;
    void op(uint16_t o) {
        b.push_back(uint8_t(o >> 8));
        b.push_back(uint8_t(o));
    }
    void i32(int32_t v) {
        for (int s = 24; s >= 0; s -= 8) b.push_back(uint8_t(uint32_t(v) >> s));
    }
    void push(int32_t v) {
        op(0xC001);
        i32(v);
    }
    void str(int32_t offset) {
        op(0x9001);
        i32(offset);
    }
    void setI32(size_t at, int32_t v) {
        for (int k = 0; k < 4; ++k) b[at + k] = uint8_t(uint32_t(v) >> (24 - 8 * k));
    }
    void names(const std::vector<std::string>& ns, std::vector<int32_t>* offsets) {
        const size_t base = b.size();
        i32(0);
        for (const std::string& n : ns) {
            const size_t len = n.size() + 1;
            b.push_back(uint8_t(len >> 8));
            b.push_back(uint8_t(len));
            if (offsets) offsets->push_back(int32_t(b.size() - base));
            for (char c : n) b.push_back(uint8_t(c));
            b.push_back(0);
        }
        setI32(base, int32_t(b.size() - base - 4));
    }
};

struct Host : ScriptHost {
    int randomCalls = 0;
    bool call(ScriptVm&, uint16_t op, const std::vector<ScriptValue>& a, ScriptValue* r) override {
        if (op == 0x80B4) {  // random(min, max): answer the minimum, to be predictable
            ++randomCalls;
            *r = ScriptValue::integer(a[0].i);
            return true;
        }
        return false;
    }
};

int main() {
    Code c;
    // Start-up: save the return to 18 (exit), jump to the globals' set-up (patched below).
    c.op(0x8002);
    c.push(18);
    c.op(0x800D);
    const size_t initAt = c.b.size() + 2;
    c.push(0);
    c.op(0x8004);
    c.op(0x8010);  // 18: exit
    c.op(0x801A);  // 20
    c.op(0x8020);  // 22
    c.op(0x801A);  // 24: drop a procedure's result
    c.op(0x8021);  // 26: restore and leave
    while (c.b.size() < 42) c.op(0x8000);
    // Procedures: the unnamed one and "calc".
    c.i32(2);
    const size_t table = c.b.size();
    for (int k = 0; k < 2 * 6; ++k) c.i32(0);
    std::vector<int32_t> ids, strs;
    c.names({"....", "calc"}, &ids);
    c.i32(-1);
    c.names({"hello"}, &strs);
    // Globals: g0 = 5, g1 = 0, g2 = ""; then back to the exit.
    const size_t init = c.b.size();
    c.setI32(initAt, int32_t(init));
    c.op(0x802C);
    c.push(5);
    c.push(0);
    c.push(0);
    c.op(0x801C);
    // calc: g0 = g0 * 3 + random(4, 9); g1 = g0 > 10 ? 1 : 2; g2 = "hello" + g0.
    const size_t calc = c.b.size();
    c.op(0x802B);
    c.push(0);
    c.op(0x8012);
    c.push(3);
    c.op(0x803B);
    c.push(4);
    c.push(9);
    c.op(0x80B4);
    c.op(0x8039);
    c.push(0);
    c.op(0x8013);
    // if (g0 > 10) g1 = 1; else g1 = 2;
    const size_t elseAddr = c.b.size() + 2;
    c.push(0);  // patched: where "else" starts
    c.push(0);
    c.op(0x8012);
    c.push(10);
    c.op(0x8038);
    c.op(0x802F);
    c.push(1);
    c.push(1);
    c.op(0x8013);
    const size_t endAddr = c.b.size() + 2;
    c.push(0);  // patched: after the else
    c.op(0x8004);
    c.setI32(elseAddr, int32_t(c.b.size()));
    c.push(2);
    c.push(1);
    c.op(0x8013);
    c.setI32(endAddr, int32_t(c.b.size()));
    c.str(strs[0]);
    c.push(0);
    c.op(0x8012);
    c.op(0x8039);
    c.push(2);
    c.op(0x8013);
    // Return 0, as the compiler ends procedures.
    c.push(0);
    c.op(0x800D);
    c.op(0x8019);
    c.op(0x802A);
    c.op(0x8029);
    c.op(0x800C);
    c.op(0x801C);
    // Fill in the procedure table.
    c.setI32(table + 0, ids[0]);
    c.setI32(table + 16, int32_t(calc));
    c.setI32(table + 24, ids[1]);
    c.setI32(table + 24 + 16, int32_t(calc));

    IntScript s;
    std::string err;
    CHECK(parseIntScript(c.b, &s, &err));
    CHECK(s.procedure("calc") != nullptr);
    Host host;
    ScriptVm vm(s, c.b, &host);
    CHECK(vm.initialise());
    CHECK(vm.callProcedure("calc"));
    if (!vm.error().empty()) std::printf("error: %s\n", vm.error().c_str());
    CHECK(host.randomCalls == 1);
    CHECK(vm.number(vm.global(0)) == 19 && vm.number(vm.global(1)) == 1 && vm.text(vm.global(2)) == "hello19");
    // Again: g0 = 19 * 3 + 4 = 61.
    CHECK(vm.callProcedure("calc"));
    CHECK(vm.number(vm.global(0)) == 61 && vm.text(vm.global(2)) == "hello61");
    CHECK(vm.unhandled().empty());
    // Without a host the random call defaults to 0: g0 = 5 * 3 + 0 = 15, still over 10.
    ScriptVm bare(s, c.b, nullptr);
    CHECK(bare.initialise() && bare.callProcedure("calc"));
    CHECK(bare.unhandled().size() == 1 && bare.unhandled()[0].first == 0x80B4);
    CHECK(bare.number(bare.global(0)) == 15 && bare.number(bare.global(1)) == 1);
    CHECK(!vm.callProcedure("missing"));

    // Game variables' starting values.
    const auto vars = parseGameVariables("GAME_GLOBAL_VARS:\n//comment\nGVAR_A   :=0;  // (0)\n  GVAR_B :=7;\n");
    CHECK(vars.size() == 2 && vars[0].first == "GVAR_A" && vars[1].first == "GVAR_B" && vars[1].second == 7);

    // A conversation's outcome: the speaker attacks after paying the player and giving an item.
    Factions f = Factions::canaveralDefaults();
    Progress pr;
    std::vector<WorldEvent> ev = {{WorldEvent::Caps, 50, 0, kPlayerHandle},
                                  {WorldEvent::ItemGiven, 40, 2, kPlayerHandle},
                                  {WorldEvent::Experience, 1200, 0, kPlayerHandle},
                                  {WorldEvent::Attack, 0, 0, kSpeakerHandle}};
    CHECK(f.stance(f.find("Player"), f.find("Settlers")) == Stance::Friendly);
    const ConversationResult res = applyWorldEvents(ev, f, f.find("Player"), f.find("Settlers"), pr, Special{});
    CHECK(res.fight && res.caps == 50 && res.items.at(40) == 2 && res.experience == 1200 && res.levelsGained == 1);
    CHECK(f.hostile(f.find("Settlers"), f.find("Player")) && pr.level == 2);

    if (failures) return 1;
    std::printf("scriptvm: ok\n");
    return 0;
}
